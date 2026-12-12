#define DIRECTINPUT_VERSION 0x0800
#include "input.hpp"
#include "config.hpp"
#include "log.hpp"
#include "proxy.hpp"
#include "text.hpp"
#include <windows.h>
#include <dinput.h>
#include <xinput.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace mg::input {

namespace {

constexpr double pi = 3.14159265358979323846;

class Keys {
public:
    bool down(int key) const { return key > 0 && key < 256 && (GetAsyncKeyState(key) & 0x8000) != 0; }
    bool pressed(int key) {
        if (key <= 0 || key >= 256) return false;
        const bool now = down(key);
        const bool result = now && !previous_[key];
        previous_[key] = now;
        return result;
    }
    void sync() {
        for (int key = 1; key < 256; ++key) previous_[key] = down(key);
    }

private:
    std::array<bool, 256> previous_{};
};

struct Pad {
    bool connected{};
    bool wheel{};
    WORD previous{};
    std::uint64_t retry{};
};

struct Profile {
    std::wstring name;
    std::array<int, 8> gears{-1, -1, -1, -1, -1, -1, -1, -1};
    int reverse{-1}, shift_up{-1}, shift_down{-1}, lever{-1}, pov{-1}, toggle{-1};
};

struct Device {
    IDirectInputDevice8W* input{};
    GUID guid{};
    Profile profile;
    DIJOYSTATE2 previous{};
    bool sampled{};
    int position{};
    ~Device() {
        if (input) {
            input->Unacquire();
            input->Release();
        }
    }
};

std::mutex mutex;
Frame pending;
std::uint64_t last_take{};
std::atomic<bool> lever_held{};
std::atomic<std::uint64_t> raw_seen{};
Keys keys;
std::array<Pad, 4> pads;
HWND collector{};
bool raw_reported{};
IDirectInput8W* direct{};
HWND device_window{};
std::uint64_t enumerated{};
std::vector<std::unique_ptr<Device>> devices;
std::set<std::wstring> reported;

void post(const Frame& frame) {
    std::lock_guard lock(mutex);
    if (GetTickCount64() - last_take > 250) {
        pending = {};
        return;
    }
    pending.toggle = pending.toggle || frame.toggle;
    pending.mouse_x = std::clamp(pending.mouse_x + frame.mouse_x, -5000.0, 5000.0);
    pending.mouse_y = std::clamp(pending.mouse_y + frame.mouse_y, -5000.0, 5000.0);
    pending.gate_x = std::clamp(pending.gate_x + frame.gate_x, -2000.0, 2000.0);
    pending.gate_y = std::clamp(pending.gate_y + frame.gate_y, -2000.0, 2000.0);
    pending.sequential = std::clamp(pending.sequential + frame.sequential, -8, 8);
    if (frame.direct) {
        pending.direct = true;
        pending.gear = frame.gear;
    }
}

void stick(Frame& frame, double x, double y, double deadzone, double step) {
    const double magnitude = std::hypot(x, y);
    if (magnitude <= deadzone) return;
    const double scale = std::min(1.0, (magnitude - deadzone) / (1.0 - deadzone)) * step / magnitude;
    frame.gate_x += x * scale;
    frame.gate_y += y * scale;
}

void keyboard(Frame& frame, double elapsed, bool& lever) {
    const auto& k = config().keyboard;
    const bool up = keys.pressed(k.shift_up);
    const bool down = keys.pressed(k.shift_down);
    if (!keys.down(k.modifier)) return;
    if (k.enabled || config().mouse.enabled) lever = true;
    if (!k.enabled) return;
    const double step = k.speed * elapsed;
    frame.gate_x += (int(keys.down(k.right)) - int(keys.down(k.left))) * step;
    frame.gate_y += (int(keys.down(k.down)) - int(keys.down(k.up))) * step;
    frame.sequential += int(up) - int(down);
}

void controller(Frame& frame, double elapsed, bool& lever) {
    const auto& c = config().controller;
    if (!c.enabled) return;
    const auto now = GetTickCount64();
    for (DWORD index = 0; index < 4; ++index) {
        if (c.port >= 0 && int(index) != c.port) continue;
        auto& pad = pads[index];
        if (!pad.connected && now < pad.retry) continue;
        XINPUT_STATE state{};
        if (XInputGetState(index, &state) != ERROR_SUCCESS) {
            if (pad.connected) log("Controller disconnected from port " + std::to_string(index + 1));
            pad = {};
            pad.retry = now + 2000;
            continue;
        }
        if (!pad.connected) {
            pad.connected = true;
            XINPUT_CAPABILITIES caps{};
            pad.wheel = XInputGetCapabilities(index, 0, &caps) == ERROR_SUCCESS && caps.SubType == XINPUT_DEVSUBTYPE_WHEEL;
            pad.previous = state.Gamepad.wButtons;
            log(std::string(pad.wheel ? "Wheel" : "Controller") + " connected on port " + std::to_string(index + 1));
        }
        if (pad.wheel) continue;
        const WORD buttons = state.Gamepad.wButtons;
        const WORD pressed = buttons & ~pad.previous;
        pad.previous = buttons;
        if (!c.modifier || (buttons & c.modifier) != c.modifier) continue;
        lever = true;
        if (c.toggle && (pressed & c.toggle)) frame.toggle = true;
        frame.sequential += int((pressed & c.shift_up) != 0) - int((pressed & c.shift_down) != 0);
        stick(frame, state.Gamepad.sThumbRX / 32767.0, -state.Gamepad.sThumbRY / 32767.0, c.deadzone, c.speed * elapsed);
    }
}

std::wstring guid_text(REFGUID guid) {
    wchar_t text[40]{};
    StringFromGUID2(guid, text, 40);
    return text;
}

int pick(int configured, int fallback) {
    return configured == Unset ? fallback : configured;
}

Profile customized(Profile profile) {
    const auto& w = config().wheel;
    for (int i = 0; i < 8; ++i) profile.gears[i] = pick(w.gears[i], profile.gears[i]);
    profile.reverse = pick(w.reverse, profile.reverse);
    profile.shift_up = pick(w.shift_up, profile.shift_up);
    profile.shift_down = pick(w.shift_down, profile.shift_down);
    profile.lever = pick(w.lever, profile.lever);
    profile.pov = pick(w.pov, profile.pov);
    profile.toggle = pick(w.toggle, profile.toggle);
    return profile;
}

Profile logitech(const std::wstring& name, int first_gear) {
    Profile profile;
    profile.name = name;
    for (int i = 0; i < 6; ++i) profile.gears[i] = first_gear + i;
    profile.reverse = first_gear + 6;
    profile.shift_up = 4;
    profile.shift_down = 5;
    profile.lever = 0;
    profile.pov = 0;
    return profile;
}

std::optional<Profile> choose(const DIDEVICEINSTANCEW& instance) {
    const auto& w = config().wheel;
    const auto name = folded(instance.tszProductName);
    if (!w.device.empty()) {
        const auto wanted = folded(w.device);
        if (folded(guid_text(instance.guidInstance)) != wanted && name.find(wanted) == std::wstring::npos) return std::nullopt;
        Profile profile;
        profile.name = L"custom";
        return customized(profile);
    }
    const auto product = instance.guidProduct.Data1;
    const bool g29 = product == 0xC24F046D || name.find(L"g29") != std::wstring::npos;
    const bool g923 = product == 0xC266046D || product == 0xC267046D || product == 0xC26D046D || product == 0xC26E046D ||
                      name.find(L"g923") != std::wstring::npos;
    const bool g920 = product == 0xC262046D || name.find(L"g920") != std::wstring::npos;
    const bool xbox = g920 || product == 0xC26D046D || product == 0xC26E046D || name.find(L"xbox") != std::wstring::npos;
    if (g29 || (g923 && !xbox)) return customized(logitech(L"Logitech G29/G923 PlayStation", 12));
    if (g920 || g923) return customized(logitech(L"Logitech G920/G923 Xbox", 13));
    return std::nullopt;
}

BOOL CALLBACK found(const DIDEVICEINSTANCEW* instance, void*) {
    try {
        for (const auto& device : devices) {
            if (IsEqualGUID(device->guid, instance->guidInstance)) return DIENUM_CONTINUE;
        }
        const auto identity = guid_text(instance->guidInstance);
        const bool first = reported.insert(identity).second;
        if (first) log("Game controller found: " + utf8(instance->tszProductName) + " " + utf8(identity));
        auto profile = choose(*instance);
        if (!profile) return DIENUM_CONTINUE;
        auto device = std::make_unique<Device>();
        device->guid = instance->guidInstance;
        device->profile = *profile;
        if (FAILED(direct->CreateDevice(instance->guidInstance, &device->input, nullptr)) ||
            FAILED(device->input->SetDataFormat(&c_dfDIJoystick2)) ||
            FAILED(device->input->SetCooperativeLevel(device_window, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE))) {
            if (first) log("Cannot open " + utf8(instance->tszProductName));
            return DIENUM_CONTINUE;
        }
        device->input->Acquire();
        if (first) log("Using " + utf8(instance->tszProductName) + " with the " + utf8(profile->name) + " profile");
        devices.push_back(std::move(device));
    } catch (...) {
    }
    return DIENUM_CONTINUE;
}

BOOL CALLBACK largest_window(HWND window, LPARAM parameter) {
    DWORD process{};
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId() || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
    RECT rect{};
    GetClientRect(window, &rect);
    auto& best = *reinterpret_cast<std::pair<HWND, LONG>*>(parameter);
    const LONG area = (rect.right - rect.left) * (rect.bottom - rect.top);
    if (area > best.second) best = {window, area};
    return TRUE;
}

HWND game_window() {
    std::pair<HWND, LONG> best{};
    EnumWindows(largest_window, reinterpret_cast<LPARAM>(&best));
    return best.first;
}

bool button(const DIJOYSTATE2& state, int index) {
    return index >= 0 && index < 128 && (state.rgbButtons[index] & 0x80) != 0;
}

bool rise(const DIJOYSTATE2& state, const DIJOYSTATE2& previous, int index) {
    return button(state, index) && !button(previous, index);
}

void read(Device& device, const DIJOYSTATE2& state, Frame& frame, double elapsed, bool& lever) {
    const auto& p = device.profile;
    int position = 0;
    for (int i = 0; i < 8; ++i) {
        if (button(state, p.gears[i])) position = i + 1;
    }
    if (button(state, p.reverse)) position = -1;
    if (device.sampled) {
        if (position != device.position) {
            frame.direct = true;
            frame.gear = position > 0 ? Gear{Mode::Forward, position} : position < 0 ? Gear{Mode::Reverse, 0} : Gear{};
        }
        frame.sequential += int(rise(state, device.previous, p.shift_up)) - int(rise(state, device.previous, p.shift_down));
        if (rise(state, device.previous, p.toggle)) frame.toggle = true;
    }
    device.position = position;
    if (button(state, p.lever)) {
        lever = true;
        if (p.pov >= 0 && p.pov < 4 && LOWORD(state.rgdwPOV[p.pov]) != 0xFFFF) {
            const double angle = state.rgdwPOV[p.pov] * pi / 18000.0;
            stick(frame, std::sin(angle), -std::cos(angle), 0.0, config().wheel.speed * elapsed);
        }
    }
    device.previous = state;
    device.sampled = true;
}

void wheels(Frame& frame, double elapsed, bool& lever) {
    if (!config().wheel.enabled) return;
    const auto now = GetTickCount64();
    if (!direct) {
        using Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
        auto create = reinterpret_cast<Create>(system_function("DirectInput8Create"));
        if (!create || FAILED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<LPVOID*>(&direct), nullptr))) {
            direct = nullptr;
            return;
        }
    }
    if (now - enumerated > 3000) {
        enumerated = now;
        const HWND window = game_window();
        if (!window) return;
        if (window != device_window) {
            devices.clear();
            device_window = window;
        }
        direct->EnumDevices(DI8DEVCLASS_GAMECTRL, found, nullptr, DIEDFL_ATTACHEDONLY);
    }
    for (auto it = devices.begin(); it != devices.end();) {
        auto& device = **it;
        HRESULT result = device.input->Poll();
        if (result == HRESULT(DIERR_INPUTLOST) || result == HRESULT(DIERR_NOTACQUIRED)) {
            device.input->Acquire();
            result = device.input->Poll();
        }
        DIJOYSTATE2 state{};
        if (SUCCEEDED(result)) result = device.input->GetDeviceState(sizeof(state), &state);
        if (result == HRESULT(DIERR_UNPLUGGED)) {
            log("Game controller removed");
            it = devices.erase(it);
            continue;
        }
        if (FAILED(result)) device.sampled = false;
        else read(device, state, frame, elapsed, lever);
        ++it;
    }
}

void raw_mouse(LPARAM parameter) {
    RAWINPUT data{};
    UINT size = sizeof(data);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(parameter), RID_INPUT, &data, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)) return;
    if (data.header.dwType != RIM_TYPEMOUSE) return;
    raw_seen = GetTickCount64();
    if (!config().mouse.enabled || !focused() || !keys.down(config().keyboard.modifier)) return;
    const auto& mouse = data.data.mouse;
    Frame frame;
    if (!(mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
        frame.mouse_x = mouse.lLastX;
        frame.mouse_y = mouse.lLastY;
    }
    post(frame);
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_INPUT) raw_mouse(lparam);
    return DefWindowProcW(window, message, wparam, lparam);
}

void ensure_raw_mouse() {
    UINT count = 0;
    GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE));
    std::vector<RAWINPUTDEVICE> list(count);
    if (count && GetRegisteredRawInputDevices(list.data(), &count, sizeof(RAWINPUTDEVICE)) == UINT(-1)) return;
    for (const auto& device : list) {
        if (device.usUsagePage != 1 || device.usUsage != 2) continue;
        if (device.hwndTarget != collector && !raw_reported) {
            log("The game reads the mouse itself; mouse shifting uses HUD mouse movement");
            raw_reported = true;
        }
        return;
    }
    RAWINPUTDEVICE mouse{1, 2, RIDEV_INPUTSINK, collector};
    if (RegisterRawInputDevices(&mouse, 1, sizeof(mouse)) && !raw_reported) {
        log("Mouse input ready");
        raw_reported = true;
    }
}

void reset_edges() {
    keys.sync();
    for (auto& pad : pads) pad.previous = 0xFFFF;
    for (auto& device : devices) device->sampled = false;
    lever_held = false;
}

DWORD WINAPI worker(void*) {
    WNDCLASSEXW type{};
    type.cbSize = sizeof(type);
    type.lpfnWndProc = procedure;
    type.hInstance = module_handle();
    type.lpszClassName = L"ManualGearboxInput";
    RegisterClassExW(&type);
    collector = CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, nullptr);
    std::uint64_t last = GetTickCount64(), raw_check = 0;
    bool was_focused = false;
    for (;;) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 4, QS_ALLINPUT);
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        const auto now = GetTickCount64();
        const double elapsed = std::clamp((now - last) / 1000.0, 0.0, 0.05);
        last = now;
        if (collector && config().mouse.enabled && now - raw_check > 2000) {
            raw_check = now;
            ensure_raw_mouse();
        }
        const bool active = focused();
        if (active != was_focused) reset_edges();
        was_focused = active;
        if (!active) continue;
        Frame frame;
        bool lever = false;
        if (keys.pressed(config().toggle_key)) frame.toggle = true;
        keyboard(frame, elapsed, lever);
        controller(frame, elapsed, lever);
        wheels(frame, elapsed, lever);
        lever_held = lever;
        post(frame);
    }
}

}

void start() {
    if (HANDLE thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr)) CloseHandle(thread);
}

Frame take() {
    std::lock_guard lock(mutex);
    Frame result = pending;
    pending = {};
    last_take = GetTickCount64();
    result.lever = lever_held;
    return result;
}

void hud_mouse(double dx, double dy) {
    if (!dx && !dy) return;
    if (GetTickCount64() - raw_seen < 1000) return;
    if (!config().mouse.enabled || !focused() || !keys.down(config().keyboard.modifier)) return;
    Frame frame;
    frame.mouse_x = dx;
    frame.mouse_y = dy;
    post(frame);
}

bool focused() {
    DWORD process{};
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

}

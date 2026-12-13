#include "config.hpp"
#include <windows.h>
#include <algorithm>
#include <cwctype>

namespace mg {

namespace {

Config current;
std::filesystem::path source;

std::wstring text(const wchar_t* section, const wchar_t* key) {
    wchar_t buffer[512]{};
    GetPrivateProfileStringW(section, key, L"", buffer, 512, source.c_str());
    std::wstring value = buffer;
    auto blank = [](wchar_t c) { return std::iswspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), blank));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), blank).base(), value.end());
    return value;
}

int number(const wchar_t* section, const wchar_t* key, int fallback) {
    auto value = text(section, key);
    if (value.empty()) return fallback;
    try {
        std::size_t used{};
        int result = std::stoi(value, &used, 0);
        return used == value.size() ? result : fallback;
    } catch (...) {
        return fallback;
    }
}

bool flag(const wchar_t* section, const wchar_t* key, bool fallback) {
    return number(section, key, fallback ? 1 : 0) != 0;
}

double ratio(const wchar_t* section, const wchar_t* key, int fallback, int low, int high) {
    return std::clamp(number(section, key, fallback), low, high) / 100.0;
}

}

void load_config(const std::filesystem::path& file) {
    source = file;
    Config c;
    c.enabled = flag(L"General", L"Enabled", true);
    c.start_manual = flag(L"General", L"StartInManual", false);
    c.toggle_key = number(L"General", L"ToggleKey", VK_F8);

    auto& k = c.keyboard;
    k.enabled = flag(L"Keyboard", L"Enabled", true);
    k.modifier = number(L"Keyboard", L"LeverKey", VK_SHIFT);
    k.left = number(L"Keyboard", L"Left", VK_LEFT);
    k.up = number(L"Keyboard", L"Up", VK_UP);
    k.right = number(L"Keyboard", L"Right", VK_RIGHT);
    k.down = number(L"Keyboard", L"Down", VK_DOWN);
    k.shift_up = number(L"Keyboard", L"ShiftUp", VK_PRIOR);
    k.shift_down = number(L"Keyboard", L"ShiftDown", VK_NEXT);
    k.speed = std::clamp(number(L"Keyboard", L"LeverSpeed", 900), 100, 4000);

    auto& m = c.mouse;
    m.enabled = flag(L"Mouse", L"Enabled", true);
    m.sensitivity = ratio(L"Mouse", L"Sensitivity", 100, 10, 1000);
    m.snap = std::clamp(number(L"Mouse", L"SnapRadius", 34), 5, 80);

    auto& p = c.controller;
    p.enabled = flag(L"Controller", L"Enabled", true);
    p.port = std::clamp(number(L"Controller", L"Port", -1), -1, 3);
    p.modifier = number(L"Controller", L"LeverButton", 0x0100);
    p.shift_up = number(L"Controller", L"ShiftUp", 0x0001);
    p.shift_down = number(L"Controller", L"ShiftDown", 0x0002);
    p.toggle = number(L"Controller", L"Toggle", 0);
    p.deadzone = ratio(L"Controller", L"Deadzone", 25, 5, 80);
    p.speed = std::clamp(number(L"Controller", L"LeverSpeed", 900), 100, 4000);

    auto& w = c.wheel;
    w.enabled = flag(L"Wheel", L"Enabled", true);
    w.device = text(L"Wheel", L"Device");
    for (int i = 0; i < 8; ++i) {
        auto key = L"Gear" + std::to_wstring(i + 1);
        w.gears[i] = number(L"Wheel", key.c_str(), Unset);
    }
    w.reverse = number(L"Wheel", L"Reverse", Unset);
    w.shift_up = number(L"Wheel", L"ShiftUp", Unset);
    w.shift_down = number(L"Wheel", L"ShiftDown", Unset);
    w.lever = number(L"Wheel", L"LeverButton", Unset);
    w.pov = number(L"Wheel", L"LeverPOV", Unset);
    w.toggle = number(L"Wheel", L"Toggle", Unset);
    w.speed = std::clamp(number(L"Wheel", L"LeverSpeed", 900), 100, 4000);

    current = c;
}

const Config& config() {
    return current;
}

}

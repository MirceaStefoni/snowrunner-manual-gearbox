#include "bridge.hpp"
#include "config.hpp"
#include "file_hooks.hpp"
#include "game.hpp"
#include "gearbox.hpp"
#include "hud_pak.hpp"
#include "input.hpp"
#include "log.hpp"
#include "proxy.hpp"
#include "text.hpp"
#include <windows.h>
#include <unknwn.h>
#include <filesystem>
#include <mutex>

#ifndef MG_VERSION
#define MG_VERSION "dev"
#endif

namespace mg {

namespace {

HMODULE self{};
HMODULE system_dinput{};
std::once_flag system_once;

std::filesystem::path known_folder(const wchar_t* variable) {
    wchar_t buffer[MAX_PATH]{};
    const DWORD size = GetEnvironmentVariableW(variable, buffer, MAX_PATH);
    return size && size < MAX_PATH ? std::filesystem::path(buffer) : std::filesystem::path();
}

std::filesystem::path module_path(HMODULE module) {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD size = GetModuleFileNameW(module, buffer.data(), DWORD(buffer.size()));
        if (size < buffer.size()) {
            buffer.resize(size);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);
    }
}

DWORD WINAPI start(void*) {
    files::hook_kernel();
    input::start();
    if (game::attach()) {
        input::run(&gearbox::service);
        log("Manual gearbox ready");
    }
    else log("This game version is not supported yet; the gearbox stays automatic");
    return 0;
}

void boot() {
    auto store = known_folder(L"LOCALAPPDATA");
    if (store.empty()) store = std::filesystem::temp_directory_path();
    store /= L"SnowRunnerManualGearbox";
    std::error_code error;
    std::filesystem::create_directories(store, error);
    log_open(store / L"ManualGearbox.log");
    log(std::string("Manual Gearbox ") + MG_VERSION + " loaded into " + utf8(module_path(nullptr).filename().wstring()));
    const auto ini = module_path(self).parent_path() / L"ManualGearbox.ini";
    load_config(ini);
    if (!config().enabled) {
        log("Disabled in ManualGearbox.ini");
        return;
    }
    bridge::init(store);
    hud::init(store / L"cache", bridge::url_prefix());
    files::patch_imports();
    if (HANDLE thread = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) CloseHandle(thread);
}

}

HMODULE module_handle() {
    return self;
}

FARPROC system_function(const char* name) {
    std::call_once(system_once, [] {
        wchar_t folder[MAX_PATH]{};
        const UINT size = GetSystemDirectoryW(folder, MAX_PATH);
        if (size && size < MAX_PATH) system_dinput = LoadLibraryW((std::wstring(folder) + L"\\dinput8.dll").c_str());
    });
    return system_dinput ? GetProcAddress(system_dinput, name) : nullptr;
}

}

extern "C" {

HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version, REFIID iid, LPVOID* out, LPUNKNOWN outer) {
    using Fn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    auto fn = reinterpret_cast<Fn>(mg::system_function("DirectInput8Create"));
    if (!fn) {
        if (out) *out = nullptr;
        return E_FAIL;
    }
    const HRESULT result = fn(instance, version, iid, out, outer);
    if (SUCCEEDED(result) && out && *out && !outer && (iid == mg::input::directinput_w || iid == mg::input::directinput_a)) mg::input::watch(*out);
    return result;
}

HRESULT WINAPI DllCanUnloadNow() {
    return S_FALSE;
}

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, LPVOID* out) {
    using Fn = HRESULT(WINAPI*)(REFCLSID, REFIID, LPVOID*);
    auto fn = reinterpret_cast<Fn>(mg::system_function("DllGetClassObject"));
    return fn ? fn(clsid, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllRegisterServer() {
    using Fn = HRESULT(WINAPI*)();
    auto fn = reinterpret_cast<Fn>(mg::system_function("DllRegisterServer"));
    return fn ? fn() : E_FAIL;
}

HRESULT WINAPI DllUnregisterServer() {
    using Fn = HRESULT(WINAPI*)();
    auto fn = reinterpret_cast<Fn>(mg::system_function("DllUnregisterServer"));
    return fn ? fn() : E_FAIL;
}

LPCVOID WINAPI GetdfDIJoystick() {
    using Fn = LPCVOID(WINAPI*)();
    auto fn = reinterpret_cast<Fn>(mg::system_function("GetdfDIJoystick"));
    return fn ? fn() : nullptr;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        mg::self = instance;
        DisableThreadLibraryCalls(instance);
        HMODULE pinned{};
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&DllMain), &pinned);
        mg::boot();
    }
    return TRUE;
}

}

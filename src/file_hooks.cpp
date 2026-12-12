#include "file_hooks.hpp"
#include "bridge.hpp"
#include "hud_pak.hpp"
#include "log.hpp"
#include "text.hpp"
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <string>

namespace mg::files {

namespace {

using CreateW = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CreateA = HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using AttributesW = DWORD(WINAPI*)(LPCWSTR);
using AttributesA = DWORD(WINAPI*)(LPCSTR);
using AttributesExW = BOOL(WINAPI*)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
using AttributesExA = BOOL(WINAPI*)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);

std::atomic<CreateW> create_w{&CreateFileW};
std::atomic<CreateA> create_a{&CreateFileA};
std::atomic<AttributesW> attributes_w{&GetFileAttributesW};
std::atomic<AttributesA> attributes_a{&GetFileAttributesA};
std::atomic<AttributesExW> attributes_ex_w{&GetFileAttributesExW};
std::atomic<AttributesExA> attributes_ex_a{&GetFileAttributesExA};
thread_local bool inside{};

struct Guard {
    bool entered;
    Guard() : entered(!inside) { inside = true; }
    ~Guard() {
        if (entered) inside = false;
    }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
};

bool is_gfx_pak(const std::wstring& path) {
    return folded(path).ends_with(L"/preload/paks/client/gfx.pak");
}

std::wstring redirect(const wchar_t* name, bool open, DWORD access, DWORD disposition) {
    if (!name || inside) return {};
    Guard guard;
    const DWORD error = GetLastError();
    std::wstring result;
    try {
        const auto path = normalized(name);
        std::filesystem::path reply;
        if (bridge::request(path, open, reply)) {
            result = reply.wstring();
        } else if (is_gfx_pak(path) && (!open || ((access & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) == 0 && disposition == OPEN_EXISTING))) {
            if (open) {
                const auto patched = hud::patched_gfx(std::filesystem::path(name));
                if (!patched.empty()) result = patched.wstring();
            }
        }
    } catch (...) {
        result.clear();
    }
    SetLastError(error);
    return result;
}

std::wstring widen(LPCSTR name) {
    if (!name) return {};
    const int size = MultiByteToWideChar(CP_ACP, 0, name, -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_ACP, 0, name, -1, result.data(), size);
    result.pop_back();
    return result;
}

HANDLE WINAPI hook_create_w(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags, HANDLE templ) {
    const auto target = redirect(name, true, access, disposition);
    return create_w.load()(target.empty() ? name : target.c_str(), access, share, security, disposition, flags, templ);
}

HANDLE WINAPI hook_create_a(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags, HANDLE templ) {
    if (name && !inside) {
        const auto target = redirect(widen(name).c_str(), true, access, disposition);
        if (!target.empty()) return create_w.load()(target.c_str(), access, share, security, disposition, flags, templ);
    }
    return create_a.load()(name, access, share, security, disposition, flags, templ);
}

DWORD WINAPI hook_attributes_w(LPCWSTR name) {
    const auto target = redirect(name, false, 0, 0);
    return attributes_w.load()(target.empty() ? name : target.c_str());
}

DWORD WINAPI hook_attributes_a(LPCSTR name) {
    if (name && !inside) {
        const auto target = redirect(widen(name).c_str(), false, 0, 0);
        if (!target.empty()) return attributes_w.load()(target.c_str());
    }
    return attributes_a.load()(name);
}

BOOL WINAPI hook_attributes_ex_w(LPCWSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID info) {
    const auto target = redirect(name, false, 0, 0);
    return attributes_ex_w.load()(target.empty() ? name : target.c_str(), level, info);
}

BOOL WINAPI hook_attributes_ex_a(LPCSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID info) {
    if (name && !inside) {
        const auto target = redirect(widen(name).c_str(), false, 0, 0);
        if (!target.empty()) return attributes_ex_w.load()(target.c_str(), level, info);
    }
    return attributes_ex_a.load()(name, level, info);
}

struct Replacement {
    const char* name;
    void* hook;
};

const Replacement replacements[] = {
    {"CreateFileW", reinterpret_cast<void*>(&hook_create_w)},
    {"CreateFileA", reinterpret_cast<void*>(&hook_create_a)},
    {"GetFileAttributesW", reinterpret_cast<void*>(&hook_attributes_w)},
    {"GetFileAttributesA", reinterpret_cast<void*>(&hook_attributes_a)},
    {"GetFileAttributesExW", reinterpret_cast<void*>(&hook_attributes_ex_w)},
    {"GetFileAttributesExA", reinterpret_cast<void*>(&hook_attributes_ex_a)},
};

void* replacement(const char* name) {
    for (const auto& item : replacements) {
        if (!std::strcmp(item.name, name)) return item.hook;
    }
    return nullptr;
}

int patch_module(HMODULE module) {
    if (!module) return 0;
    const auto base = reinterpret_cast<std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress) return 0;
    int patched = 0;
    for (auto* entry = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); entry->Name; ++entry) {
        if (!entry->OriginalFirstThunk) continue;
        const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + entry->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + entry->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const auto* import = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            void* hook = replacement(reinterpret_cast<const char*>(import->Name));
            if (!hook || reinterpret_cast<void*>(slots->u1.Function) == hook) continue;
            DWORD protection{};
            if (!VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), PAGE_READWRITE, &protection)) continue;
            slots->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
            VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), protection, &protection);
            ++patched;
        }
    }
    return patched;
}

template <class T>
void kernel_hook(HMODULE module, const char* name, void* hook, std::atomic<T>& original) {
    auto* target = reinterpret_cast<void*>(GetProcAddress(module, name));
    if (!target) return;
    void* trampoline{};
    if (MH_CreateHook(target, hook, &trampoline) != MH_OK) return;
    original = reinterpret_cast<T>(trampoline);
    if (MH_EnableHook(target) != MH_OK) {
        original = reinterpret_cast<T>(target);
        MH_RemoveHook(target);
    }
}

}

void patch_imports() {
    int count = patch_module(GetModuleHandleW(nullptr));
    count += patch_module(GetModuleHandleW(L"ucrtbase.dll"));
    if (!count) log("No file imports found to redirect");
}

void hook_kernel() {
    const auto status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return;
    HMODULE module = GetModuleHandleW(L"kernelbase.dll");
    if (!module) return;
    kernel_hook(module, "CreateFileW", reinterpret_cast<void*>(&hook_create_w), create_w);
    kernel_hook(module, "CreateFileA", reinterpret_cast<void*>(&hook_create_a), create_a);
    kernel_hook(module, "GetFileAttributesW", reinterpret_cast<void*>(&hook_attributes_w), attributes_w);
    kernel_hook(module, "GetFileAttributesA", reinterpret_cast<void*>(&hook_attributes_a), attributes_a);
    kernel_hook(module, "GetFileAttributesExW", reinterpret_cast<void*>(&hook_attributes_ex_w), attributes_ex_w);
    kernel_hook(module, "GetFileAttributesExA", reinterpret_cast<void*>(&hook_attributes_ex_a), attributes_ex_a);
}

}

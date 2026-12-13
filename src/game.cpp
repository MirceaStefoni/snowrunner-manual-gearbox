#include "game.hpp"
#include "gearbox.hpp"
#include "log.hpp"
#include <windows.h>
#include <MinHook.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace mg::game {

namespace {

using ShiftFn = bool (*)(void*, int);
using AutoFn = void (*)(void*);
using PowerFn = void (*)(void*, float);
using CurrentFn = void (*)(void*, void*);
using MaxGearFn = int (*)(const void*);
using RangeFn = bool (*)(void*);

constexpr std::uintptr_t action_offset = 0x68;
constexpr std::uintptr_t owner_offset = 0x30;
constexpr std::uintptr_t power_offset = 0x38;
constexpr std::uintptr_t auto_offset = 0x3C;
constexpr std::uintptr_t gear_offset = 0x70;
constexpr std::uintptr_t gears_offset = 0x58;
constexpr char action_type[] = ".?AVcombineTruckAction@combine@@";

ShiftFn shift_gear{};
ShiftFn disable_auto_and_shift{};
AutoFn shift_to_auto{};
PowerFn set_power_coef{};
CurrentFn set_current_vehicle{};
MaxGearFn get_max_gear{};
RangeFn shift_to_reverse{};
RangeFn shift_to_high{};

std::uintptr_t image_begin{}, image_end{};
std::atomic<std::uintptr_t> truck_control{};
std::vector<std::pair<std::uintptr_t, std::uintptr_t>> code;
thread_local int internal{};

struct Internal {
    Internal() { ++internal; }
    ~Internal() { --internal; }
    Internal(const Internal&) = delete;
    Internal& operator=(const Internal&) = delete;
};

template <class T>
bool read(std::uintptr_t address, T& value) {
    SIZE_T bytes{};
    return address > 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), &value, sizeof(value), &bytes) && bytes == sizeof(value);
}

bool in_image(std::uintptr_t address, std::size_t size) {
    return address >= image_begin && address + size <= image_end;
}

std::uintptr_t action_of(void* vehicle) {
    std::uintptr_t action{};
    read(reinterpret_cast<std::uintptr_t>(vehicle) + action_offset, action);
    return action;
}

bool is_truck_action(std::uintptr_t action) {
    std::uintptr_t table{}, locator{};
    if (!read(action, table) || !in_image(table - 8, 8) || !read(table - 8, locator) || !in_image(locator, 24)) return false;
    std::array<std::uint32_t, 6> header{};
    if (!read(locator, header) || header[0] != 1 || header[5] != locator - image_begin) return false;
    std::array<char, sizeof(action_type)> name{};
    const auto type = image_begin + header[3] + 16;
    return in_image(type, name.size()) && read(type, name) && std::equal(name.begin(), name.end(), action_type);
}

void scan_sections() {
    image_begin = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image_begin);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image_begin + dos->e_lfanew);
    image_end = image_begin + nt->OptionalHeader.SizeOfImage;
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (std::string(reinterpret_cast<const char*>(section[i].Name), 5) != ".text") continue;
        const auto begin = image_begin + section[i].VirtualAddress;
        code.emplace_back(begin, begin + section[i].Misc.VirtualSize);
    }
}

struct Snapshot {
    std::uintptr_t begin{};
    std::vector<std::uint8_t> bytes;
};

std::vector<Snapshot> snapshot() {
    std::vector<Snapshot> result;
    for (const auto& [begin, end] : code) {
        Snapshot section{begin, std::vector<std::uint8_t>(end - begin)};
        SIZE_T copied{};
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(begin), section.bytes.data(), section.bytes.size(), &copied) ||
            copied != section.bytes.size()) return {};
        result.push_back(std::move(section));
    }
    return result;
}

std::uintptr_t find(const std::vector<Snapshot>& sections, const char* signature) {
    std::istringstream stream(signature);
    std::string token;
    std::vector<int> pattern;
    while (stream >> token) pattern.push_back(token == "?" ? -1 : std::stoi(token, nullptr, 16));
    std::uintptr_t match{};
    for (const auto& section : sections) {
        const auto& bytes = section.bytes;
        for (std::size_t at = 0; at + pattern.size() <= bytes.size(); ++at) {
            if (bytes[at] != pattern[0]) continue;
            std::size_t i = 1;
            while (i < pattern.size() && (pattern[i] < 0 || bytes[at + i] == pattern[i])) ++i;
            if (i < pattern.size()) continue;
            if (match) return 0;
            match = section.begin + at;
        }
    }
    return match;
}

bool hook_shift_gear(void* vehicle, int gear) {
    if (!internal && gearbox::blocks(vehicle) && gear != gearbox::expected_gear()) return false;
    Internal guard;
    return shift_gear(vehicle, gear);
}

bool hook_disable_auto_and_shift(void* vehicle, int gear) {
    if (!internal && gearbox::blocks(vehicle)) return false;
    return disable_auto_and_shift(vehicle, gear);
}

void hook_shift_to_auto(void* vehicle) {
    if (!internal && gearbox::blocks(vehicle)) return;
    shift_to_auto(vehicle);
}

void hook_set_power_coef(void* vehicle, float coefficient) {
    if (!internal && gearbox::blocks(vehicle)) return;
    set_power_coef(vehicle, coefficient);
}

void hook_set_current_vehicle(void* control, void* vehicle) {
    truck_control = reinterpret_cast<std::uintptr_t>(control);
    set_current_vehicle(control, vehicle);
}

struct Target {
    const char* name;
    const char* signature;
    void* hook;
    void** original;
    std::uintptr_t address{};
};

}

bool attach() {
    scan_sections();
    if (code.empty()) {
        log("Game code section not found");
        return false;
    }
    std::array<Target, 8> targets{{
        {"ShiftGear", "48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 20 48 8B 81 48 01 00 00 48 8B F1 48 B9 FF FF FF FF FF FF 00 FF 8B FA 48 23 C1 74",
         reinterpret_cast<void*>(&hook_shift_gear), reinterpret_cast<void**>(&shift_gear)},
        {"ShiftToAuto", "40 57 48 81 EC 80 00 00 00 48 8B 41 68 48 8B F9 48 89 9C 24 90 00 00 00 0F 29 7C 24 60 C6 40 3C 01 48 8B 41 60 48 8B 90 30 02 00 00 0F 10 8A 30 02 00 00 0F 59 8A 70 01 00 00",
         reinterpret_cast<void*>(&hook_shift_to_auto), reinterpret_cast<void**>(&shift_to_auto)},
        {"DisableAutoAndShift", "48 8B 41 68 C6 40 3C 00 E9",
         reinterpret_cast<void*>(&hook_disable_auto_and_shift), reinterpret_cast<void**>(&disable_auto_and_shift)},
        {"SetPowerCoef", "48 8B 41 68 F3 0F 11 48 38 C3",
         reinterpret_cast<void*>(&hook_set_power_coef), reinterpret_cast<void**>(&set_power_coef)},
        {"SetCurrentVehicle", "48 8B C4 53 57 48 81 EC 98 00 00 00 48 8B FA 48 8B D9 48 39 51 08 0F 84 ? ? ? ? 48 89 68 E8 48 83 C1 70 48 89 70 E0 4C 89 70 D8 4C 89 78 D0",
         reinterpret_cast<void*>(&hook_set_current_vehicle), reinterpret_cast<void**>(&set_current_vehicle)},
        {"GetMaxGear", "48 8B 41 68 48 8B 50 58 48 8B 48 60 48 3B D1 75 ? 33 C0 C3 48 2B CA 48 C1 F9 02 8D 41 FE",
         nullptr, reinterpret_cast<void**>(&get_max_gear)},
        {"ShiftToReverse", "BA FF FF FF FF E9 ? ? ? ? CC", nullptr, reinterpret_cast<void**>(&shift_to_reverse)},
        {"ShiftToHigh", "40 53 48 83 EC 20 48 8B D9 E8 ? ? ? ? 48 8B CB 8D 50 01 48 83 C4 20 5B", nullptr, reinterpret_cast<void**>(&shift_to_high)},
    }};

    bool complete = false;
    for (int attempt = 0; attempt < 120 && !complete; ++attempt) {
        if (attempt) Sleep(500);
        const auto sections = snapshot();
        complete = !sections.empty();
        for (auto& target : targets) {
            if (!target.address && !sections.empty()) target.address = find(sections, target.signature);
            complete = complete && target.address;
        }
    }
    for (const auto& target : targets) {
        char line[128]{};
        if (target.address) std::snprintf(line, sizeof(line), "%s found at +0x%llx", target.name, static_cast<unsigned long long>(target.address - image_begin));
        else std::snprintf(line, sizeof(line), "%s not found", target.name);
        log(line);
    }
    if (!complete) return false;

    const auto status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return false;
    std::vector<void*> created;
    bool ok = true;
    for (const auto& target : targets) {
        if (!target.hook) {
            *target.original = reinterpret_cast<void*>(target.address);
            continue;
        }
        auto* address = reinterpret_cast<void*>(target.address);
        if (MH_CreateHook(address, target.hook, target.original) != MH_OK || MH_QueueEnableHook(address) != MH_OK) {
            ok = false;
            break;
        }
        created.push_back(address);
    }
    if (ok && MH_ApplyQueued() == MH_OK) return true;
    for (auto* address : created) MH_RemoveHook(address);
    log("Gearbox hooks could not be installed");
    return false;
}

void* current_vehicle() {
    std::uintptr_t vehicle{};
    const auto control = truck_control.load();
    return control && read(control + 8, vehicle) ? reinterpret_cast<void*>(vehicle) : nullptr;
}

int max_gear(void* vehicle) {
    std::array<std::uintptr_t, 2> range{};
    const auto action = action_of(vehicle);
    if (!action || !read(action + gears_offset, range) || range[1] < range[0]) return 0;
    const auto entries = (range[1] - range[0]) / 4;
    return entries >= 3 && entries <= 64 ? int(entries) - 2 : 0;
}

bool valid(void* vehicle) {
    const auto action = action_of(vehicle);
    std::uintptr_t owner{};
    return action && is_truck_action(action) && read(action + owner_offset, owner) && owner == reinterpret_cast<std::uintptr_t>(vehicle);
}

int gear(void* vehicle) {
    int value{};
    const auto action = action_of(vehicle);
    return action && read(action + gear_offset, value) ? value : 0;
}

bool automatic_mode(void* vehicle) {
    std::uint8_t value{};
    const auto action = action_of(vehicle);
    return action && read(action + auto_offset, value) && value != 0;
}

float power_coefficient(void* vehicle) {
    float value{1.0f};
    const auto action = action_of(vehicle);
    if (action) read(action + power_offset, value);
    return value;
}

bool shift(void* vehicle, int target) {
    Internal guard;
    return disable_auto_and_shift(vehicle, target);
}

void automatic(void* vehicle) {
    Internal guard;
    shift_to_auto(vehicle);
}

void power(void* vehicle, float coefficient) {
    Internal guard;
    set_power_coef(vehicle, coefficient);
}

bool reverse(void* vehicle) {
    Internal guard;
    return shift_to_reverse(vehicle);
}

bool high(void* vehicle) {
    Internal guard;
    return shift_to_high(vehicle);
}

}

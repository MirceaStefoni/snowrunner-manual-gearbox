#include "bridge.hpp"
#include "log.hpp"
#include "model.hpp"
#include "text.hpp"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <sstream>
#include <vector>

namespace mg::bridge {

namespace {

enum Part : int {
    PassR = 1 << 0,
    PassH = 1 << 1,
    PassL = 1 << 2,
    EndLowUp = 1 << 5,
    EndLowDown = 1 << 6,
};

const char* part_names[] = {"pass_r", "pass_h", "pass_l", "pass_n", "pass_a", "end_l_up", "end_l_down", "end_l_up_ex",
                            "end_l_down_ex", "way_l_up", "way_l_down", "way_l_up_ex", "way_l_down_ex", "link_l_up",
                            "link_l_down", "link_l_up_exp", "link_l_down_exp"};

std::mutex mutex;
std::filesystem::path folder;
std::wstring folder_key;
constexpr int slots = 4;
State state;
std::uint64_t published{};
Report last;
std::uint64_t last_request{};
std::uint64_t last_shown{};
int last_parts{-1};
long long slot_sequence[slots]{-1, -1, -1, -1};

int caps_from(int parts) {
    int caps = 0;
    if (parts & PassR) caps |= CapReverse;
    if (parts & PassH) caps |= CapHigh;
    if (parts & PassL) caps |= CapLow;
    if (parts & EndLowUp) caps |= CapLowPlus;
    if (parts & EndLowDown) caps |= CapLowMinus;
    return caps;
}

void describe_parts(int parts) {
    std::string text = "HUD parts visible:";
    bool any = false;
    for (int i = 0; i < int(std::size(part_names)); ++i) {
        if (parts & (1 << i)) {
            text += std::string(" ") + part_names[i];
            any = true;
        }
    }
    if (!any) text += " none";
    log(text);
}

std::string render() {
    const bool fresh = GetTickCount64() - published < 1000;
    std::ostringstream out;
    out << "v=1&active=" << (fresh && state.active ? 1 : 0) << "&count=" << state.count << "&caps=" << state.caps
        << "&mode=" << state.mode << "&gear=" << state.gear << "&lever=" << (state.lever ? 1 : 0) << "&grab=" << state.grab
        << "&cx=" << std::lround(state.cursor_x) << "&cy=" << std::lround(state.cursor_y) << "\n";
    return out.str();
}

std::filesystem::path slot_file(int slot) {
    return folder / (L"state_" + std::to_wstring(slot) + L".txt");
}

void write_slot(int slot) {
    const auto text = render();
    HANDLE file = CreateFileW(slot_file(slot).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD done{};
    WriteFile(file, text.data(), DWORD(text.size()), &done, nullptr);
    CloseHandle(file);
}

bool parse(const std::wstring& name, std::vector<long long>& values) {
    if (!name.starts_with(L"hud_") || !name.ends_with(L".txt")) return false;
    std::wistringstream input(name.substr(4, name.size() - 8));
    std::wstring item;
    while (std::getline(input, item, L'_')) {
        try {
            std::size_t used{};
            values.push_back(std::stoll(item, &used));
            if (used != item.size()) return false;
        } catch (...) {
            return false;
        }
    }
    return values.size() == 5 && values[0] >= 0;
}

}

void init(const std::filesystem::path& target) {
    std::lock_guard lock(mutex);
    folder = target;
    folder_key = folded(normalized(folder.wstring()));
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    std::filesystem::remove(folder / L"state.txt", error);
    std::filesystem::remove(folder / L"state.txt.tmp", error);
    for (int slot = 0; slot < slots; ++slot) write_slot(slot);
}

std::string url_prefix() {
    return "file:///" + utf8(normalized(folder.wstring())) + "/hud";
}

bool request(const std::wstring& path, bool open, std::filesystem::path& reply) {
    const auto slash = path.find_last_of(L'/');
    if (slash == std::wstring::npos || folded(path.substr(0, slash)) != folder_key) return false;
    std::vector<long long> values;
    if (!parse(path.substr(slash + 1), values)) return false;
    std::lock_guard lock(mutex);
    if (open) {
        const int flags = int(values[1]);
        const int parts = int(values[2]);
        const auto now = GetTickCount64();
        if (flags & 1) {
            last_shown = now;
            last.caps = caps_from(parts);
            if (parts != last_parts) {
                last_parts = parts;
                describe_parts(parts);
            }
        }
        last.angle = values[4] * 3.14159265358979323846 / 180.0;
        last_request = now;
    }
    const int slot = int(values[0] % slots);
    if (slot_sequence[slot] != values[0]) {
        slot_sequence[slot] = values[0];
        write_slot(slot);
    }
    reply = slot_file(slot);
    return true;
}

Report report() {
    std::lock_guard lock(mutex);
    Report result = last;
    const auto now = GetTickCount64();
    result.alive = last_request && now - last_request < 1000;
    result.shown = result.alive && last_shown && now - last_shown < 500;
    return result;
}

void publish(const State& next) {
    std::lock_guard lock(mutex);
    state = next;
    published = GetTickCount64();
}

}

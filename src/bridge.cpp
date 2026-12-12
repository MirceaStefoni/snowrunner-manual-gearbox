#include "bridge.hpp"
#include "input.hpp"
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
std::filesystem::path state_file;
std::string written;
State state;
std::uint64_t published{};
Report last;
std::uint64_t last_request{};
int last_parts{-1};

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
        << "&mode=" << state.mode << "&gear=" << state.gear << "&lever=" << (state.lever ? 1 : 0)
        << "&cx=" << std::lround(state.cursor_x) << "&cy=" << std::lround(state.cursor_y) << "\n";
    return out.str();
}

void write_state() {
    auto text = render();
    if (text == written && std::filesystem::exists(state_file)) return;
    auto temporary = state_file;
    temporary += L".tmp";
    FILE* stream = _wfopen(temporary.c_str(), L"wb");
    if (!stream) return;
    std::fwrite(text.data(), 1, text.size(), stream);
    std::fclose(stream);
    if (MoveFileExW(temporary.c_str(), state_file.c_str(), MOVEFILE_REPLACE_EXISTING)) written = text;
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
    return values.size() == 7;
}

}

void init(const std::filesystem::path& target) {
    std::lock_guard lock(mutex);
    folder = target;
    folder_key = folded(normalized(folder.wstring()));
    state_file = folder / L"state.txt";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    write_state();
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
        last.shown = flags & 1;
        if (last.shown) {
            last.caps = caps_from(parts);
            if (parts != last_parts) {
                last_parts = parts;
                describe_parts(parts);
            }
        }
        if (values[3] > 0) last.scale = values[3] / 1000.0;
        last.angle = values[4] * 3.14159265358979323846 / 180.0;
        last_request = GetTickCount64();
        input::hud_mouse(double(values[5]), double(values[6]));
    }
    write_state();
    reply = state_file;
    return true;
}

Report report() {
    std::lock_guard lock(mutex);
    Report result = last;
    result.alive = last_request && GetTickCount64() - last_request < 1000;
    if (!result.alive) result.shown = false;
    return result;
}

void publish(const State& next) {
    std::lock_guard lock(mutex);
    state = next;
    published = GetTickCount64();
}

}

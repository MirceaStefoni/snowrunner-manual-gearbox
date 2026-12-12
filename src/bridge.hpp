#pragma once
#include <filesystem>
#include <string>

namespace mg::bridge {

struct Report {
    bool alive{};
    bool shown{};
    int caps{-1};
    double scale{0.36};
    double angle{};
};

struct State {
    bool active{};
    int count{};
    int caps{};
    int mode{};
    int gear{};
    bool lever{};
    double cursor_x{};
    double cursor_y{};
};

void init(const std::filesystem::path& folder);
std::string url_prefix();
bool request(const std::wstring& path, bool open, std::filesystem::path& reply);
Report report();
void publish(const State& state);

}

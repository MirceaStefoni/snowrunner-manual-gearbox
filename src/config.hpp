#pragma once
#include <array>
#include <filesystem>
#include <string>

namespace mg {

constexpr int Unset = -2;

struct KeyboardConfig {
    bool enabled{};
    int modifier{}, left{}, up{}, right{}, down{}, shift_up{}, shift_down{};
    double speed{};
};

struct MouseConfig {
    bool enabled{};
    double sensitivity{};
    double snap{};
};

struct ControllerConfig {
    bool enabled{};
    int port{}, modifier{}, shift_up{}, shift_down{}, toggle{};
    double deadzone{}, speed{};
};

struct WheelConfig {
    bool enabled{};
    std::wstring device;
    std::array<int, 8> gears{};
    int reverse{}, shift_up{}, shift_down{}, lever{}, pov{}, toggle{};
    double speed{};
};

struct Config {
    bool enabled{};
    bool start_manual{};
    int toggle_key{};
    KeyboardConfig keyboard;
    MouseConfig mouse;
    ControllerConfig controller;
    WheelConfig wheel;
};

void load_config(const std::filesystem::path& file);
const Config& config();

}

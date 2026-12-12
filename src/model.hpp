#pragma once
#include <string>

namespace mg {

enum class Mode : int { Neutral, Forward, Reverse, High, Low, LowPlus, LowMinus };

struct Gear {
    Mode mode{Mode::Neutral};
    int number{};
    bool operator==(const Gear&) const = default;
};

enum Caps : int {
    CapReverse = 1,
    CapHigh = 2,
    CapLow = 4,
    CapLowPlus = 8,
    CapLowMinus = 16,
};

inline std::string describe(Gear gear) {
    switch (gear.mode) {
    case Mode::Forward: return std::to_string(gear.number);
    case Mode::Reverse: return "R";
    case Mode::High: return "H";
    case Mode::Low: return "L";
    case Mode::LowPlus: return "L+";
    case Mode::LowMinus: return "L-";
    default: return "N";
    }
}

}

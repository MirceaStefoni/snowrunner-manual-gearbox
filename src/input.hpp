#pragma once
#include "model.hpp"

namespace mg::input {

struct Frame {
    bool toggle{};
    bool lever{};
    double mouse_x{}, mouse_y{};
    double gate_x{}, gate_y{};
    int sequential{};
    bool direct{};
    Gear gear{};
};

void start();
Frame take();
void hud_mouse(double dx, double dy);
bool focused();

}

#pragma once
#include "model.hpp"
#include <windows.h>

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
void run(void (*tick)());
Frame take();
double seconds();
void watch(void* object);
extern const GUID directinput_w;
extern const GUID directinput_a;
bool focused();

}

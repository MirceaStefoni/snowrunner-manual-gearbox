#include "gearbox.hpp"
#include "bridge.hpp"
#include "config.hpp"
#include "game.hpp"
#include "gate.hpp"
#include "input.hpp"
#include "log.hpp"
#include "model.hpp"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <atomic>
#include <cmath>
#include <mutex>
#include <optional>

namespace mg::gearbox {

namespace {

constexpr double low_default = 0.45;
constexpr double low_plus = 1.0;
constexpr double low_minus = 0.2;

std::recursive_mutex mutex;
std::atomic<void*> engaged{};
std::atomic<int> expected{};
std::atomic<void*> vehicle{};
std::uint64_t vehicle_since{};
bool manual{};
bool started{};
int count{};
int caps{};
Gear selected{};
double normal_power{1.0};
bool lever{};
int grabs{};
double last_tick{};
Gate gate;

Tuning tuning() {
    Tuning result;
    result.snap = config().mouse.snap;
    return result;
}

bool is_low(Mode mode) {
    return mode == Mode::Low || mode == Mode::LowPlus || mode == Mode::LowMinus;
}

int native_index(Gear gear) {
    switch (gear.mode) {
    case Mode::Forward: return gear.number;
    case Mode::Reverse: return -1;
    case Mode::High: return count + 1;
    case Mode::Neutral: return 0;
    default: return 1;
    }
}

bool available(Gear gear) {
    switch (gear.mode) {
    case Mode::Neutral: return true;
    case Mode::Forward: return gear.number >= 1 && gear.number <= count;
    case Mode::Reverse: return caps & CapReverse;
    case Mode::High: return caps & CapHigh;
    case Mode::Low: return caps & CapLow;
    case Mode::LowPlus: return caps & CapLowPlus;
    case Mode::LowMinus: return caps & CapLowMinus;
    }
    return false;
}

double low_coefficient(Mode mode) {
    if (mode == Mode::LowPlus) return low_plus;
    if (mode == Mode::LowMinus) return low_minus;
    return low_default;
}

std::string ranges() {
    std::string text;
    if (caps & CapReverse) text += " R";
    if (caps & CapHigh) text += " H";
    if (caps & CapLow) text += " L";
    if (caps & CapLowPlus) text += " L+";
    if (caps & CapLowMinus) text += " L-";
    return text.empty() ? " none" : text;
}

std::string power_text(float value) {
    char text[16]{};
    std::snprintf(text, sizeof(text), "%.2f", value);
    return text;
}

bool apply(void* truck, Gear target) {
    const int index = native_index(target);
    bool ok = false;
    if (is_low(target.mode)) ok = game::shift(truck, 1) || game::gear(truck) == 1;
    else if (target.mode == Mode::Reverse) ok = game::reverse(truck) || game::gear(truck) == index;
    else if (target.mode == Mode::High) ok = game::high(truck) || game::gear(truck) == index;
    else ok = game::shift(truck, index) || game::gear(truck) == index;
    if (!ok) return false;
    if (target.mode != Mode::Neutral) game::power(truck, float(is_low(target.mode) ? low_coefficient(target.mode) : normal_power));
    if (!(selected == target)) log("Gear " + describe(target) + ", power " + power_text(game::power_coefficient(truck)));
    selected = target;
    expected = index;
    return true;
}

Gear adopt(void* truck) {
    const int native = game::gear(truck);
    if (native < 0) return (caps & CapReverse) ? Gear{Mode::Reverse, 0} : Gear{};
    if (native == 0) return {};
    if (native > count) return (caps & CapHigh) ? Gear{Mode::High, 0} : Gear{Mode::Forward, count};
    const float power = game::power_coefficient(truck);
    if (native == 1 && !game::automatic_mode(truck) && power < 0.99f) {
        if ((caps & CapLowMinus) && power < 0.3f) return {Mode::LowMinus, 0};
        if (caps & CapLow) return {Mode::Low, 0};
    }
    return {Mode::Forward, native};
}

void engage(void* truck) {
    const Gear start = adopt(truck);
    const float power = game::power_coefficient(truck);
    normal_power = game::automatic_mode(truck) && power >= 1.0f && power <= 1.2f ? power : 1.0;
    log("Power in automatic " + power_text(power) + ", manual gears use " + power_text(float(normal_power)));
    if (!apply(truck, start)) apply(truck, Gear{});
    engaged = truck;
    gate.configure(count, caps);
    gate.tune(tuning());
    gate.place(selected);
    lever = false;
    log("Manual gearbox on: " + std::to_string(count) + " gears, ranges" + ranges() + ", in " + describe(selected));
}

void release(void* truck, bool to_automatic) {
    engaged = nullptr;
    lever = false;
    if (to_automatic && selected.mode != Mode::Reverse && selected.mode != Mode::Neutral) {
        game::power(truck, float(normal_power));
        game::automatic(truck);
    }
    log(to_automatic ? "Manual gearbox off, automatic restored" : "Manual gearbox paused");
}

Gear sequential(int steps) {
    int current = 0;
    if (selected.mode == Mode::Forward) current = selected.number;
    else if (selected.mode == Mode::High) current = count;
    const int next = std::clamp(current + steps, 0, count);
    return next ? Gear{Mode::Forward, next} : Gear{};
}

void drive(void* truck, const input::Frame& frame, const bridge::Report& hud, double seconds) {
    const bool usable = hud.shown && input::focused();
    const bool held = usable && frame.lever;
    if (held && !lever) {
        gate.grab();
        ++grabs;
    }
    if (!held && lever) gate.release();
    lever = held;
    std::optional<Gear> request;
    if (usable && frame.direct) {
        request = frame.gear.mode == Mode::Forward && frame.gear.number > count ? Gear{} : frame.gear;
    } else if (usable && frame.sequential) {
        request = sequential(frame.sequential);
    }
    if (request) {
        if (!(*request == selected) && available(*request)) apply(truck, *request);
        gate.place(selected);
        return;
    }
    const bool moving = held && (frame.mouse_x || frame.mouse_y || frame.gate_x || frame.gate_y);
    if (moving) {
        const double gain = config().mouse.sensitivity;
        const double c = std::cos(hud.angle), s = std::sin(hud.angle);
        gate.push((c * frame.mouse_x + s * frame.mouse_y) * gain + frame.gate_x, (-s * frame.mouse_x + c * frame.mouse_y) * gain + frame.gate_y);
    }
    const Gear gear = gate.update(seconds, held, moving);
    if (!(gear == selected)) {
        if (!available(gear) || !apply(truck, gear)) gate.place(selected);
    }
}

void publish() {
    bridge::State state;
    state.active = engaged.load() != nullptr && engaged.load() == vehicle.load();
    state.count = count;
    state.caps = caps;
    state.mode = int(selected.mode);
    state.gear = selected.number;
    state.lever = lever;
    state.grab = grabs;
    state.cursor_x = gate.x();
    state.cursor_y = gate.y();
    bridge::publish(state);
}

}

void service() {
    std::lock_guard lock(mutex);
    const auto now = GetTickCount64();
    const double clock = input::seconds();
    const double seconds = last_tick > 0 ? std::clamp(clock - last_tick, 0.0, 0.1) : 0.0;
    last_tick = clock;
    if (!started) {
        manual = config().start_manual;
        started = true;
    }
    const auto frame = input::take();
    if (frame.toggle) {
        manual = !manual;
        log(manual ? "Manual mode selected" : "Automatic mode selected");
    }
    void* truck = game::current_vehicle();
    if (truck != vehicle.load()) {
        engaged = nullptr;
        vehicle = truck;
        vehicle_since = now;
        selected = {};
        lever = false;
    }
    if (!truck || !game::valid(truck)) {
        if (engaged.load()) engaged = nullptr;
        publish();
        return;
    }
    const int gears = game::max_gear(truck);
    if (now == vehicle_since) log("Truck detected with " + std::to_string(gears) + " gears, " + (manual ? "manual" : "automatic") + " mode");
    const auto hud = bridge::report();
    const bool active = engaged.load() == truck;
    const bool wanted = manual && hud.alive && hud.caps >= 0 && gears >= 1 && now - vehicle_since > 400;
    if (wanted && !active) {
        count = gears;
        caps = hud.caps;
        engage(truck);
    } else if (!wanted && active) {
        release(truck, !manual);
    } else if (active && (gears != count || (hud.shown && hud.caps != caps))) {
        count = gears;
        if (hud.shown) caps = hud.caps;
        log("Gearbox changed: " + std::to_string(count) + " gears, ranges" + ranges());
        if (!available(selected)) apply(truck, Gear{});
        expected = native_index(selected);
        gate.configure(count, caps);
        gate.tune(tuning());
        gate.place(selected);
    }
    if (engaged.load() == truck) drive(truck, frame, hud, seconds);
    publish();
}

bool blocks(void* truck) {
    return truck && engaged.load() == truck;
}

int expected_gear() {
    return expected.load();
}

}

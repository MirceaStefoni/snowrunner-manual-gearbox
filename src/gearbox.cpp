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
DWORD owner{};
DWORD ticker{};
std::uint64_t vehicle_since{};
std::uint64_t last_tick{};
bool manual{};
bool started{};
int count{};
int caps{};
Gear selected{};
bool low_power{};
bool lever{};
Gate gate;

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

bool apply(void* truck, Gear target) {
    const int index = native_index(target);
    bool ok = false;
    if (is_low(target.mode)) {
        ok = game::shift(truck, 1) || game::gear(truck) == 1;
        if (ok) game::power(truck, float(low_coefficient(target.mode)));
    } else {
        if (low_power && target.mode != Mode::Neutral) game::automatic(truck);
        if (target.mode == Mode::Reverse) ok = game::reverse(truck);
        else if (target.mode == Mode::High) ok = game::high(truck);
        else ok = game::shift(truck, index);
        ok = ok || game::gear(truck) == index;
    }
    if (!ok) return false;
    selected = target;
    expected = index;
    if (is_low(target.mode)) low_power = true;
    else if (target.mode != Mode::Neutral) low_power = false;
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
    low_power = is_low(start.mode) || !game::automatic_mode(truck);
    if (!apply(truck, start)) apply(truck, Gear{});
    engaged = truck;
    gate.configure(count, caps);
    gate.begin(selected);
    lever = false;
    log("Manual gearbox on: " + std::to_string(count) + " gears, ranges" + ranges() + ", in " + describe(selected));
}

void release(void* truck, bool to_automatic) {
    engaged = nullptr;
    lever = false;
    if (to_automatic && selected.mode != Mode::Reverse && selected.mode != Mode::Neutral) game::automatic(truck);
    log(to_automatic ? "Manual gearbox off, automatic restored" : "Manual gearbox paused");
}

Gear sequential(int steps) {
    int current = 0;
    if (selected.mode == Mode::Forward) current = selected.number;
    else if (selected.mode == Mode::High) current = count;
    const int next = std::clamp(current + steps, 0, count);
    return next ? Gear{Mode::Forward, next} : Gear{};
}

void drive(void* truck, const input::Frame& frame, const bridge::Report& hud, double elapsed, std::uint64_t now) {
    const bool usable = hud.shown && input::focused();
    const bool held = usable && frame.lever;
    if (held != lever) {
        gate.begin(selected);
        lever = held;
    }
    std::optional<Gear> request;
    bool moved = false;
    if (usable && frame.direct) {
        request = frame.gear.mode == Mode::Forward && frame.gear.number > count ? Gear{} : frame.gear;
    } else if (usable && frame.sequential) {
        request = sequential(frame.sequential);
    } else if (held && (frame.mouse_x || frame.mouse_y || frame.gate_x || frame.gate_y)) {
        const double scale = std::clamp(hud.scale, 0.05, 4.0) / config().mouse.sensitivity;
        const double c = std::cos(hud.angle), s = std::sin(hud.angle);
        const double x = (c * frame.mouse_x + s * frame.mouse_y) / scale + frame.gate_x;
        const double y = (-s * frame.mouse_x + c * frame.mouse_y) / scale + frame.gate_y;
        request = gate.move(x, y, now);
        moved = true;
    }
    if (request && available(*request) && !(*request == selected)) {
        if (apply(truck, *request)) {
            if (!moved) gate.begin(selected);
        } else {
            gate.begin(selected);
        }
    }
    gate.animate(elapsed);
}

void publish() {
    bridge::State state;
    state.active = engaged.load() != nullptr && engaged.load() == vehicle.load();
    state.count = count;
    state.caps = caps;
    state.mode = int(selected.mode);
    state.gear = selected.number;
    state.lever = lever;
    state.cursor_x = gate.x();
    state.cursor_y = gate.y();
    bridge::publish(state);
}

}

void on_vehicle(void* next) {
    std::lock_guard lock(mutex);
    owner = GetCurrentThreadId();
    if (next == vehicle.load()) return;
    engaged = nullptr;
    vehicle = next;
    ticker = 0;
    vehicle_since = GetTickCount64();
    selected = {};
    lever = false;
    publish();
}

void on_tick(void* truck, int gears) {
    if (!truck || truck != vehicle.load()) return;
    std::lock_guard lock(mutex);
    if (truck != vehicle.load()) return;
    if (!ticker) {
        ticker = GetCurrentThreadId();
        log(ticker == owner ? "Gearbox updates run on the vehicle thread" : "Gearbox updates run on a separate game thread");
    }
    if (GetCurrentThreadId() != ticker) return;
    const auto now = GetTickCount64();
    if (now - last_tick < 4) return;
    const double elapsed = std::clamp((now - last_tick) / 1000.0, 0.0, 0.05);
    last_tick = now;
    if (!started) {
        manual = config().start_manual;
        started = true;
    }
    const auto frame = input::take();
    if (frame.toggle) {
        manual = !manual;
        log(manual ? "Manual mode selected" : "Automatic mode selected");
    }
    const auto hud = bridge::report();
    const bool active = engaged.load() == truck;
    const bool wanted = manual && hud.alive && hud.caps >= 0 && gears >= 1 && now - vehicle_since > 400 && game::valid(truck);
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
        gate.begin(selected);
    }
    if (engaged.load() == truck) drive(truck, frame, hud, elapsed, now);
    publish();
}

bool blocks(void* truck) {
    return truck && engaged.load() == truck;
}

int expected_gear() {
    return expected.load();
}

}

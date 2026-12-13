#include "gate.hpp"
#include "layout.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace mg {

namespace {

constexpr double tiny = 1e-6;
constexpr double hold = 1.6;
constexpr double junction = 0.5;
constexpr double settle = 0.12;
constexpr double spring = 6.0;
constexpr double dwell = 0.06;

}

int Gate::add(double x, double y, Gear gear) {
    nodes_.push_back({{x, y}, gear});
    links_.emplace_back();
    return int(nodes_.size()) - 1;
}

void Gate::join(int a, int b) {
    edges_.emplace_back(a, b);
    links_[a].push_back(b);
    links_[b].push_back(a);
}

double Gate::length(int a, int b) const {
    return std::hypot(nodes_[b].point.x - nodes_[a].point.x, nodes_[b].point.y - nodes_[a].point.y);
}

Gate::Point Gate::point(const Spot& spot) const {
    if (nodes_.empty()) return {};
    const Point& a = nodes_[spot.a].point;
    if (spot.a == spot.b) return a;
    const Point& b = nodes_[spot.b].point;
    const double t = spot.t / length(spot.a, spot.b);
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

bool Gate::same(const Spot& left, const Spot& right) const {
    const Point l = point(left), r = point(right);
    return std::hypot(l.x - r.x, l.y - r.y) < 0.01;
}

int Gate::node_of(const Spot& spot) const {
    if (spot.a == spot.b || spot.t < tiny) return spot.a;
    if (length(spot.a, spot.b) - spot.t < tiny) return spot.b;
    return -1;
}

double Gate::cost(int from, const Spot& to) const {
    if (const int node = node_of(to); node >= 0) return distance_[from][node];
    return std::min(distance_[from][to.a] + to.t, distance_[from][to.b] + length(to.a, to.b) - to.t);
}

double Gate::cost(const Spot& from, int to) const {
    if (const int node = node_of(from); node >= 0) return distance_[node][to];
    return std::min(from.t + distance_[from.a][to], length(from.a, from.b) - from.t + distance_[from.b][to]);
}

void Gate::configure(int count, int caps) {
    nodes_.clear();
    edges_.clear();
    links_.clear();
    count = std::max(count, 1);

    const int columns = (count + ((caps & CapReverse) ? 1 : 0) + 1) / 2;
    const bool any_low = caps & (CapLow | CapLowPlus | CapLowMinus);
    const int low_rail = any_low ? add(layout::low_x, layout::rail_y) : -1;

    std::vector<int> rail;
    for (int column = 0; column < columns; ++column) {
        rail.push_back(add(layout::first_x + column * layout::column_spacing, layout::rail_y));
        if (column) join(rail[column - 1], rail[column]);
    }
    center_ = rail[(columns - 1) / 2];
    if (low_rail >= 0) join(low_rail, rail.front());

    int first = -1;
    for (int n = 1; n <= count; ++n) {
        const int column = (n - 1) / 2;
        const double y = (n - 1) % 2 ? layout::lower_y : layout::upper_y;
        const int gear = add(layout::first_x + column * layout::column_spacing, y, {Mode::Forward, n});
        join(rail[column], gear);
        if (n == 1) first = gear;
    }
    if (caps & CapReverse) {
        const int column = count / 2;
        join(rail[column], add(layout::first_x + column * layout::column_spacing, layout::lower_y, {Mode::Reverse, 0}));
    }
    if (caps & CapHigh) {
        const int bend = add(layout::high_x, layout::high_bend_y);
        nodes_[bend].rest = false;
        join(first, bend);
        join(bend, add(layout::high_x, layout::high_y, {Mode::High, 0}));
    }
    if (caps & (CapLow | CapLowPlus)) {
        const int low = add(layout::low_x, layout::low_y, (caps & CapLow) ? Gear{Mode::Low, 0} : Gear{});
        join(low_rail, low);
        if (caps & CapLowPlus) join(low, add(layout::low_x, layout::low_plus_y, {Mode::LowPlus, 0}));
    }
    if (caps & CapLowMinus) join(low_rail, add(layout::low_x, layout::low_minus_y, {Mode::LowMinus, 0}));

    const int size = int(nodes_.size());
    const double far = std::numeric_limits<double>::infinity();
    distance_.assign(size, std::vector<double>(size, far));
    next_.assign(size, std::vector<int>(size, -1));
    for (int i = 0; i < size; ++i) {
        distance_[i][i] = 0;
        next_[i][i] = i;
    }
    for (const auto& [a, b] : edges_) {
        distance_[a][b] = distance_[b][a] = length(a, b);
        next_[a][b] = b;
        next_[b][a] = a;
    }
    for (int k = 0; k < size; ++k) {
        for (int i = 0; i < size; ++i) {
            for (int j = 0; j < size; ++j) {
                if (distance_[i][k] + distance_[k][j] < distance_[i][j]) {
                    distance_[i][j] = distance_[i][k] + distance_[k][j];
                    next_[i][j] = next_[i][k];
                }
            }
        }
    }

    low_ = high_ = nodes_.front().point;
    for (const auto& node : nodes_) {
        low_ = {std::min(low_.x, node.point.x), std::min(low_.y, node.point.y)};
        high_ = {std::max(high_.x, node.point.x), std::max(high_.y, node.point.y)};
    }
    knob_ = target_ = {center_, center_, 0};
    hand_ = nodes_[center_].point;
    idle_ = 0;
}

void Gate::place(Gear gear) {
    if (nodes_.empty()) return;
    int target = -1;
    if (gear.mode == Mode::Neutral) {
        const int current = node_of(knob_);
        if (current >= 0 && nodes_[current].rest && !gear_node(current)) {
            target = current;
        } else {
            const Point at = point(knob_);
            double best = std::numeric_limits<double>::infinity();
            for (int i = 0; i < int(nodes_.size()); ++i) {
                if (gear_node(i) || !nodes_[i].rest) continue;
                const double d = std::hypot(nodes_[i].point.x - at.x, nodes_[i].point.y - at.y);
                if (d < best) {
                    best = d;
                    target = i;
                }
            }
        }
    } else {
        for (int i = 0; i < int(nodes_.size()); ++i) {
            if (nodes_[i].gear == gear) target = i;
        }
    }
    if (target < 0) target = center_;
    knob_ = target_ = {target, target, 0};
    hand_ = nodes_[target].point;
    idle_ = 0;
    seated_ = dwell;
}

void Gate::grab() {
    hand_ = point(knob_);
    idle_ = 0;
}

void Gate::push(double dx, double dy) {
    if (nodes_.empty()) return;
    hand_.x = std::clamp(hand_.x + dx, low_.x - tuning_.margin, high_.x + tuning_.margin);
    hand_.y = std::clamp(hand_.y + dy, low_.y - tuning_.margin, high_.y + tuning_.margin);
}

Gate::Spot Gate::aim() const {
    const int seated = node_of(knob_);
    if (seated >= 0 && gear_node(seated) && same(knob_, target_)) {
        const Point at = nodes_[seated].point;
        if (std::hypot(hand_.x - at.x, hand_.y - at.y) < tuning_.snap * hold) return {seated, seated, 0};
    }
    int snapped = -1;
    double ratio = 1.0;
    for (int i = 0; i < int(nodes_.size()); ++i) {
        if (!nodes_[i].rest) continue;
        const double radius = tuning_.snap * (gear_node(i) ? 1.0 : junction);
        const double d = std::hypot(hand_.x - nodes_[i].point.x, hand_.y - nodes_[i].point.y) / radius;
        if (d < ratio) {
            ratio = d;
            snapped = i;
        }
    }
    if (snapped >= 0) return {snapped, snapped, 0};
    Spot best{center_, center_, 0};
    double nearest = std::numeric_limits<double>::infinity();
    for (const auto& [a, b] : edges_) {
        const Point p = nodes_[a].point, q = nodes_[b].point;
        const double ex = q.x - p.x, ey = q.y - p.y, span = ex * ex + ey * ey;
        const double t = std::clamp(((hand_.x - p.x) * ex + (hand_.y - p.y) * ey) / span, 0.0, 1.0);
        const double d = std::hypot(p.x + ex * t - hand_.x, p.y + ey * t - hand_.y);
        if (d < nearest) {
            nearest = d;
            best = {a, b, t * std::sqrt(span)};
        }
    }
    return best;
}

void Gate::step(int towards, double& budget) {
    Spot from = knob_;
    if (from.a == from.b || node_of(from) >= 0) {
        const int at = node_of(from);
        from = {at, towards, 0};
    } else if (towards == from.a) {
        from = {from.b, from.a, length(from.a, from.b) - from.t};
    }
    const double size = length(from.a, from.b);
    double stop = size;
    const bool on_edge = node_of(target_) < 0 &&
                         ((target_.a == from.a && target_.b == from.b) || (target_.a == from.b && target_.b == from.a));
    if (on_edge) {
        const double along = target_.a == from.a ? target_.t : size - target_.t;
        if (along >= from.t) stop = along;
    }
    const double move = std::min(budget, stop - from.t);
    from.t += move;
    budget -= move;
    if (size - from.t < tiny) from = {from.b, from.b, 0};
    knob_ = from;
}

void Gate::advance(double budget) {
    for (int i = 0; i < 64 && budget > tiny; ++i) {
        if (same(knob_, target_)) {
            knob_ = target_;
            return;
        }
        const int at = node_of(knob_);
        const int goal = node_of(target_);
        if (at >= 0) {
            if (goal >= 0) {
                step(next_[at][goal], budget);
            } else if (at == target_.a) {
                step(target_.b, budget);
            } else if (at == target_.b) {
                step(target_.a, budget);
            } else {
                const double via_a = distance_[at][target_.a] + target_.t;
                const double via_b = distance_[at][target_.b] + length(target_.a, target_.b) - target_.t;
                step(next_[at][via_a <= via_b ? target_.a : target_.b], budget);
            }
            continue;
        }
        const bool shared = (knob_.a == target_.a && knob_.b == target_.b) || (knob_.a == target_.b && knob_.b == target_.a);
        if (shared && goal < 0) {
            const double along = target_.a == knob_.a ? target_.t : length(knob_.a, knob_.b) - target_.t;
            step(along >= knob_.t ? knob_.b : knob_.a, budget);
            continue;
        }
        const double size = length(knob_.a, knob_.b);
        const double via_a = knob_.t + cost(knob_.a, target_);
        const double via_b = size - knob_.t + cost(knob_.b, target_);
        step(via_a <= via_b ? knob_.a : knob_.b, budget);
    }
}

int Gate::nearest_rest() const {
    int best = center_;
    double shortest = std::numeric_limits<double>::infinity();
    for (int i = 0; i < int(nodes_.size()); ++i) {
        if (!nodes_[i].rest) continue;
        const double d = cost(knob_, i);
        if (d < shortest) {
            shortest = d;
            best = i;
        }
    }
    return best;
}

void Gate::release() {
    if (nodes_.empty()) return;
    const int goal = node_of(target_);
    if (goal >= 0 && nodes_[goal].rest) return;
    const int seat = nearest_rest();
    target_ = {seat, seat, 0};
}

Gear Gate::update(double seconds, bool held, bool moving) {
    if (nodes_.empty()) return {};
    seconds = std::clamp(seconds, 0.0, 0.1);
    if (held) {
        idle_ = moving ? 0 : idle_ + seconds;
        const int at = node_of(knob_);
        if (idle_ > settle && at >= 0 && gear_node(at) && same(knob_, target_)) {
            const Point at = point(knob_);
            const double k = std::min(1.0, seconds * spring);
            hand_.x += (at.x - hand_.x) * k;
            hand_.y += (at.y - hand_.y) * k;
        }
        target_ = aim();
    }
    advance(tuning_.speed * seconds);
    if (!held) hand_ = point(knob_);
    held_ = held;
    seated_ = same(knob_, target_) && node_of(knob_) >= 0 ? seated_ + seconds : 0;
    return engaged();
}

Gear Gate::engaged() const {
    const int at = node_of(knob_);
    if (at < 0 || !same(knob_, target_)) return {};
    if (held_ && gear_node(at) && seated_ < dwell) return {};
    return nodes_[at].gear;
}

}

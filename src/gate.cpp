#include "gate.hpp"
#include "layout.hpp"
#include <algorithm>
#include <cmath>

namespace mg {

int Gate::add(double x, double y, Gear gear) {
    nodes_.push_back({{x, y}, gear});
    edges_.emplace_back();
    return int(nodes_.size()) - 1;
}

void Gate::join(int a, int b, bool bend) {
    edges_[a].push_back({b, bend});
    edges_[b].push_back({a, bend});
}

Gate::Point Gate::toward(const Edge& edge) const {
    return edge.bend ? Point{layout::high_x, layout::high_bend_y} : nodes_[edge.target].point;
}

void Gate::configure(int count, int caps) {
    nodes_.clear();
    edges_.clear();
    path_.clear();
    node_ = -1;
    intent_x_ = intent_y_ = 0;
    last_move_ = 0;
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
    if (caps & CapHigh) join(first, add(layout::high_x, layout::high_y, {Mode::High, 0}), true);
    if (caps & (CapLow | CapLowPlus)) {
        const int low = add(layout::low_x, layout::low_y, (caps & CapLow) ? Gear{Mode::Low, 0} : Gear{});
        join(low_rail, low);
        if (caps & CapLowPlus) join(low, add(layout::low_x, layout::low_plus_y, {Mode::LowPlus, 0}));
    }
    if (caps & CapLowMinus) join(low_rail, add(layout::low_x, layout::low_minus_y, {Mode::LowMinus, 0}));
    cursor_ = nodes_[center_].point;
}

void Gate::begin(Gear selected) {
    if (nodes_.empty()) return;
    int target = center_;
    if (selected.mode == Mode::Neutral) {
        if (node_ >= 0 && neutral(node_)) {
            target = node_;
        } else {
            double best = 1e30;
            for (int i = 0; i < int(nodes_.size()); ++i) {
                if (!neutral(i)) continue;
                const double distance = std::hypot(nodes_[i].point.x - cursor_.x, nodes_[i].point.y - cursor_.y);
                if (distance < best) {
                    best = distance;
                    target = i;
                }
            }
        }
    } else {
        for (int i = 0; i < int(nodes_.size()); ++i) {
            if (nodes_[i].gear == selected) {
                target = i;
                break;
            }
        }
    }
    node_ = target;
    cursor_ = nodes_[target].point;
    path_.clear();
    intent_x_ = intent_y_ = 0;
    last_move_ = 0;
}

Gear Gate::move(double dx, double dy, std::uint64_t now) {
    if (node_ < 0) return {};
    if (now - last_move_ > 100) intent_x_ = intent_y_ = 0;
    last_move_ = now;
    if (dx * intent_x_ < 0) intent_x_ = 0;
    if (dy * intent_y_ < 0) intent_y_ = 0;
    if (neutral(node_)) {
        if (std::abs(dx) > std::abs(dy) * 1.55) {
            dy = 0;
            intent_y_ = 0;
        } else if (std::abs(dy) > std::abs(dx) * 1.55) {
            dx = 0;
            intent_x_ = 0;
        }
    }
    intent_x_ += dx;
    intent_y_ += dy;

    for (int step = 0; step < 16 && path_.size() < 24; ++step) {
        const Point start = nodes_[node_].point;
        int chosen = -1;
        double best = -1, cost = 0;
        bool chosen_x = false, possible_x = false, possible_y = false;
        for (int i = 0; i < int(edges_[node_].size()); ++i) {
            const Point end = toward(edges_[node_][i]);
            const double ex = end.x - start.x, ey = end.y - start.y;
            const bool horizontal = std::abs(ex) > std::abs(ey);
            const double intent = horizontal ? intent_x_ : intent_y_;
            if (intent * (horizontal ? ex : ey) <= 0) continue;
            (horizontal ? possible_x : possible_y) = true;
            const double threshold = std::clamp(std::hypot(ex, ey) * (horizontal ? 0.65 : 1.0 / 3.0), 18.0, 90.0);
            if (std::abs(intent) < threshold) continue;
            double score = std::abs(intent);
            if (neutral(node_) && horizontal) score *= 1.55;
            if (score > best) {
                best = score;
                chosen = i;
                cost = threshold;
                chosen_x = horizontal;
            }
        }
        if (chosen < 0) {
            if (!possible_x) intent_x_ = possible_y ? std::clamp(intent_x_, -90.0, 90.0) : 0;
            if (!possible_y) intent_y_ = possible_x ? std::clamp(intent_y_, -40.0, 40.0) : 0;
            break;
        }
        const Edge edge = edges_[node_][chosen];
        double& spent = chosen_x ? intent_x_ : intent_y_;
        spent -= std::copysign(cost, spent);
        if (edge.bend) path_.push_back({layout::high_x, layout::high_bend_y});
        node_ = edge.target;
        path_.push_back(nodes_[node_].point);
    }
    return nodes_[node_].gear;
}

void Gate::animate(double seconds) {
    double budget = 3000.0 * std::clamp(seconds, 0.0, 0.05);
    while (!path_.empty() && budget > 0) {
        const Point target = path_.front();
        const double dx = target.x - cursor_.x, dy = target.y - cursor_.y;
        const double distance = std::hypot(dx, dy);
        if (distance <= budget) {
            cursor_ = target;
            path_.pop_front();
            budget -= distance;
        } else {
            cursor_.x += dx * budget / distance;
            cursor_.y += dy * budget / distance;
            break;
        }
    }
}

}

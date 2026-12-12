#pragma once
#include "model.hpp"
#include <cstdint>
#include <deque>
#include <vector>

namespace mg {

class Gate {
public:
    void configure(int count, int caps);
    void begin(Gear selected);
    Gear move(double dx, double dy, std::uint64_t now);
    void animate(double seconds);
    double x() const { return cursor_.x; }
    double y() const { return cursor_.y; }

private:
    struct Point { double x{}, y{}; };
    struct Node { Point point; Gear gear; };
    struct Edge { int target{}; bool bend{}; };

    int add(double x, double y, Gear gear = {});
    void join(int a, int b, bool bend = false);
    Point toward(const Edge& edge) const;
    bool neutral(int node) const { return nodes_[node].gear.mode == Mode::Neutral; }

    std::vector<Node> nodes_;
    std::vector<std::vector<Edge>> edges_;
    std::deque<Point> path_;
    Point cursor_;
    int node_{-1};
    int center_{};
    double intent_x_{}, intent_y_{};
    std::uint64_t last_move_{};
};

}

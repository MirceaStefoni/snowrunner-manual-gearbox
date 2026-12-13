#pragma once
#include "model.hpp"
#include <utility>
#include <vector>

namespace mg {

struct Tuning {
    double snap{34.0};
    double speed{2600.0};
    double margin{36.0};
};

class Gate {
public:
    struct Point { double x{}, y{}; };
    struct Node { Point point; Gear gear; bool rest{true}; };

    void configure(int count, int caps);
    void tune(const Tuning& tuning) { tuning_ = tuning; }
    const Tuning& tuning() const { return tuning_; }
    void place(Gear gear);
    void grab();
    void push(double dx, double dy);
    void release();
    Gear update(double seconds, bool held, bool moving);

    double x() const { return point(knob_).x; }
    double y() const { return point(knob_).y; }
    double hand_x() const { return hand_.x; }
    double hand_y() const { return hand_.y; }
    bool settled() const { return same(knob_, target_); }
    const std::vector<Node>& nodes() const { return nodes_; }
    const std::vector<std::pair<int, int>>& edges() const { return edges_; }

private:
    struct Spot { int a{}; int b{}; double t{}; };

    int add(double x, double y, Gear gear = {});
    void join(int a, int b);
    double length(int a, int b) const;
    Point point(const Spot& spot) const;
    bool same(const Spot& left, const Spot& right) const;
    int node_of(const Spot& spot) const;
    double cost(int from, const Spot& to) const;
    double cost(const Spot& from, int to) const;
    bool gear_node(int node) const { return nodes_[node].gear.mode != Mode::Neutral; }
    Spot aim() const;
    void advance(double budget);
    void step(int towards, double& budget);
    int nearest_rest() const;
    Gear engaged() const;

    Tuning tuning_;
    std::vector<Node> nodes_;
    std::vector<std::pair<int, int>> edges_;
    std::vector<std::vector<int>> links_;
    std::vector<std::vector<double>> distance_;
    std::vector<std::vector<int>> next_;
    Point low_{}, high_{};
    int center_{};
    Spot knob_{}, target_{};
    Point hand_{};
    double idle_{};
    double seated_{};
    bool held_{};
};

}

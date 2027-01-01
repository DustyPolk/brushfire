// Strokes for the tests of whole brushes.
#pragma once

#include <cmath>
#include <functional>
#include <random>
#include <vector>

#include "hands.hpp"
#include "paint/numbers.hpp"

namespace strokes {

using namespace hands;

inline constexpr uint64_t MS = 1'000'000, START = 1'000'000'000;
inline const Colors PAINTS{0x2080e0, 0xf04010};

inline std::vector<Point> line(Point a, Point b, int pieces = 60) {
    std::vector<Point> out;
    for (int i = 0; i <= pieces; i++) out.push_back(plus(a, times(minus(b, a), double(i) / pieces)));
    return out;
}

// Something to paint on: a wide stripe that is not quite solid.
inline void underpaint(Drawing& d, Point at = {}) { stripe(d, faint(with(FULL, 120), 0.8f), 0x60a040, at.x - 150, at.x + 250, at.y + 60); }

// A hand with a pen that is never quite sure: it presses, leans and turns differently all the time, and rests now and then.
inline std::vector<Touch> restless(uint32_t seed, int touches, Point at = {}, double pace = 5) {
    std::mt19937 bits(seed);
    auto any = [&](double lo, double hi) { return lo + (hi - lo) * double(bits()) / 4294967296.0; };
    std::vector<Touch> out;
    Touch t{at.x, at.y, float(any(0.1, 0.5)), float(any(0, 50)), START, float(any(-0.5, 0.5)), float(any(0, 1))};
    double dir = any(0, 6), press = double(*t.pressure);
    for (int i = 0; i < touches; i++) {
        out.push_back(t);
        dir += any(-0.4, 0.4);
        t.x += std::cos(dir) * pace, t.y += std::sin(dir) * pace;
        press = clamp(press + any(-0.1, 0.15), 0.0, 1.0);
        t.pressure = float(press), t.tilt = clamp(t.tilt + float(any(-4, 4)), 0.0f, 80.0f);
        t.toward += float(any(-0.03, 0.03)), t.twist += float(any(-0.03, 0.03));
        t.at_ns += uint64_t(any(1, 15)) * MS + (bits() % 12 == 0 ? 250 * MS : 0);
    }
    return out;
}

// Draws that, and shows as many pictures between two touches as `pictures` says, at times that it makes up.
inline void draw(Drawing& d, const Brush& b, const std::vector<Touch>& touches, const std::function<int()>& pictures = [] { return 0; }, Seen seen = 1) {
    d.press(b, PAINTS, seen, touches[0]);
    for (size_t i = 1; i <= touches.size(); i++) {
        const uint64_t from = touches[i - 1].at_ns, to = i < touches.size() ? touches[i].at_ns : from + 300 * MS;
        const int n = pictures();
        for (int k = 1; k <= n; k++) d.tick(from + (to - from) * uint64_t(k) / uint64_t(n + 1));
        if (i < touches.size()) d.follow(touches[i]);
        else d.tick(to);  // it rests there for a moment, so that an airbrush goes on
    }
    d.lift();
}

inline uint64_t drawn(const Brush& b, const std::vector<Touch>& touches, const std::function<int()>& pictures = [] { return 0; }) {
    Drawing d;
    underpaint(d);
    draw(d, b, touches, pictures, Seen(1.5, 0.4, true));
    return hash_of(d);
}

}  // namespace strokes

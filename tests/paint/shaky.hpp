// What a shaky hand draws.
#pragma once

#include <vector>

#include "paint/shape.hpp"

namespace shaky {

using namespace paint;

inline bool near(Point a, Point b, double off) { return length(minus(a, b)) <= off; }

// A place that a hand misses by up to `off`: slowly to and fro, and with a tremble on top of that.
inline Point missed(Point p, size_t i, double off) {
    double t = double(i);
    return plus(p, times({std::sin(t * 0.13 + 1) * 0.7 + std::sin(t * 1.9) * 0.3, std::cos(t * 0.17) * 0.7 + std::cos(t * 2.3) * 0.3}, off));
}

// From corner to corner.
inline std::vector<Point> by_hand(const std::vector<Point>& corners, double off) {
    std::vector<Point> out;
    for (size_t i = 1; i < corners.size(); i++) {
        const Point way = minus(corners[i], corners[i - 1]);
        const size_t n = std::max<size_t>(size_t(length(way) / 4), 2);
        for (size_t k = 0; k < n; k++) out.push_back(missed(plus(corners[i - 1], times(way, double(k) / double(n))), out.size(), off));
    }
    out.push_back(corners.back());
    return out;
}

// Part of an ellipse, from one angle to another in degrees.
inline std::vector<Point> arc(Point mid, double w, double h, double from, double to, double off) {
    std::vector<Point> out;
    for (size_t i = 0; i <= 150; i++) {
        double a = (from + (to - from) * double(i) / 150) * std::numbers::pi / 180;
        out.push_back(missed(plus(mid, {w * std::cos(a), h * std::sin(a)}), i, off));
    }
    return out;
}

}  // namespace shaky

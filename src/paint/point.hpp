// Places on the canvas, and ways from one to another.
#pragma once

#include <cmath>
#include <numbers>

namespace paint {

struct Point {
    double x = 0, y = 0;
    bool operator==(const Point&) const = default;
};

inline Point plus(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
inline Point minus(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
inline Point times(Point a, double k) { return {a.x * k, a.y * k}; }
inline double dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
inline double cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }  // above 0: b is to the right of a
inline double length(Point a) { return std::hypot(a.x, a.y); }
inline double angle(Point a) { return std::atan2(a.y, a.x); }
inline Point rotate(Point a, double r) {
    double c = std::cos(r), s = std::sin(r);
    return {a.x * c - a.y * s, a.x * s + a.y * c};
}

constexpr double STEP = std::numbers::pi / 12;  // exact angles go in steps of 15 degrees
inline double in_steps(double a) { return std::round(a / STEP) * STEP; }

}  // namespace paint

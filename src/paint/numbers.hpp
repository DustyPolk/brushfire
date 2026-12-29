// The few ways to count that the pixels depend on (section 4 of the specification).
#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

namespace paint {

// port: math
inline double smoothstep(double a, double b, double x) {
    if (x <= a) return 0;
    if (x >= b) return 1;
    double t = (x - a) / (b - a);
    return t * t * (3 - 2 * t);
}
inline double lerp(double a, double b, double t) { return std::lerp(a, b, t); }
inline float lerp(float a, float b, float t) { return float(std::lerp(double(a), double(b), double(t))); }
template <class T> T clamp(T x, T lo, T hi) { return x < lo ? lo : x > hi ? hi : x; }

// To a whole number without undefined behavior: cut off toward zero, NaN is 0, and what does not fit becomes the
// nearest number that does.
template <class Int> Int whole_number(double x) {
    if (!(x == x)) return 0;
    // One past the largest is a power of two, so it is exact as a double.
    constexpr double past = 2.0 * double(std::numeric_limits<Int>::max() / 2 + 1);
    if (x >= past) return std::numeric_limits<Int>::max();
    if (x <= double(std::numeric_limits<Int>::min())) return std::numeric_limits<Int>::min();
    return Int(x);
}

}  // namespace paint

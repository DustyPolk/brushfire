#include "paint/turns.hpp"

#include <algorithm>

namespace paint {

namespace {

// Of a number from 0 to 1/8 of a turn, to the last few bits.
double sine(double turns) {
    const double x = turns * (2 * std::numbers::pi), x2 = x * x;
    double sum = 0;
    for (int i = 15; i >= 3; i -= 2) sum = (1 + sum) * (-x2 / (i * (i - 1)));
    return x * (1 + sum);
}
double cosine(double turns) {
    const double x = turns * (2 * std::numbers::pi), x2 = x * x;
    double sum = 0;
    for (int i = 16; i >= 2; i -= 2) sum = (1 + sum) * (-x2 / (i * (i - 1)));
    return 1 + sum;
}

// Of a number from 0 to 1, in turns.
double arc(double t) {
    // Half the angle twice. What is left is below 0.2, where the sum needs few terms.
    for (int i = 0; i < 2; i++) t = t / (1 + std::sqrt(1 + t * t));
    const double t2 = t * t;
    double sum = 0;
    for (int i = 21; i >= 1; i -= 2) sum = 1.0 / i - t2 * sum;
    return 4 * t * sum / (2 * std::numbers::pi);
}

}  // namespace

Point heading(double turns) {
    const double t = turns - std::floor(turns);
    const int eighth = std::min(int(t * 8), 7);
    // Counted from the nearest quarter, and so never by more than an eighth.
    const int quarter = (eighth + 1) / 2 % 4;
    const double off = t - (eighth + 1) / 2 * 0.25;
    const double c = cosine(std::abs(off)), s = off < 0 ? -sine(-off) : sine(off);
    switch (quarter) {
        case 0: return {c, s};
        case 1: return {-s, c};
        case 2: return {-c, -s};
        default: return {s, -c};
    }
}

double turns_of(Point way) {
    const double x = std::abs(way.x), y = std::abs(way.y);
    if (!(x + y > 0)) return 0;
    double t = y <= x ? arc(y / x) : 0.25 - arc(x / y);
    if (way.x < 0) t = 0.5 - t;
    return way.y < 0 ? -t : t;
}

}  // namespace paint

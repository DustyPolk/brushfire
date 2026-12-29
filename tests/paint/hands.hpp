// What the tests of the engine draw with, and what they look at.
#pragma once

#include <initializer_list>
#include <optional>
#include <vector>

#include "paint/drawing.hpp"
#include "prints.hpp"

namespace hands {

using namespace paint;

inline constexpr Brush INK{Tool::Ink, 10, 1, 0};
inline constexpr Brush MARKER{Tool::Marker, 20, 0.5f, 0};
inline constexpr Brush FULL{Tool::Marker, 40, 1, 0};
inline constexpr Brush RUBBER{Tool::Eraser, 40, 1, 0};
inline constexpr uint32_t BLACK = 0, RED = 0x0000ff;

inline Brush with(Brush b, float size) { b.size = size; return b; }
inline Brush faint(Brush b, float opacity) { b.opacity = opacity; return b; }
inline Brush smooth(Brush b, float much) { b.smooth = much; return b; }

// Draws through some places, one every 8 ms, and lifts the pen.
inline void draw(Drawing& d, Brush brush, uint32_t color, std::optional<float> pressure, const std::vector<Point>& places) {
    uint64_t at = 1'000'000'000;
    for (size_t i = 0; i < places.size(); i++) {
        Touch t{places[i].x, places[i].y, pressure, 0, at};
        if (i == 0) d.press(brush, color, 1, t);
        else d.follow(t);
        d.tick(at + 4'000'000);
        at += 8'000'000;
    }
    d.lift();
}

// Paints a wide line across from x0 to x1 at some height.
inline void stripe(Drawing& d, Brush brush, uint32_t color, double x0, double x1, double y) {
    d.press(brush, color, 1, {x0, y, 1.0f, 0, 1'000'000'000});
    d.follow({x1, y, 1.0f, 0, 1'020'000'000});
    d.lift();
}

inline uint32_t alpha(const Drawing& d, int64_t x, int64_t y) { return d.pixel(x, y) >> 24; }

// How many pixels in a row, going down from (x, y0), are at least half covered.
inline int thickness(const Drawing& d, int64_t x, int64_t y0, int64_t y1) {
    int n = 0;
    for (int64_t y = y0; y < y1; y++) n += alpha(d, x, y) >= 128;
    return n;
}

// The largest difference between the channels of two pixels.
inline int apart(uint32_t a, uint32_t b) {
    int most = 0;
    for (int s : {0, 8, 16, 24}) most = std::max(most, std::abs(int((a >> s) & 255) - int((b >> s) & 255)));
    return most;
}

inline uint64_t hash_of(const Drawing& d) { return print_of(d.layer().sheet).hash; }

}  // namespace hands

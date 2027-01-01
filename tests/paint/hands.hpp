// What the tests of the engine draw with, and what they look at.
#pragma once

#include <initializer_list>
#include <optional>
#include <vector>

#include "paint/drawing.hpp"
#include "paint/pixels.hpp"
#include "prints.hpp"

namespace hands {

using namespace paint;

inline const Brush INK{basic(Tool::Ink), 10, 1, 0};
inline const Brush MARKER{basic(Tool::Marker), 20, 0.5f, 0};
inline const Brush FULL{basic(Tool::Marker), 40, 1, 0};
inline const Brush RUBBER{basic(Tool::Eraser), 40, 1, 0};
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

// Selects what is inside of a line, and takes that up.
inline Picked take_up(Drawing& d, const std::vector<Point>& around) {
    d.select(around, Joins::New);
    return d.take_up();
}

inline uint64_t hash_of(const Drawing& d) { return print_of(d.layer().sheet).hash; }

}  // namespace hands

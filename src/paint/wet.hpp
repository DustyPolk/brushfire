// Wet paint: a brush that mixes what it lays with what is on the canvas. docs/brush-suite.md has the formulas, see "Wet mix".
//
// It carries one row of colors across the stroke. With each stamp it changes some of that for what it meets on the canvas, and
// lays it together with its own paint. So the stamps go one after the other. All that comes of them is in the planes that other
// brushes have as well: the canvas is what was there before times 1 - `amount`, and the colors on top of that.
#pragma once

#include <array>
#include <cmath>
#include <functional>
#include <vector>

#include "paint/stamp.hpp"

namespace paint {

// Nearly e to the -x, with nothing but numbers that are the same everywhere.
inline double fade(double x) {
    double v = 1 / (1 + x / 64);
    for (int i = 0; i < 6; i++) v *= v;
    return v;
}
// And nearly x to the power of n, for x from 0 to 1. With 1 for n it is x itself.
inline double power(double x, double n) {
    if (n <= 0 || x <= 0) return n <= 0 ? 1 : 0;
    for (int i = 0; i < 6; i++) x = std::sqrt(x);
    return fade(64 * n * (1 / x - 1));
}

// Red, green and blue times alpha, up to 255, and alpha, up to 1.
using Rgba = std::array<float, 4>;
using Canvas = std::function<Rgba(Point)>;  // what is on a place by now

// The stroke is split into so many lanes, side by side. This has one color for each of them, channel by channel, and some room behind
// for reading eight at once.
constexpr int LANES = 16;
using Lane = float[LANES + 8];
struct Row { alignas(32) Lane of[4] = {}; };

// What the brush has with it from one stamp to the next.
struct Load {
    Row carried;
    Row laid;            // by the last stamp, to go over from that into the next one
    Point across;        // from the first lane to the last one
    bool down = false;   // it has touched the canvas
};

// What one stamp lays.
struct Ink {
    Row row;
    Point across;        // a place that is so far from the middle of the stamp is so many lanes from that of the row
    float strong = 1;    // how much of it
    // The outlines of stamps would show where the ink changes from one to the next. So over the last `seam` places of each lane it
    // gets stronger by and by, `turns` tells how much of that is needed. Paint that builds up does the same in front.
    float seam = 0, turns = 0;
    bool builds = false;
    alignas(32) Lane front = {}, end = {};  // how far from the middle a lane begins and ends, the way that the stroke goes
};

// Lets the brush touch the canvas where the stamp is.
Ink take_up(Load& load, const Kit& kit, const Stamp& stamp, const Canvas& canvas);
// Lays the ink on a tile whose corner is at `ox`, `oy` on the canvas. Says whether the stamp is on it at all.
bool lay_ink(const Planes& to, Patch on, const Kit& kit, const Stamp& stamp, const Ink& ink, double ox, double oy);

// The canvas under a stamp and around it as it looks from afar: squares of `size` places, `many` in a row, and four numbers for each.
struct Afar {
    int many = 0;
    double size = 1;
    Point corner;
    std::vector<float> squares;
};
Afar from_afar(const Stamp& stamp, const Canvas& canvas);
// Lets the paint on a tile run into what is around it, so that it gets more like that. The same as `lay_ink` otherwise.
bool blur(const Planes& to, Patch on, const Kit& kit, const Stamp& stamp, const Afar& afar, double ox, double oy);

}  // namespace paint

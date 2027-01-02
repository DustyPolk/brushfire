// The brush that blends: it takes paint up, carries it along and mixes it into what it passes (the Smudge tool of
// Photoshop).
//
// A tile that is blended has a finer copy, `fine`: 4 * AREA floats from 0 to 255, first all red, then all green, blue
// and alpha. Rounding after every dab would make long strokes muddy.
#pragma once

#include <cstdint>
#include <vector>

#include "paint/cover.hpp"
#include "paint/stamp.hpp"
#include "paint/tip.hpp"

namespace paint {

void refine(float* fine, const Pixels& from, const Blocks& on);
// The alpha of `beside` holds it off, as in `blend`.
void coarsen(uint32_t* to, const float* fine, const Pixels& before, const Blocks& on, bool keeps, const uint32_t* beside = nullptr);

// The tip as a square of side * side pixels around the middle of a dab, and what the brush carries along with it.
struct Finger {
    int64_t side = 0;
    std::vector<float> tip;            // row by row
    std::vector<int> from, to;         // of each row, the part that the tip can be on
    std::vector<float> carried;        // planar as `fine`
};
Finger finger_of(const Tip& tip);

struct Rub {         // what one dab does on one tile
    float* fine;
    Patch on;
    int64_t ox, oy;  // where the tile is on the canvas
    int64_t x, y;    // and the corner of the finger's square
    float strength;
    bool first;
};
// Dabs of the finger, in their order. Each goes `strength * tip` of the way from a pixel to what the finger carries, and
// keeps `strength` of what it carried. The first dab only takes up.
void smear(Finger& finger, const std::vector<Rub>& rubs);

// That is the plain round brush. Any other one blends with its own tip, so its stamps are like those that paint. They go one after
// the other, and what comes of them is in the same planes as with wet paint, see wet.hpp.

// What such a brush carries: a square around the middle of its stamps.
struct Carried {
    int64_t side = 0;
    std::vector<float> colors;  // red, green and blue times alpha, up to 255, and alpha, up to 1. Planar, with some room beside each row
    Point at;                   // the middle of the stamp that has left it like this
    float extent = 0;           // and how far that went. Farther out there is nothing
    bool down = false;          // it has touched the canvas
};
Carried carry(float extent);  // for stamps that go no farther from their middle than this
// What one stamp does on a tile whose corner is at `ox`, `oy`. Each pixel in the patch goes toward what the brush brings there, by how
// strong the stamp is. The brush keeps some of what it `has` and takes up the pixel for the rest, also beside the patch: that is what it
// has `next`. The first stamp only takes up.
void smudge(const Planes& to, const Pixels& before, Patch on, const Kit& kit, const Stamp& stamp, const Carried& has, Carried& next, double ox,
            double oy);

}  // namespace paint

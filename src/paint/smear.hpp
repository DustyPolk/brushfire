// The brush that blends: it takes paint up, carries it along and mixes it into what it passes (the Smudge tool of
// Photoshop).
//
// A tile that is blended has a finer copy, `fine`: 4 * AREA floats from 0 to 255, first all red, then all green, blue
// and alpha. Rounding after every dab would make long strokes muddy.
#pragma once

#include <cstdint>
#include <vector>

#include "paint/cover.hpp"
#include "paint/tip.hpp"

namespace paint {

void refine(float* fine, const Pixels& from, Patch on);
// The alpha of `beside` holds it off, as in `blend`.
void coarsen(uint32_t* to, const float* fine, const Pixels& before, Patch on, bool keeps, const uint32_t* beside = nullptr);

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

}  // namespace paint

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
void coarsen(uint32_t* to, const float* fine, const Pixels& before, Patch on, bool keeps);

// The tip as a square of side * side pixels around the middle of a dab, and what the brush carries along with it.
struct Finger {
    int64_t side = 0;
    std::vector<float> tip;            // row by row
    std::vector<int> from, to;         // of each row, the part that the tip can be on
    std::vector<float> carried;        // planar as `fine`, one plane after the other
};
Finger finger_of(const Tip& tip);

// One dab of the finger whose square has its corner at (cx, cy) on the tile. It goes `strength * tip` of the way from
// each pixel to what it carries, and keeps `strength` of what it carried. The first dab only takes up.
void smear(float* fine, Finger& finger, Patch on, int64_t cx, int64_t cy, float strength, bool first);

}  // namespace paint

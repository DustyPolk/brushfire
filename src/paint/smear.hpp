// The brush that blends: it takes paint up, carries it along and mixes it into what it passes.
//
// A tile that is blended has a finer copy, `fine`: 4 * AREA floats from 0 to 255, first all red, then all green, blue
// and alpha. Rounding after every dab would make long strokes muddy.
#pragma once

#include <cstdint>

#include "paint/cover.hpp"

namespace paint {

void refine(float* fine, const Pixels& from, Patch on);
void coarsen(uint32_t* to, const float* fine, const Pixels& before, Patch on, bool keeps);
// One dab. `carried` is a square of side * side pixels, planar as well, with its corner at (cx, cy) on the tile.
void smear(float* fine, float* carried, Patch on, int64_t cx, int64_t cy, int64_t side, Spot p, float keep, float lay);

}  // namespace paint

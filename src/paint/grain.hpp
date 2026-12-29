// The paper: one height map from 0 to 1 for every tile. Its edges meet.
#pragma once

#include <cstdint>
#include <vector>

namespace paint {

float height(uint32_t x, uint32_t y, uint32_t seed);
std::vector<float> make_grain();

// The one that all strokes feel. It is made when it is first asked for.
const std::vector<float>& paper_grain();

}  // namespace paint

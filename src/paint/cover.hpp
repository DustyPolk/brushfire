// How much of each pixel of a tile a stroke covers, and what that does to the pixels.
#pragma once

#include <algorithm>
#include <cstdint>

#include "paint/sheet.hpp"

namespace paint {

// port: coverage
struct Patch {
    int x0, y0, x1, y1;
    bool operator==(const Patch&) const = default;
};
constexpr Patch NOTHING{256, 256, 0, 0}, ALL{0, 0, 256, 256};
inline Patch joined(Patch a, Patch b) {
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}
struct Spot { float x, y, radius, strength; };  // a place on a tile

// A line from p to q, round at both ends. The stronger of old and new stays. `grain` is null for smooth tools.
// Says whether it covers anything.
bool cover_line(float* amount, Patch on, Spot p, Spot q, float soft, const float* grain);
// One puff of the airbrush. Puffs add up.
bool cover_puff(float* amount, Patch on, Spot p);
// Paints a patch. `before` is empty if there was no tile. `paint` 0 rubs out. A locked layer `keeps` its alpha.
void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps);

}  // namespace paint

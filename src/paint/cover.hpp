// How much of each pixel of a tile a stroke covers, and what that does to the pixels.
#pragma once

#include <algorithm>
#include <cstdint>

#include "paint/sheet.hpp"
#include "paint/tip.hpp"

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

struct Dab {  // on a tile
    float x, y;
    Tip tip;
    float flow, opacity;
    int halvings = 0;  // it is a half, a quarter ... of a dab: two halves on one place come to the whole
};
struct Disc { float x = 0, y = 0, radius = 0; };  // a part of a tile that needs no more, none if the radius is 0

// Adds a dab: each pixel goes `tip * flow` of the way toward the opacity, and never beyond it. What is in `done` is
// covered that much already and is left alone. Says whether the dab is on this tile.
bool lay_dab(float* amount, Patch on, const Dab& dab, Disc done);

struct Paper {  // none if `grain` is null
    const float* grain = nullptr;
    float deep = 0;
};
struct Noise { uint32_t x, y, seed; };  // where the tile is on the canvas, and another seed for each stroke

// Paints a patch. `before` is empty if there was no tile. `paint` 0 rubs out. A locked layer `keeps` its alpha.
// With `noise`, a pixel between two levels goes to one or the other by a pattern, so that soft paint has no bands. The
// alpha of `beside` holds paint off, all of it at 255.
void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps,
           Paper paper = {}, const Noise* noise = nullptr, const uint32_t* beside = nullptr);

}  // namespace paint

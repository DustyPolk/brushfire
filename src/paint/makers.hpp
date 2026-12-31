// Who makes the pictures of sources.hpp.
#pragma once

#include <span>

#include "paint/field.hpp"
#include "paint/sources.hpp"

namespace paint::formulas {

struct Maker {
    Source source;
    Field (*make)();
    int side = WIDE;  // of what comes out of it
};
// Each file has a table of its own. Those for metal, stone and nature are light and shade on the paint.
std::span<const Maker> tip_makers();
std::span<const Maker> metal_tips();
std::span<const Maker> stone_tips();
std::span<const Maker> nature_tips();
std::span<const Maker> grain_makers();
std::span<const Maker> metal_grains();
std::span<const Maker> stone_grains();
std::span<const Maker> nature_grains();

}  // namespace paint::formulas

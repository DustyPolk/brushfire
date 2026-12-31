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
std::span<const Maker> tip_makers();
std::span<const Maker> grain_makers();

}  // namespace paint::formulas

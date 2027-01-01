// Tips and grains that come with the app. Formulas of our own make them, so they are nobody else's.
//
// A stroke goes to the right in the pictures of the tips. So flat ones stand upright, and a leaf points to the right.
#pragma once

#include <span>
#include <string_view>

#include "paint/gray.hpp"

namespace paint {

struct Source {
    const char* key;   // for the recipes of our brushes. It never changes
    const char* name;  // for people
};
std::span<const Source> tip_sources();
std::span<const Source> grain_sources();

// A picture by its key, always the same one. nullptr if there is no such one. Its pixels are not made before somebody looks
// at them, as that takes up to 0.2 s.
Picture source_of(std::string_view key);

}  // namespace paint

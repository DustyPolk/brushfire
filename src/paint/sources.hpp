// Tips and grains that come with the app. Formulas of our own make them, so they are nobody else's.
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

// A picture by its key. It is made when it is first asked for, and kept from then on. nullptr if there is no such one.
Picture source_of(std::string_view key);

}  // namespace paint

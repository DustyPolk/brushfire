// How the value of a setting is written for people, and how one that they type is understood.
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "paint/recipe.hpp"

namespace app {

std::string written(const paint::Setting& s, float value);  // "35%", "−10%", "90°", "30 px", "1.5×", or "3" for a count
std::string bare(const paint::Setting& s, float value);     // the same without its unit
// What somebody means who types that, with a unit or without one, with a point or a comma. What is beyond the limits of
// the setting goes to them. None if it is no number.
std::optional<float> understood(const paint::Setting& s, std::string_view text);

// The value that a slider stops at, and the one that is so many steps of the wheel away from another one.
float snapped(const paint::Setting& s, double value);
float moved(const paint::Setting& s, float value, int steps);

}  // namespace app

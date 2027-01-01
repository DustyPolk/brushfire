// Angles in whole turns, clockwise on the canvas: 0 is to the right, and a quarter is down. Sine and arc tangent are made
// of plain sums here, as those of the system differ in the last bit from one computer to the next.
#pragma once

#include <cmath>

#include "paint/point.hpp"

namespace paint {

// Which way that is: the cosine and the sine.
Point heading(double turns);
// The angle of a way, from -0.5 to 0.5. 0 for a way of no length.
double turns_of(Point way);
// From one angle to another by the shorter way round, `t` of it.
inline double turn_between(double a, double b, double t) { return a + (b - a - std::round(b - a)) * t; }

}  // namespace paint

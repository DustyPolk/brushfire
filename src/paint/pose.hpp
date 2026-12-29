// Where things in a box are, and how its handles move, stretch and turn it. Forms, reference images and pieces of a
// layer all are in one.
#pragma once

#include <array>
#include <vector>

#include "paint/point.hpp"
#include "paint/sheet.hpp"

namespace paint {

enum class GripKind { Node, Bend, Edge, Turn, Whole };
struct Grip {
    GripKind kind;
    int node = 0;
    double x = 0, y = 0;  // Edge: -1, 0 or 1
    bool operator==(const Grip&) const = default;
};
struct Handle {  // what something can be held by, and where on the canvas
    Grip grip;
    Point at;
};

enum class Sides { Pass, Stop };  // may a side be pulled past the other one?

struct Pose {  // a box; w and h go from the middle to the sides
    Point mid;
    double w = 0, h = 0, turn = 0;
    bool operator==(const Pose&) const = default;

    // A place that the box sees at (x, y), from its middle and before it is turned.
    Point at(double x, double y) const { return plus(mid, rotate({x, y}, turn)); }
    Pose wider(double by) const { return {mid, w + by, h + by, turn}; }
    std::array<Point, 4> corners() const;  // clockwise from the top left
    Area bounds() const;                   // the smallest area that holds all four corners
    bool holds(Point q) const;
    // `unit` is how many places a unit of the screen covers, and `by` how far outside of the box the handles are.
    std::vector<Handle> grips(double unit, double by = 0) const;
    // What becomes of the box when it is held by a handle and pulled. `alter` is the Shift key.
    Pose pulled(Grip g, Point from, Point to, bool alter, Sides sides) const;
};

}  // namespace paint

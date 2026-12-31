// Shapes by their corners and their sizes, before they are pixels. So they can be pulled into another size and are as
// sharp as before.
#pragma once

#include <array>
#include <optional>
#include <variant>
#include <vector>

#include "paint/pose.hpp"

namespace paint {

constexpr double BESIDE = 10;  // units of the screen from a box to its handles

enum class Form { Rectangle, Ellipse, Triangle };

// Straight from each corner to the next one, and back to the first if it is closed. A line has two corners.
struct Straight {
    std::vector<Point> corners;
    bool closed = false;
    bool operator==(const Straight&) const = default;
};
// Smooth pieces: where the first one begins, then for each two places that pull it their way and one where it ends.
// A loop ends where it begins.
struct Curve {
    std::vector<Point> places;
    bool is_loop() const { return places.front() == places.back(); }
    bool operator==(const Curve&) const = default;
};
struct Formed {
    Form form;
    Pose pose;
    bool operator==(const Formed&) const = default;
};

struct Shape {
    std::variant<Straight, Curve, Formed> is;
    bool operator==(const Shape&) const = default;

    // `exact` and `even` are the Shift key: a line that goes in steps of 15 degrees, a form as wide as it is high.
    static Shape line(Point a, Point b, bool exact);
    static Shape formed(Form form, Point a, Point b, bool even);
    // Which shape a line that was drawn by hand is meant to be, or nothing if it is too short to tell. `pixel` is how
    // many places a pixel of the screen covers.
    static std::optional<Shape> meant(const std::vector<Point>& path, double pixel);

    template <class T> const T* as() const { return std::get_if<T>(&is); }

    bool is_closed() const;            // it goes round, so it has no ends
    Shape turned(double angle) const;  // after the whole canvas turned around its origin
    // Places so close together that the lines between them cannot be told from the shape.
    std::vector<Point> outline() const;
    // `unit` is how many places a unit of the screen covers, and `reach` how far the line goes to each side.
    std::vector<Handle> grips(double unit, double reach) const;
    std::optional<std::array<Point, 4>> frame(double unit, double reach) const;  // only forms have one
    // `alter` is the Shift key again.
    Shape pulled(Grip g, Point from, Point to, bool alter) const;
    // The most regular shape that is like this one: circles, squares, straight lines.
    Shape regular() const;
};

// The ellipse that is most like a closed line through these places.
Pose pose_around(const std::vector<Point>& ring);

}  // namespace paint

// A line that the user bends: what comes out for each number from 0 to 1.
#pragma once

#include <cstddef>
#include <vector>

namespace paint {

class Bend {
public:
    static constexpr size_t MOST = 8;  // knots
    struct Knot {
        float x = 0, y = 0;
        bool operator==(const Knot&) const = default;
    };

    Bend() = default;  // straight: what goes in comes out
    // In any order. What is outside of 0 to 1 goes to its edge, and knots that share their x with another one are left
    // out. With less than two of them the curve is straight.
    explicit Bend(std::vector<Knot> knots);

    const std::vector<Knot>& knots() const { return knots_; }
    bool is_straight() const { return straight_; }
    // Smooth, through all knots, and never beyond the two knots that it is between. Level before the first one and after
    // the last one.
    float at(float x) const;
    bool operator==(const Bend& o) const { return knots_ == o.knots_; }

private:
    std::vector<Knot> knots_{{0, 0}, {1, 1}};
    std::vector<float> slopes_{1, 1};
    bool straight_ = true;
};

}  // namespace paint

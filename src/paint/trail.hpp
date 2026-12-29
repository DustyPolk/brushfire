// The way of the hand: how the tip of a brush goes after it, and the curve through the places of the tip. It knows no
// pixels. It gets touches and gives the pieces of the way that are settled.
#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "paint/point.hpp"

namespace paint {

// port: stroke types
struct Touch {
    double x = 0, y = 0;            // place on the canvas
    std::optional<float> pressure;  // 0..1; none for a mouse
    float tilt = 0;                 // degrees from upright; 0 if unknown
    uint64_t at_ns = 0;
};
struct Link { double x, y; float pressure, tilt; };  // a place on the way, and how the tool was held there

constexpr uint64_t NEVER = std::numeric_limits<uint64_t>::max();

class Trail {
public:
    Trail(float smooth, const Touch& t);

    Link tip() const { return tip_; }    // where the smoothed tip is
    Link hand() const { return hand_; }  // and the hand

    // These add to `way` the places that come after the ones they have given before. A stretch of the curve is given
    // once the place after it is known, so the way ends a place behind the tip.
    void follow(const Touch& t, std::vector<Link>& way);
    uint64_t due() const;                  // when something happens though the hand reports nothing, NEVER if not
    void go_on(std::vector<Link>& way);    // what happens then: the tip catches up, or the way is drawn to it
    void lift(std::vector<Link>& way);     // the hand leaves: the way goes on to where it was

private:
    bool behind() const;
    void pull(double part);
    void add(Link to, std::vector<Link>& way);
    void finish(std::vector<Link>& way);
    Point arc(std::optional<Point> arrive, double after, std::vector<Link>& way);

    float smooth_;
    Link tip_, hand_;
    uint64_t at_ns_, moved_ns_;  // of the last report, and of the last one with a new place
    int steps_ = 0;              // of catching up since then
    // The curve is given up to `a`, and goes from there to `b` if something is pending.
    Link a_, b_;
    bool pending_ = false;
    std::optional<Point> heading_;  // of the curve at `a`, by the root of the distance
    double chord_ = 0;              // the length of the stretch that ends at `a`
};

}  // namespace paint

// The way of the hand: how the tip of a brush goes after it, and the curve through the places of the tip. It knows no
// pixels.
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
    std::optional<float> pressure;  // 0..1; none if it cannot be told, as by a mouse
    float tilt = 0;                 // degrees from upright; 0 if unknown
    uint64_t at_ns = 0;
    float toward = 0;               // which way its top leans on the canvas: 0 to the right, a quarter down, and so on
    float twist = 0;                // how far it is turned around itself, in whole turns as well
};
struct Link {  // a place on the way, and how the tool was held there
    double x, y;
    float pressure, tilt;
    float toward = 0, twist = 0;
    float speed = 0;  // of the hand, in places per millisecond
};

// How much the hand is steadied, each from 0 to 1. Section "Steadiness" of docs/brush-suite.md says what they do.
struct Steady {
    float smooth = 0;  // the slider of the brush
    float stabilization = 0, motion_filtering = 0, expression = 0, pressure_smoothing = 0;
    double zoom = 1;   // some of it goes by pixels of the screen
};

constexpr uint64_t NEVER = std::numeric_limits<uint64_t>::max();

class Trail {
public:
    Trail(const Steady& how, const Touch& t);

    Link tip() const { return tip_; }    // where the smoothed tip is
    Link hand() const { return hand_; }  // and the hand
    void grip();                         // the tip is held like the hand at once, though it may not be there yet
    // How much of the way from the tip to the hand is shown before the tip has gone it. With much smoothing that would be a
    // long straight line which swings about, so there the line trails the hand.
    double ahead() const;

    // These add to `way` the places that come after the ones they have given before. A stretch of the curve is given
    // once the place after it is known, so the way ends a place behind the tip.
    void follow(const Touch& t, std::vector<Link>& way);
    uint64_t due() const;                  // when something happens though the hand reports nothing, NEVER if not
    void go_on(std::vector<Link>& way);    // what happens then: the tip catches up, or the way is drawn to it
    void lift(std::vector<Link>& way) { run_ahead(1, way); }  // the hand leaves: the way goes on to where it was
    void run_ahead(double part, std::vector<Link>& way);      // the same, but only for a part of what is left

private:
    bool behind() const;
    void pull(double part);
    void add(Link to, std::vector<Link>& way);
    void finish(std::vector<Link>& way);
    std::optional<int> turn_at_a() const;
    void give(std::optional<Point> next, bool flips, std::vector<Link>& way);
    Point arc(std::optional<Point> arrive, double after, std::vector<Link>& way);

    float smooth_;
    Link tip_, hand_;
    uint64_t at_ns_, moved_ns_;  // of the last report, and of the last one with a new place
    int steps_ = 0;              // of catching up since then
    // The curve is given up to `a`, and goes from there to `b` if something is pending.
    Link a_, b_;
    bool pending_ = false;
    std::optional<Point> heading_;  // of the curve at `a`: how far it goes for each root of a place, as it is centripetal
    std::optional<Point> before_;   // the place before `a`, and which way it turned there
    std::optional<int> turned_;
};

}  // namespace paint

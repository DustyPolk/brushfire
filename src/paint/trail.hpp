// The way of the hand: how the tip of a brush goes after it, and the curve through the places of the tip. It knows no
// pixels.
#pragma once

#include <cstdint>
#include <deque>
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
    float toward = 0, twist = 0;  // they go on past a whole turn, so that between two links they go evenly, as all the rest
    float speed = 0;              // of the hand, in places per millisecond
};

// How much the hand is steadied, each from 0 to 1. Section "Steadiness" of docs/brush-suite.md says what they do. The
// tip goes after the mean of where the hand was, as the slider says.
struct Steady {
    float smooth = 0;  // the slider of the brush
    float stabilization = 0, motion_filtering = 0, expression = 0, pressure_smoothing = 0;
    double zoom = 1;   // some of it goes by pixels of the screen
};

constexpr uint64_t NEVER = std::numeric_limits<uint64_t>::max();

// One link after the other, each with when it was. From one to the next it went evenly, and before the first
// it was as it was there.
class Past {
public:
    struct Was {
        double at;
        Link link;
    };
    // Nobody looks further back than `far`, and about so many `pieces` of that are enough.
    Past(const Link& first, double far, int pieces) : far_(far), step_(far / pieces), all_{{0, first}} {}
    void add(double at, Link l);
    void grip(const Link& as);  // it was held like that all the time
    double now() const { return all_.back().at; }
    const Link& last() const { return all_.back().link; }
    Link ago(double much) const;   // as it was so much before the last one
    Link mean(double much) const;  // of all since then

private:
    double far_, step_;
    std::deque<Was> all_;
};

class Trail {
public:
    Trail(const Steady& how, const Touch& t);

    Link tip() const { return tip_; }    // where the smoothed tip is
    Link hand() const { return hand_; }  // and the hand
    void grip();                         // the tip is held like the hand at once, though it may not be there yet
    // How much of the way from the tip to the hand is shown before the tip has gone it. With much steadying that would be a
    // long straight line which swings about, so there the line trails the hand.
    double ahead() const;

    // These add to `way` the places that come after the ones they have given before. A stretch of the curve is given
    // once the place after it is known, so the way ends a place behind the tip. All of it depends on what the hand reports
    // and when, but not on when or how often the trail is asked to go on.
    void follow(const Touch& t, std::vector<Link>& way);
    uint64_t due() const;                  // when something happens though the hand reports nothing, NEVER if not
    void go_on(std::vector<Link>& way);    // what happens then: the tip catches up, or the way is drawn to it
    void lift(std::vector<Link>& way) { run_ahead(1, way); }  // the hand leaves: the way goes on to where it was
    void run_ahead(double part, std::vector<Link>& way);      // the same, but only for a part of what is left

private:
    uint64_t looks() const;
    uint64_t catches_up() const;
    Link steadied();
    Link averaged(const Link& l);
    void note(Past& past, const Link& l) const;
    void run_out(std::vector<Link>& way);
    void chase(const Link& goal, uint64_t at, std::vector<Link>& way);
    bool behind() const;
    void pull(double part);
    void add(Link to, std::vector<Link>& way);
    void finish(std::vector<Link>& way);
    std::optional<int> turn_at_a() const;
    void give(std::optional<Point> next, bool flips, std::vector<Link>& way);
    Point arc(std::optional<Point> arrive, double after, std::vector<Link>& way);

    Steady how_;
    bool pen_;
    Link hand_, goal_, tip_;            // the goal is where the steadied hand is, and the tip goes after that
    uint64_t down_ns_, at_ns_;          // of the first report and the last one
    uint64_t now_ns_, lasts_ns_;        // up to when all is worked out, and how long it goes on once the hand rests
    uint64_t moved_ns_;                 // when the goal was at a new place
    int steps_ = 0;                     // of catching up since then
    Past held_;                         // where the hand was
    std::optional<Past> drawn_;         // the same with its pressure smoothed, for the mean
    // The curve is given up to `a`, and goes from there to `b` if something is pending.
    Link a_, b_;
    bool pending_ = false;
    std::optional<Point> heading_;  // of the curve at `a`: how far it goes for each root of a place, as it is centripetal
    std::optional<Point> before_;   // the place before `a`, and which way it turned there
    std::optional<int> turned_;
};

}  // namespace paint

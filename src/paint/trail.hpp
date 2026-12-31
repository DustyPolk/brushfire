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
    float twist = 0;                // how far it is turned around itself, clockwise, in whole turns as well
};
struct Link {  // a place on the way, and how the tool was held there
    double x, y;
    float pressure, tilt;
    float toward = 0, twist = 0;  // they go on past a whole turn, so that between two links they go evenly, as all the rest
    float speed = 0;              // of the hand, in places per millisecond
};

// How much the hand is steadied, each from 0 to 1. Section "Steadiness" of docs/brush-suite.md says what they do. They work
// one after the other: the pressure is smoothed, then the hand pulls a rope, then comes the mean of where the end of that
// was, and the tip goes after this as the slider says.
struct Steady {
    float smooth = 0;  // the slider of the brush
    float stabilization = 0, motion_filtering = 0, expression = 0, pressure_smoothing = 0;
    double zoom = 1;   // some of it goes by pixels of the screen
    float mouse_pressure = 0;  // how far the speed stands in for the pressure of whoever tells none
};
constexpr double STAYS = 3;  // pixels of the screen that a hand may slip while it only makes a dot


constexpr uint64_t NEVER = std::numeric_limits<uint64_t>::max();

// One link after the other, each with when it was or how far along the way. From one to the next it went evenly, and
// before the first it was as it was there.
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
    const std::deque<Was>& all() const { return all_; }
    double now() const { return all_.back().at; }
    const Link& last() const { return all_.back().link; }
    Link ago(double much) const;   // as it was so much before the last one
    Link mean(double much) const;  // of all since then

private:
    double far_, step_;
    std::deque<Was> all_;
};

// The rope of motion filtering. When the hand has pulled it taut it draws its end along, straight toward the hand. With
// expression it lies where the hand laid it instead, and is only pulled straight as far as it strays no more than so many
// pixels from there: 2.5 with all the expression, and more and more up to its whole length with less. So a wobble goes,
// but where the hand turned sharply the end comes into the corner first, as if the rope were shorter there.
class Rope {
public:
    Rope(const Steady& how, const Link& at);
    Link follow(const Link& hand);  // the hand is there: where its end is then, held as the hand was when it came by
    std::vector<Link> pull_in();    // the hand lets go: how the end gets there
    void grip(const Link& as) { laid_.grip(as); }

private:
    Link end(double left) const;
    double bend(double left) const;
    void draw(double left, double went);

    double length_, strays_;
    Past laid_;          // the way of the hand
    Point end_, heads_;  // where the end is, and which way it went last
    double bent_ = 0;    // how far before the hand it bends: from the end to there it is straight
};

class Trail {
public:
    Trail(const Steady& how, const Touch& t);

    bool makes_up() const { return !pen_ && how_.mouse_pressure > 0; }  // the pressure, from the speed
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
    float made_up(const Link& was);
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
    Point down_;                        // where the hand was put down
    std::optional<double> firm_;        // how hard a mouse presses by its speed, once it has left that place
    uint64_t down_ns_, at_ns_;          // of the first report and the last one
    uint64_t now_ns_, lasts_ns_;        // up to when all is worked out, and how long it goes on once the hand rests
    uint64_t moved_ns_;                 // when the goal was at a new place
    int steps_ = 0;                     // of catching up since then
    Past held_;                         // where the hand was
    std::optional<Rope> rope_;
    std::optional<Past> drawn_;         // where the end of the rope was, or the hand if there is none
    // The curve is given up to `a`, and goes from there to `b` if something is pending.
    Link a_, b_;
    bool pending_ = false;
    std::optional<Point> heading_;  // of the curve at `a`: how far it goes for each root of a place, as it is centripetal
    std::optional<Point> before_;   // the place before `a`, and which way it turned there
    std::optional<int> turned_;
};

}  // namespace paint

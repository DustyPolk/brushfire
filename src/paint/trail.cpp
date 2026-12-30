#include "paint/trail.hpp"

#include <algorithm>
#include <cmath>

#include "paint/numbers.hpp"

namespace paint {

namespace {

constexpr uint64_t CATCH_UP_NS = 50'000'000;

// The part of its way that the tip goes with each place the hand reports, as measured in Photoshop.
double part_of(float smooth) {
    constexpr struct { double smooth, part; } TABLE[] = {
        {0.01, 0.47}, {0.03, 0.43}, {0.05, 0.40}, {0.10, 0.31}, {0.25, 0.158}, {0.50, 0.066}, {0.75, 0.05}, {1, 0.05}};
    const double s = clamp(double(smooth), 0.01, 1.0);
    size_t i = 1;
    while (i + 1 < std::size(TABLE) && TABLE[i].smooth < s) i++;
    const double t = (s - TABLE[i - 1].smooth) / (TABLE[i].smooth - TABLE[i - 1].smooth);
    return std::exp(lerp(std::log(TABLE[i - 1].part), std::log(TABLE[i].part), t));
}

Link mix(Link a, Link b, double t) {
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.pressure, b.pressure, float(t)), lerp(a.tilt, b.tilt, float(t))};
}
Point place(Link l) { return {l.x, l.y}; }
// Which way it turns at `b`: 1, -1, or 0 if it goes straight on.
int turn_of(Point a, Point b, Point c) {
    const Point u = minus(b, a), v = minus(c, b);
    const double x = cross(u, v);
    return std::abs(x) <= 1e-9 * length(u) * length(v) ? 0 : x > 0 ? 1 : -1;
}
bool opposite(std::optional<int> one, int other) { return one && *one * other < 0; }
Link held(const Touch& t) {  // what tells no pressure, as a mouse, presses fully
    return {t.x, t.y, t.pressure ? clamp(*t.pressure, 0.0f, 1.0f) : 1.0f, t.tilt};
}

}  // namespace

Trail::Trail(const Steady& how, const Touch& t)
    : smooth_(how.smooth), tip_(held(t)), hand_(tip_), at_ns_(t.at_ns), moved_ns_(t.at_ns), a_(tip_), b_(tip_) {}

bool Trail::behind() const {
    return tip_.x != hand_.x || tip_.y != hand_.y || tip_.pressure != hand_.pressure || tip_.tilt != hand_.tilt;
}

double Trail::ahead() const { return clamp((0.5 - double(smooth_)) / 0.25, 0.0, 1.0); }

void Trail::pull(double part) {
    tip_ = mix(tip_, hand_, part);
    // It would never quite get there.
    if (length(minus(place(hand_), place(tip_))) < 0.05 && std::abs(hand_.pressure - tip_.pressure) < 0.005f &&
        std::abs(hand_.tilt - tip_.tilt) < 0.5f)
        tip_ = hand_;
}

void Trail::grip() {
    tip_.pressure = b_.pressure = hand_.pressure;
    tip_.tilt = b_.tilt = hand_.tilt;
    if (!pending_) a_ = b_;
}

void Trail::follow(const Touch& t, std::vector<Link>& way) {
    const double ms = t.at_ns > at_ns_ ? double(t.at_ns - at_ns_) / 1e6 : 0;
    Link now = held(t);
    // Tablets are not so sure about the tilt, and it would show in the width.
    now.tilt = hand_.tilt + (t.tilt - hand_.tilt) * float(1 - std::exp(-ms / 40));
    at_ns_ = std::max(at_ns_, t.at_ns);
    if (now.x == hand_.x && now.y == hand_.y) {  // held differently, but no step
        const bool there = tip_.x == hand_.x && tip_.y == hand_.y;
        hand_ = now;
        if (there) add(tip_ = now, way);
        return;
    }
    if (smooth_ > 0) {
        // Toward the place reported before this one. Photoshop takes a step for each place: those of a pen are at least 8 ms
        // apart, those of a mouse 16. Faster ones count for less.
        const double since = t.at_ns > moved_ns_ ? double(t.at_ns - moved_ns_) / 1e6 : 0;
        const double share = std::min(since / (t.pressure ? 8 : 16), 1.0);
        pull(1 - std::pow(1 - part_of(smooth_), share));
        hand_ = now;
    } else tip_ = hand_ = now;
    moved_ns_ = at_ns_;
    steps_ = 0;
    add(tip_, way);
}

uint64_t Trail::due() const {
    if (!pending_ && !(smooth_ > 0 && behind())) return NEVER;
    return moved_ns_ + uint64_t(steps_ + 1) * CATCH_UP_NS;
}

void Trail::go_on(std::vector<Link>& way) {
    steps_++;
    if (smooth_ > 0 && behind()) {
        const Point was = place(tip_);
        pull(part_of(smooth_));
        add(tip_, way);
        if (place(tip_) != was) return;
    }
    finish(way);
}

void Trail::run_ahead(double part, std::vector<Link>& way) {
    tip_ = part >= 1 ? hand_ : mix(tip_, hand_, part);
    add(tip_, way);
    finish(way);
}

// The tip is at a new place. The stretch before it can be given now, as its end heads for this place.
void Trail::add(Link to, std::vector<Link>& way) {
    const Point next = place(to);
    if (length(minus(next, place(b_))) < 1e-6) {
        b_ = to;
        if (!pending_) a_ = to;
        return;
    }
    if (pending_) give(next, opposite(turn_at_a(), turn_of(place(a_), place(b_), next)), way);
    b_ = to;
    pending_ = true;
}

void Trail::finish(std::vector<Link>& way) {
    if (pending_) give({}, opposite(turned_, turn_at_a().value_or(0)), way);
    pending_ = false;
}

std::optional<int> Trail::turn_at_a() const {
    if (!before_) return {};
    return turn_of(*before_, place(a_), place(b_));
}

// Gives the stretch from `a` to `b`, with the place after it if that is known. A smoothed way is only round where it
// goes on turning one way, as in Photoshop: a stretch between two turns that go opposite ways is straight, and so is the
// first one.
void Trail::give(std::optional<Point> next, bool flips, std::vector<Link>& way) {
    const Point a = place(a_), b = place(b_), chord = minus(b, a);
    const double h0 = std::sqrt(length(chord));
    if (smooth_ > 0 && (flips || !before_)) {
        way.push_back(b_);
        heading_ = times(chord, 1 / h0);
    } else if (next) {
        const double after = length(minus(*next, b)), h1 = std::sqrt(after);
        heading_ = arc(plus(minus(times(chord, 1 / h0), times(minus(*next, a), 1 / (h0 + h1))), times(minus(*next, b), 1 / h1)), after, way);
    } else heading_ = arc({}, 0, way);
    turned_ = turn_at_a();
    before_ = a;
    a_ = b_;
}

// The stretch of a centripetal Catmull-Rom curve from `a` to `b`, in straight pieces. It arrives heading `arrive`, with
// a stretch of length `after` coming; without that it runs out straight. Gives the heading that it arrives with.
Point Trail::arc(std::optional<Point> arrive, double after, std::vector<Link>& way) {
    const Point a = place(a_), b = place(b_), chord = minus(b, a);
    const double len = length(chord), h = std::sqrt(len);
    // A third of the heading over this stretch, but at most half of the shorter stretch at its place, or the curve could
    // loop or swing far out.
    auto handle = [&](Point heading, double other) {
        const Point v = times(heading, h / 3);
        const double m = length(v), most = (other > 0 ? std::min(len, other) : len) * 0.5;
        return m > most ? times(v, most / m) : v;
    };
    // An end without a heading does not bend there.
    auto loose = [&](Point other) { return times(minus(chord, other), 0.5); };
    Point out = times(chord, 1.0 / 3), in = out;
    if (heading_) out = handle(*heading_, before_ ? length(minus(a, *before_)) : 0);
    if (arrive) in = handle(*arrive, after);
    if (heading_ && !arrive) in = loose(out);
    if (arrive && !heading_) out = loose(in);
    const Point c1 = plus(a, out), c2 = minus(b, in);
    // Straight pieces of some 2 places, and only one where it hardly bends.
    const double bend = std::max(std::abs(cross(minus(c1, a), chord)), std::abs(cross(minus(c2, a), chord))) / len;
    const double reach = length(out) + length(minus(c2, c1)) + length(in);
    const int n = bend <= 0.05 ? 1 : int(clamp(std::ceil(reach / 2), 1.0, 256.0));
    for (int i = 1; i < n; i++) {
        const double f = double(i) / n, g = 1 - f;
        const double w0 = g * g * g, w1 = 3 * g * g * f, w2 = 3 * g * f * f, w3 = f * f * f;
        Link l = mix(a_, b_, f);
        l.x = w0 * a.x + w1 * c1.x + w2 * c2.x + w3 * b.x;
        l.y = w0 * a.y + w1 * c1.y + w2 * c2.y + w3 * b.y;
        way.push_back(l);
    }
    way.push_back(b_);
    return times(in, 3 / h);
}

}  // namespace paint

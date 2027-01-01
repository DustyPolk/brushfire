#include "paint/trail.hpp"

#include <algorithm>
#include <cmath>

#include "paint/numbers.hpp"
#include "paint/turns.hpp"

namespace paint {

namespace {

constexpr uint64_t CATCH_UP_NS = 50'000'000;
// A hand that moves reports more often than this. After that it rests, and is looked at again and again.
constexpr uint64_t RESTS_NS = 20'000'000, LOOK_NS = 10'000'000;
// The speed is the mean of a while, so it is half of that old. In less the steps of a mouse from pixel to pixel would show,
// and the tremble of a hand, which goes to and fro some 10 times a second.
constexpr double SPEED_MS = 80;
constexpr int STRETCHES = 4;               // of that are measured straight: with one, a small loop would seem slow
constexpr int LOOKS = 100;                 // of a while are enough, however often a mouse reports
constexpr double ROPE = 60, STRAYS = 2.5;  // pixels of the screen
// A mouse sets off with half of its pressure. At so many pixels of the screen per millisecond it has that as well, and it
// takes so many of them to get used to another speed, or its strokes would end in a blot when the hand slows down.
constexpr double SETS_OFF = 0.5, HALF = 2.5, STRETCH = 80;
constexpr int PIECES = 16;                 // of the rope are told apart

double ms(uint64_t ns) { return double(ns) / 1e6; }
// How long the whiles are that these take the mean of. The pressure is half of that late.
double pressure_ms(const Steady& how) { return 800 * double(how.pressure_smoothing); }
double mean_ms(const Steady& how) { return 600 * double(how.stabilization); }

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

Link mix(const Link& a, const Link& b, double t) {
    auto between = [&](float Link::*what) { return lerp(a.*what, b.*what, float(t)); };
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), between(&Link::pressure), between(&Link::tilt),
            between(&Link::toward), between(&Link::twist), between(&Link::speed)};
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
    return {t.x, t.y, t.pressure ? clamp(*t.pressure, 0.0f, 1.0f) : 1.0f, t.tilt, t.toward, t.twist};
}
Link gripped(const Link& at, const Link& as) { return {at.x, at.y, as.pressure, as.tilt, as.toward, as.twist, at.speed}; }
Link put(Link l, Point to) {
    l.x = to.x, l.y = to.y;
    return l;
}
double speed_of(const Past& hand) {
    double far = 0;
    for (int i = 0; i < STRETCHES; i++)
        far += length(minus(place(hand.ago(SPEED_MS * i / STRETCHES)), place(hand.ago(SPEED_MS * (i + 1) / STRETCHES))));
    return far / SPEED_MS;
}
// How far a place is from the straight way between two others.
double off(Point p, Point from, Point to) {
    const Point way = minus(to, from), there = minus(p, from);
    const double all = dot(way, way);
    return length(minus(there, times(way, all > 0 ? clamp(dot(there, way) / all, 0.0, 1.0) : 0)));
}
// A place on the curve from `a` to `b` that leaves `a` for `c1` and gets to `b` from `c2`.
Point curve(Point a, Point c1, Point c2, Point b, double f) {
    const double g = 1 - f;
    const double w0 = g * g * g, w1 = 3 * g * g * f, w2 = 3 * g * f * f, w3 = f * f * f;
    return {w0 * a.x + w1 * c1.x + w2 * c2.x + w3 * b.x, w0 * a.y + w1 * c1.y + w2 * c2.y + w3 * b.y};
}

}  // namespace

void Past::add(double at, Link l) {
    if (at <= now() || (all_.size() > 1 && at - all_[all_.size() - 2].at < step_)) all_.pop_back();
    all_.push_back({at, l});
    while (all_.size() > 2 && at - all_[1].at >= far_) all_.pop_front();
}

void Past::grip(const Link& as) {
    for (Was& was : all_) was.link = gripped(was.link, as);
}

Link Past::ago(double much) const {
    const double at = now() - much;
    size_t i = all_.size() - 1;
    while (i > 0 && all_[i - 1].at >= at) i--;
    if (i == 0) return all_[0].link;
    const Was &a = all_[i - 1], &b = all_[i];
    return mix(a.link, b.link, (at - a.at) / (b.at - a.at));
}

Link Past::mean(double much) const {
    Link all = last();
    double done = 0;
    for (size_t i = all_.size() - 1; i > 0 && done < much; i--) {
        const double whole = all_[i].at - all_[i - 1].at, some = std::min(whole, much - done);
        done += some;
        all = mix(all, mix(all_[i].link, all_[i - 1].link, some / whole / 2), some / done);
    }
    return done < much ? mix(all, all_[0].link, (much - done) / much) : all;
}

Rope::Rope(const Steady& how, const Link& at)
    : length_(ROPE * double(how.motion_filtering) / how.zoom), laid_(at, length_, PIECES), end_(place(at)) {
    // Squared, so that a corner is cut off less and less in even steps as the expression grows.
    const double loose = 1 - double(how.expression);
    strays_ = lerp(length_, std::min(STRAYS / how.zoom, length_), 1 - loose * loose);
}

Link Rope::end(double left) const { return put(laid_.ago(left), end_); }

Link Rope::follow(const Link& hand) {
    const Link from = laid_.last();
    const double far = length(minus(place(hand), place(from)));
    const int n = int(clamp(std::ceil(far * PIECES / length_), 1.0, 64.0));
    for (int i = 1; i <= n; i++) {
        laid_.add(laid_.now() + far / n, mix(from, hand, double(i) / n));
        draw(length_, far / n);
    }
    return end(length_);
}

// How far before the hand the rope has to bend, with so much of it left. 0 if it may lie straight.
double Rope::bend(double left) const {
    if (strays_ >= length_) return 0;
    const auto& laid = laid_.all();
    size_t first = laid.size() - 1;
    while (first > 0 && laid_.now() - laid[first - 1].at <= left) first--;
    for (size_t i = laid.size() - 1; i > first; i--) {
        bool fits = true;
        for (size_t j = first; j < i && fits; j++) fits = off(place(laid[j].link), end_, place(laid[i].link)) <= strays_;
        if (fits) return laid_.now() - laid[i].at;
    }
    return laid_.now() - laid[first].at;
}

// Draws the end along if the rope is taut, with so much of it left. `went` is how far the hand went, or pulled in.
void Rope::draw(double left, double went) {
    // The bend runs ahead at most half as fast again as the hand. If it could leap, a circle would get corners.
    bent_ = clamp(bent_ - went / 2, bend(left), left);
    const Point way = minus(place(laid_.ago(bent_)), end_);
    const double far = length(way), over = far - (left - bent_);
    if (over <= 0) return;
    heads_ = way;
    end_ = plus(end_, times(way, over / far));
}

// Along the rope as long as it has to bend, and then in a curve that leaves as the end went and arrives as the hand did.
// Going straight there would look like a hook.
std::vector<Link> Rope::pull_in() {
    std::vector<Link> way;
    double left = length_;
    for (int i = PIECES - 1; i >= 0 && bend(left) > 0; i--) {
        left = length_ * i / PIECES;
        draw(left, length_ / PIECES);
        way.push_back(end(left));
    }
    const Point from = end_, to = place(laid_.last()), chord = minus(to, from);
    const double far = length(chord);
    auto third = [&](Point heading) {
        if (dot(heading, chord) <= 0) return times(chord, 1.0 / 3);
        const Point v = times(heading, far / 3 / length(heading));
        const double beside = std::abs(cross(v, chord)) / far;  // it strays no further than the rope may
        return beside > strays_ ? times(v, strays_ / beside) : v;
    };
    const Point c1 = plus(from, third(heads_)), c2 = minus(to, third(minus(to, place(laid_.ago(far / 2)))));
    const int n = int(std::ceil(far * PIECES / length_));
    for (int i = 1; i <= n; i++) {
        end_ = curve(from, c1, c2, to, double(i) / n);
        way.push_back(end(left * (n - i) / n));
    }
    return way;
}

Trail::Trail(const Steady& how, const Touch& t)
    : how_(how), pen_(t.pressure.has_value()), hand_(held(t)), goal_(hand_), tip_(hand_), down_(place(hand_)), down_ns_(t.at_ns), at_ns_(t.at_ns),
      now_ns_(t.at_ns),
      lasts_ns_(uint64_t((std::max(SPEED_MS, pressure_ms(how)) + mean_ms(how)) * 1e6) + LOOK_NS), moved_ns_(t.at_ns),
      held_(hand_, std::max(SPEED_MS, pressure_ms(how)), LOOKS), a_(tip_), b_(tip_) {
    if (how.motion_filtering > 0) rope_.emplace(how, hand_);
    if (how.stabilization > 0) drawn_.emplace(hand_, mean_ms(how), LOOKS);
}

bool Trail::behind() const {
    return tip_.x != goal_.x || tip_.y != goal_.y || tip_.pressure != goal_.pressure || tip_.tilt != goal_.tilt;
}

double Trail::ahead() const {
    return clamp((0.5 - double(how_.smooth) - double(how_.stabilization) - double(how_.motion_filtering)) / 0.25, 0.0, 1.0);
}

void Trail::pull(double part) {
    tip_ = mix(tip_, goal_, part);
    // It would never quite get there.
    if (length(minus(place(goal_), place(tip_))) < 0.05 && std::abs(goal_.pressure - tip_.pressure) < 0.005f &&
        std::abs(goal_.tilt - tip_.tilt) < 0.5f)
        tip_ = goal_;
}

void Trail::grip() {
    for (Link* l : {&goal_, &tip_, &b_}) *l = gripped(*l, hand_);
    if (!pending_) a_ = b_;
    held_.grip(hand_);
    if (rope_) rope_->grip(hand_);
    if (drawn_) drawn_->grip(hand_);
}

void Trail::follow(const Touch& t, std::vector<Link>& way) {
    while (due() <= t.at_ns) go_on(way);
    const Link was = hand_;
    hand_ = held(t);
    // Tablets are not so sure about how a pen leans, and it would show in the width.
    const float part = float(1 - std::exp(-(t.at_ns > at_ns_ ? ms(t.at_ns - at_ns_) : 0) / 40));
    hand_.tilt = was.tilt + (t.tilt - was.tilt) * part;
    hand_.toward = float(turn_between(was.toward, t.toward, part));
    hand_.twist = float(turn_between(was.twist, t.twist, part));
    pen_ = t.pressure.has_value();
    if (makes_up()) hand_.pressure = made_up(was);
    at_ns_ = std::max(at_ns_, t.at_ns);
    now_ns_ = std::max(now_ns_, at_ns_);
    chase(steadied(), at_ns_, way);
}

// How hard a mouse presses: fully as long as it only makes a dot, and then the harder the slower it goes.
float Trail::made_up(const Link& was) {
    if (!firm_ && length(minus(place(hand_), down_)) * how_.zoom <= STAYS) return 1;
    const double far = length(minus(place(hand_), place(was))) * how_.zoom, speed = double(was.speed) * how_.zoom;
    const double now = firm_.value_or(SETS_OFF);
    firm_ = now + (HALF / (HALF + speed) - now) * (1 - std::exp(-far / STRETCH));
    return 1 - how_.mouse_pressure * (1 - float(*firm_));
}

// Where the hand is by now, steadied by all but the slider.
Link Trail::steadied() {
    note(held_, hand_);
    hand_.speed = float(speed_of(held_));
    Link l = hand_;
    if (how_.pressure_smoothing > 0) l.pressure = held_.mean(pressure_ms(how_)).pressure;
    return averaged(rope_ ? rope_->follow(l) : l);
}

Link Trail::averaged(const Link& l) {
    if (!drawn_) return l;
    note(*drawn_, l);
    return drawn_->mean(mean_ms(how_));
}

// This is so now. If nothing was said for a while, all was still as before until a moment ago.
void Trail::note(Past& past, const Link& l) const {
    const double now = ms(now_ns_ - down_ns_), still = now - ms(RESTS_NS);
    if (still > past.now()) past.add(still, past.last());
    past.add(now, l);
}

void Trail::chase(const Link& goal, uint64_t at, std::vector<Link>& way) {
    if (place(goal) == place(goal_)) {  // held differently, but no step
        const bool there = place(tip_) == place(goal_);
        goal_ = goal;
        if (there) add(tip_ = goal, way);
        return;
    }
    if (how_.smooth > 0) {
        // Toward the place before this one. Photoshop takes a step for each place that is reported: those of a pen are at
        // least 8 ms apart, those of a mouse 16. Faster ones count for less.
        const double since = at > moved_ns_ ? ms(at - moved_ns_) : 0;
        const double share = std::min(since / (pen_ ? 8 : 16), 1.0);
        pull(1 - std::pow(1 - part_of(how_.smooth), share));
        goal_ = goal;
    } else tip_ = goal_ = goal;
    moved_ns_ = at;
    steps_ = 0;
    add(tip_, way);
}

// While the hand rests, what it did before still runs out.
uint64_t Trail::looks() const {
    if (now_ns_ >= at_ns_ + lasts_ns_) return NEVER;
    return std::max(now_ns_ + LOOK_NS, at_ns_ + RESTS_NS);
}

uint64_t Trail::catches_up() const {
    if (!pending_ && !(how_.smooth > 0 && behind())) return NEVER;
    return moved_ns_ + uint64_t(steps_ + 1) * CATCH_UP_NS;
}

uint64_t Trail::due() const { return std::min(looks(), catches_up()); }

void Trail::go_on(std::vector<Link>& way) {
    if (const uint64_t at = looks(); at != NEVER && at <= catches_up()) {
        now_ns_ = at;
        return chase(steadied(), now_ns_, way);
    }
    steps_++;
    if (how_.smooth > 0 && behind()) {
        const Point was = place(tip_);
        pull(part_of(how_.smooth));
        add(tip_, way);
        if (place(tip_) != was) return;
    }
    finish(way);
}

void Trail::run_ahead(double part, std::vector<Link>& way) {
    if (part >= 1) run_out(way);
    const Link there = put(goal_, place(hand_));
    tip_ = part >= 1 ? there : mix(tip_, there, part);
    add(tip_, way);
    finish(way);
}

// As if the hand pulled in the rope, and then rested until the mean is there too.
void Trail::run_out(std::vector<Link>& way) {
    auto look = [&](const Link& l) {
        now_ns_ += LOOK_NS;
        chase(averaged(l), now_ns_, way);
    };
    if (rope_) for (const Link& l : rope_->pull_in()) look(l);
    if (!drawn_) return;
    const Link last = drawn_->last();
    for (const uint64_t end = now_ns_ + uint64_t(mean_ms(how_) * 1e6); now_ns_ <= end;) look(last);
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
    if (how_.smooth > 0 && (flips || !before_)) {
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
        const double f = double(i) / n;
        way.push_back(put(mix(a_, b_, f), curve(a, c1, c2, b, f)));
    }
    way.push_back(b_);
    return times(in, 3 / h);
}

}  // namespace paint

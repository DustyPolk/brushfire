// Where the stamps of a stroke lie, and what each of them is like: docs/brush-suite.md, "What the settings do".
#include <doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <random>
#include <set>

#include "paint/brush.hpp"
#include "paint/camera.hpp"
#include "paint/numbers.hpp"
#include "paint/turns.hpp"
#include "paint/walker.hpp"
#include "recipes.hpp"

using namespace paint;
using namespace recipes;

namespace {

constexpr Link PRESSED{0, 0, 1, 0};

// A stroke along a way that `f` gives for 0 to 1, in so many straight pieces.
std::vector<Move> way(int pieces, const std::function<Point(double)>& f, Link how = PRESSED) {
    std::vector<Move> out;
    for (int i = 0; i <= pieces; i++) {
        const Point p = f(double(i) / std::max(pieces, 1));
        how.x = p.x, how.y = p.y;
        out.push_back({i == 0 ? Move::Down : Move::Along, how});
    }
    return out;
}
std::vector<Move> level(double length, Link how = PRESSED) {
    return way(int(length / 3) + 1, [&](double t) { return Point{t * length, 0}; }, how);
}
std::vector<Move> circle(double radius, int pieces, double rounds = 1) {
    return way(pieces, [&](double t) { return times(heading(t * rounds), radius); });
}

std::vector<Stamp> stamps_of(const Brush& b, const std::vector<Move>& moves, uint32_t seed = 7, Seen seen = 1, Colors colors = 0) {
    std::vector<Stamp> out;
    Walker(b, colors, seen, seed).end(moves, out);
    return out;
}
std::vector<Stamp> stamps_of(const Recipe& r, float size, const std::vector<Move>& moves, uint32_t seed = 7) {
    return stamps_of(held(r, size), moves, seed);
}

// How wide and high a stamp is: of a round one as hard as can be, or of a picture.
double wide(const Stamp& s) {
    return s.round.extent > 0 ? 2 * double(s.round.core + s.round.shoulder) : 2 / std::hypot(double(s.tip.xx), double(s.tip.xy));
}
double high(const Stamp& s) { return 2 / std::hypot(double(s.tip.yx), double(s.tip.yy)); }
// How far a tip is turned, in turns.
double turn_of(const Stamp& s) { return turns_of({double(s.tip.xx), double(s.tip.xy)}); }
double apart(double a, double b) { return std::abs(std::remainder(a - b, 1.0)); }
// Where a place that is so far from the middle of a stamp is in its picture.
Point under(const Turned& to, Point p) { return {double(to.xx) * p.x + double(to.xy) * p.y, double(to.yx) * p.x + double(to.yy) * p.y}; }

// For the exact numbers.
// With a `step` above 0 it only tells numbers apart that are farther from each other than that.
uint64_t print_of(const std::vector<Stamp>& stamps, double step = 0) {
    uint64_t h = 0xcbf29ce484222325u;
    auto seen = [&](double v) { return step > 0 ? std::round(v / step) + 0.0 : v; };
    auto add = [&](auto... values) { ((h = (h ^ std::bit_cast<uint64_t>(seen(double(values)))) * 0x100000001b3u), ...); };
    for (const Stamp& s : stamps) {
        add(s.x, s.y, s.extent, s.round.core, s.round.shoulder, s.round.extent, s.tip.xx, s.tip.xy, s.tip.yx, s.tip.yy);
        add(s.flow, s.opacity, s.halvings, s.gain, s.ink[0], s.ink[1], s.ink[2]);
        add(s.grain.xx, s.grain.xy, s.grain.yx, s.grain.yy, s.grain_x, s.grain_y, s.depth, s.done.x, s.done.y, s.done.radius);
    }
    return h;
}

// Some way of a hand that is not quite sure of itself, with all that a pen can tell.
std::vector<Move> scribble(uint32_t seed, int links) {
    std::mt19937 bits(seed);
    auto any = [&](double lo, double hi) { return lo + (hi - lo) * double(bits()) / 4294967296.0; };
    Link at{any(-50, 50), any(-50, 50), float(any(0, 1)), float(any(0, 60)), float(any(-0.5, 0.5)), 0, 0};
    std::vector<Move> out{{Move::Down, at}};
    double dir = any(0, 6), pace = any(0.3, 6);
    for (int i = 0; i < links; i++) {
        dir += any(-0.4, 0.4);
        at.x += std::cos(dir) * pace, at.y += std::sin(dir) * pace;
        at.pressure = clamp(at.pressure + float(any(-0.1, 0.1)), 0.0f, 1.0f), at.tilt = clamp(at.tilt + float(any(-3, 3)), 0.0f, 80.0f);
        at.toward += float(any(-0.02, 0.02)), at.twist += float(any(-0.02, 0.02)), at.speed = float(any(0, 3));
        out.push_back({Move::Along, at});
        if (bits() % 9 == 0) at.pressure = float(any(0, 1)), out.push_back({Move::Held, at});
    }
    return out;
}

}  // namespace

// Gaps

TEST_CASE("stamps are as far apart as the spacing says, in widths of the brush") {
    for (float size : {6.0f, 40.0f, 300.0f}) for (float spacing : {0.3f, 1.0f, 2.5f}) {
        CAPTURE(size);
        CAPTURE(spacing);
        Recipe r;
        r.spacing = spacing;
        const std::vector<Stamp> s = stamps_of(r, size, level(4000));
        REQUIRE(s.size() == size_t(4000 / double(spacing * size)) + 1);
        CHECK(s[0].x == 0);
        for (size_t i = 1; i < s.size(); i++) CHECK(s[i].x - s[i - 1].x == doctest::Approx(double(spacing * size)));
    }
}

TEST_CASE("spacing jitter makes gaps longer, by its amount on the mean and twice that at most") {
    Recipe r;
    r.spacing = 0.5f, r.spacing_jitter = 0.6f;
    const std::vector<Stamp> s = stamps_of(r, 20, level(40000));
    double least = 1e9, most = 0;
    for (size_t i = 1; i < s.size(); i++) least = std::min(least, s[i].x - s[i - 1].x), most = std::max(most, s[i].x - s[i - 1].x);
    CHECK((s.back().x - s[0].x) / double(s.size() - 1) == doctest::Approx(10 * 1.6).epsilon(0.02));
    CHECK(least >= 10);
    CHECK(least < 10.2);
    CHECK(most <= 22);
    CHECK(most > 21.8);
}

TEST_CASE("gaps go by the brush, not by what chance makes of a single stamp") {
    Recipe r;
    r.spacing = 1, r.size_jitter = 1;
    const std::vector<Stamp> s = stamps_of(r, 20, level(2000));
    REQUIRE(s.size() > 90);
    for (const Stamp& one : s) CHECK(std::abs(std::remainder(one.x, 20)) < 1e-6);
    r = {};
    r.tip = SQUARE, r.spacing = 1, r.roundness_jitter = r.width_jitter = 1;
    for (const Stamp& one : stamps_of(r, 20, level(2000))) CHECK(std::abs(std::remainder(one.x, 20)) < 1e-6);
}

TEST_CASE("a flat tip leaves gaps by how wide it is along the way") {
    Recipe r;
    r.tip = SQUARE, r.roundness = 0.25f, r.spacing = 0.5f;
    CHECK(stamps_of(r, 40, level(400))[1].x == doctest::Approx(20));
    CHECK(stamps_of(r, 40, way(100, [](double t) { return Point{0, t * 400}; }))[1].y == doctest::Approx(5));
    r.angle = 90;
    CHECK(stamps_of(r, 40, level(400))[1].x == doctest::Approx(5));
}

TEST_CASE("stamps that are too close are left out, and the others count for them") {
    for (float size : {2.0f, 3.0f, 8.0f, 30.0f}) {
        CAPTURE(size);
        Recipe r;
        r.spacing = 0.02f, r.hard = 0;
        const std::vector<Stamp> s = stamps_of(r, size, level(300));
        double sum = 0;
        for (size_t i = 1; i < s.size(); i++) {
            if (i + 1 < s.size()) CHECK(s[i].x - s[i - 1].x >= 0.5 - 1e-9);
            sum += std::pow(2.0, -s[i].halvings);
        }
        CHECK(sum == doctest::Approx(300 / double(size) / 0.02).epsilon(0.02));
    }
    // A solid tip covers all that it can with one, and light glaze only takes the strongest.
    Recipe r;
    r.spacing = 0.02f;
    for (const Stamp& s : stamps_of(r, 8, level(100))) CHECK(s.halvings >= 0);
    r.hard = 0, r.glaze = Glaze::Light;
    for (const Stamp& s : stamps_of(r, 8, level(100))) {
        CHECK(s.halvings == 0);
        CHECK(std::abs(std::remainder(s.x, 0.5)) < 1e-6);
    }
    r.spacing = 0.25f, r.hard = 0.9f;
    CHECK(stamps_of(r, 400, level(1000))[1].halvings == 0);
    // The six first brushes were made with half a pixel at least, and stay as they are.
    r = {}, r.hard = 0, r.spacing = 0.1f;
    CHECK(stamps_of(r, 3, level(100))[1].x == doctest::Approx(0.5));
    CHECK(stamps_of(r, 3, level(100))[1].halvings == 0);
}

TEST_CASE("only a dense round brush whose stamps are all alike gets more of them than asked for") {
    Recipe r;
    r.spacing = 0.25f, r.hard = 0.9f;
    CHECK(stamps_of(r, 400, level(1000))[1].x == doctest::Approx(50));
    CHECK(stamps_of(r, 400, level(1000))[1].halvings == 1);
    auto first_gap = [&](auto change) {
        Recipe other = r;
        change(other);
        const Stamp next = stamps_of(other, 400, level(1000))[size_t(other.count)];
        CHECK(next.halvings == 0);
        return next.x / 400;
    };
    CHECK(first_gap([](Recipe& o) { o.spacing = 0.26f; }) == doctest::Approx(0.26));
    CHECK(first_gap([](Recipe& o) { o.lateral_jitter = 0.1f; }) == doctest::Approx(0.25));
    CHECK(first_gap([](Recipe& o) { o.count = 2; }) == doctest::Approx(0.25));
    CHECK(first_gap([](Recipe& o) { o.speed_spacing = 0.1f; }) == doctest::Approx(0.25));
    CHECK(first_gap([](Recipe& o) { o.stamp_hue = 0.1f; }) == doctest::Approx(0.25));
    CHECK(first_gap([](Recipe& o) { o.grain = GRAIN, o.grain_moves = true; }) == doctest::Approx(0.25));
    CHECK(first_gap([](Recipe& o) { o.tip = SQUARE; }) == doctest::Approx(0.25));
}

TEST_CASE("where a stroke with a hard edge fades, its stamps are close enough to leave no rings") {
    for (float start : {0.0f, 4.0f}) for (float end : {0.0f, 4.0f}) {
        CAPTURE(start);
        CAPTURE(end);
        Recipe r;
        r.taper_start = start, r.taper_end = end, r.taper_opacity = 1;
        const std::vector<Stamp> s = stamps_of(r, 40, level(600));
        for (size_t i = 1; i + 1 < s.size(); i++) {
            const double was = s[i - 1].x, gap = s[i].x - was;
            CAPTURE(was);
            if (was < 40 * double(start) || was > 600 - 40 * double(end)) CHECK(gap <= 1.6);
            else CHECK(gap == doctest::Approx(4));
            CHECK(gap * std::pow(2.0, s[i].halvings) == doctest::Approx(std::max(0.1 * wide(s[i - 1]), 0.5)));
        }
    }
    Recipe r;
    r.fall_off = 0.8f;
    const double length = 40 * (0.5 + 60 * 0.04);
    const std::vector<Stamp> hard = stamps_of(r, 40, level(600));
    CHECK(hard.back().x < length);
    for (size_t i = 1; i < hard.size(); i++) CHECK(hard[i].x - hard[i - 1].x <= length / 100);
    r.hard = 0;  // the edge of a soft one shows no rings
    const std::vector<Stamp> soft = stamps_of(r, 40, level(600));
    for (size_t i = 1; i < soft.size(); i++) CHECK(soft[i].x - soft[i - 1].x == doctest::Approx(4));
}

TEST_CASE("a dense stroke has a stamp at its very end, and one whose stamps are apart does not") {
    Recipe r;
    r.spacing = 0.2f;
    CHECK(stamps_of(r, 10, level(101)).back().x == 101);
    CHECK(stamps_of(r, 10, level(101)).back().halvings == 1);  // half a gap after the one before
    r.spacing = 0.5f;
    CHECK(stamps_of(r, 10, level(101)).back().x == doctest::Approx(100));
}

TEST_CASE("things with light and shade get no weaker stamp at the end, as they are solid") {
    Recipe r;
    r.spacing = 0.2f, r.tip = BLOT;
    CHECK(stamps_of(r, 10, level(101)).back().halvings == 1);
    r.tip_light = 0.5f;
    const std::vector<Stamp> all = stamps_of(r, 10, level(101));
    CHECK(all.back().x == doctest::Approx(100));
    for (const Stamp& s : all) CHECK(s.halvings == all[0].halvings);
}

// Size and opacity

TEST_CASE("a tapered stroke is thin at both ends and whole in between") {
    Recipe r;
    r.taper_start = 2, r.taper_end = 3, r.taper_size = 0.8f, r.taper_opacity = 0.5f, r.taper_tip = 0.3f;
    const std::vector<Stamp> s = stamps_of(r, 40, level(600));
    auto rise = [](double x) { return x >= 1 ? 1 : 0.7 * x * (2 - x) + 0.3 * std::sqrt(x * (2 - x)); };
    for (const Stamp& one : s) {
        CAPTURE(one.x);
        const double e = rise(one.x / 80) * rise((600 - one.x) / 120);
        CHECK(wide(one) == doctest::Approx(40 * (1 - 0.8 * (1 - e))).epsilon(0.001));
        CHECK(double(one.opacity) == doctest::Approx(1 - 0.5 * (1 - e)).epsilon(0.001));
    }
    CHECK(wide(s[0]) == doctest::Approx(8));
    CHECK(wide(s.back()) == doctest::Approx(8));
    r.taper_start = 0;
    CHECK(wide(stamps_of(r, 40, level(600))[0]) == doctest::Approx(40));
    // However wide the brush is, the ends are at most 1500 places long.
    r.taper_end = 30;
    for (const Stamp& one : stamps_of(r, 400, level(4000))) if (one.x <= 2500) CHECK(wide(one) == doctest::Approx(400));
}

TEST_CASE("a stroke that is shorter than its tapers is a leaf") {
    Recipe r;
    r.taper_start = 2, r.taper_end = 6;
    const std::vector<Stamp> s = stamps_of(r, 40, level(100));
    const auto widest = std::max_element(s.begin(), s.end(), [](const Stamp& a, const Stamp& b) { return wide(a) < wide(b); });
    CHECK(widest->x == doctest::Approx(25).epsilon(0.001));
    CHECK(wide(*widest) == doctest::Approx(40).epsilon(0.001));
    CHECK(std::is_sorted(s.begin(), widest, [](const Stamp& a, const Stamp& b) { return wide(a) < wide(b); }));
    CHECK(std::is_sorted(widest, s.end(), [](const Stamp& a, const Stamp& b) { return wide(a) > wide(b); }));
    CHECK(wide(s.back()) < 5);
}

TEST_CASE("a dot is a whole stamp, also if the hand slipped a little") {
    for (float spacing : {0.01f, 0.1f, 1.0f}) for (float hard : {0.0f, 1.0f}) for (double slip : {0.0, 0.1, 0.5, 3.0}) {
        CAPTURE(spacing);
        CAPTURE(hard);
        CAPTURE(slip);
        Recipe r;
        r.spacing = spacing, r.hard = hard;
        const double all = wide(stamps_of(r, 30, level(0))[0]);
        r.taper_start = r.taper_end = 4, r.taper_opacity = 1;
        const std::vector<Stamp> s = stamps_of(r, 30, level(slip));
        REQUIRE(!s.empty());
        const auto whole = std::max_element(s.begin(), s.end(), [](const Stamp& a, const Stamp& b) { return wide(a) < wide(b); });
        CHECK(wide(*whole) == doctest::Approx(all).epsilon(0.001));
        CHECK(double(whole->opacity) == doctest::Approx(1).epsilon(0.001));
        CHECK(whole->halvings == 0);
    }
}

TEST_CASE("a stroke that falls off gets clearer evenly, and ends where the formula says") {
    Recipe r;
    r.fall_off = 0.5f;
    const std::vector<Stamp> s = stamps_of(r, 20, level(1000));
    const double length = 20 * (0.5 + 60 * 0.25);
    for (const Stamp& one : s) CHECK(double(one.opacity) == doctest::Approx(1 - one.x / length).epsilon(0.001));
    CHECK(s.back().x < length);
    CHECK(s.back().x > length - 5);
}

TEST_CASE("a fast hand makes a stroke thinner and clearer, or a slow one does") {
    auto at_speed = [](float amount, float speed) {
        Recipe r;
        r.speed_size = r.speed_opacity = amount, r.speed_spacing = 1, r.spacing = 0.5f;
        Link how = PRESSED;
        how.speed = speed;
        return stamps_of(held(r, 40), level(400, how), 7, Seen(2));  // seen twice as big, so twice as fast on the screen
    };
    const std::vector<Stamp> still = at_speed(0.5f, 0), fast = at_speed(0.5f, 0.6f), other = at_speed(-0.5f, 0);
    CHECK(wide(still[0]) == doctest::Approx(40));
    CHECK(still[1].x == doctest::Approx(20));
    CHECK(wide(fast[0]) == doctest::Approx(30));  // 1.2 pixels of the screen in a millisecond count for a half
    CHECK(double(fast[0].opacity) == doctest::Approx(0.75));
    CHECK(fast[1].x == doctest::Approx(15 * 2.5));
    CHECK(wide(other[0]) == doctest::Approx(20));
}

TEST_CASE("pressure and tilt change what they are set to") {
    Recipe r;
    r.pressure_size = 0.5f, r.pressure_opacity = -0.4f, r.pressure_flow = 1, r.pressure_bleed = 0.5f;
    r.tip = SQUARE, r.pressure_roundness = 0.6f, r.tilt_roundness = 0.5f, r.tilt_size = 1, r.tilt_opacity = 0.5f, r.tilt_bleed = 0.25f;
    r.pressure = Bend({{0, 0}, {0.3f, 0.5f}, {1, 1}});
    const Stamp s = stamps_of(r, 40, level(0, {0, 0, 0.3f, 90}))[0];
    CHECK(wide(s) == doctest::Approx(40 * 0.75 * 2).epsilon(0.001));
    CHECK(high(s) == doctest::Approx(wide(s) * 0.7 * 0.5).epsilon(0.001));
    CHECK(double(s.opacity) == doctest::Approx(0.8 * 0.5).epsilon(0.001));
    CHECK(double(s.flow) == doctest::Approx(0.5).epsilon(0.001));
    CHECK(double(s.gain) == doctest::Approx(1 / (1 - 0.95 * 0.5)).epsilon(0.001));
    // Something is left of a tip, however flat all of that makes it.
    r.tilt_roundness = 1, r.tilt_size = 0;
    const Stamp flat = stamps_of(r, 400, level(0, {0, 0, 1, 90}))[0];
    CHECK(high(flat) == doctest::Approx(wide(flat) * 0.03).epsilon(0.001));
}

TEST_CASE("size and opacity jitter only take away, and use all of their range") {
    Recipe r;
    r.spacing = 1, r.size_jitter = 0.5f, r.opacity_jitter = 0.25f;
    double thin = 1e9, thick = 0, faint = 1, strong = 0;
    for (const Stamp& s : stamps_of(r, 40, level(40000))) {
        thin = std::min(thin, wide(s)), thick = std::max(thick, wide(s));
        faint = std::min(faint, double(s.opacity)), strong = std::max(strong, double(s.opacity));
    }
    CHECK(thin >= 19.9);
    CHECK(thin < 20.3);
    CHECK(thick <= 40.1);
    CHECK(thick > 39.7);
    CHECK(faint >= 0.75);
    CHECK(faint < 0.755);
    CHECK(strong > 0.995);
}

TEST_CASE("a stamp that is thinner than a pixel is as wide as one, and fainter") {
    Recipe r;
    r.tip = SQUARE, r.roundness = 0.1f;
    const Stamp s = stamps_of(r, 4, level(0))[0];
    CHECK(wide(s) == doctest::Approx(4));
    CHECK(high(s) == doctest::Approx(1));
    CHECK(double(s.flow) == doctest::Approx(0.4));
}

// Place

TEST_CASE("scattered stamps stay within the limits, on both sides of the way") {
    Recipe r;
    r.spacing = 1, r.lateral_jitter = 1.5f, r.linear_jitter = 0.5f, r.size_jitter = 0.5f;
    double left = 0, right = 0, back = 0, ahead = 0, sum = 0;
    const std::vector<Stamp> s = stamps_of(r, 20, way(10000, [](double t) { return Point{24000 * t, 32000 * t}; }));
    for (size_t i = 0; i < s.size(); i++) {
        const double along = s[i].x * 0.6 + s[i].y * 0.8 - 20.0 * double(i), beside = s[i].y * 0.6 - s[i].x * 0.8;
        left = std::min(left, beside), right = std::max(right, beside), sum += beside;
        back = std::min(back, along), ahead = std::max(ahead, along);
    }
    CHECK(left >= -30);
    CHECK(left < -29.5);
    CHECK(right <= 30);
    CHECK(right > 29.5);
    CHECK(std::abs(sum / double(s.size())) < 1);
    CHECK(back >= -10.001);
    CHECK(back < -9.8);
    CHECK(ahead <= 10.001);
    CHECK(ahead > 9.8);
}

TEST_CASE("so many stamps lie on each place as the count says, but for those that jitter leaves out") {
    Recipe r;
    r.spacing = 1, r.count = 5;
    std::vector<Stamp> s = stamps_of(r, 20, level(200));
    CHECK(s.size() == 5 * 11);
    r.count_jitter = 1;
    s = stamps_of(r, 20, level(40000));
    std::vector<int> many(6);
    for (size_t i = 0; i < s.size();) {
        size_t n = 1;
        while (i + n < s.size() && s[i + n].x == s[i].x) n++;
        REQUIRE(n <= 5);
        many[n]++;
        i += n;
    }
    // Half a one is rounded, and at least one stays.
    CHECK(many[1] == doctest::Approx(2001 * 0.3).epsilon(0.1));
    CHECK(many[3] == doctest::Approx(2001 * 0.2).epsilon(0.1));
    CHECK(many[5] == doctest::Approx(2001 * 0.1).epsilon(0.2));
}

TEST_CASE("no two stamps of a stroke have the same luck, also if many lie on one place") {
    Recipe r;
    r.spacing = 1, r.count = 16, r.size_jitter = 0.5f;
    const std::vector<Stamp> s = stamps_of(r, 20, level(400));
    std::set<double> sizes;
    for (const Stamp& one : s) sizes.insert(wide(one));
    CHECK(s.size() == 16 * 21);
    CHECK(sizes.size() == s.size());
}

TEST_CASE("an airbrush leaves stamps by the clock, and the next one along the way is a gap further on") {
    Recipe r;
    r.sprays = true, r.spacing = 0.5f, r.taper_end = 2;
    // The tip can be further than the way that is known.
    std::vector<Move> moves{{Move::Down, PRESSED}};
    auto go = [&](Move::What what, double x) { moves.push_back({what, {x, 0, 1, 0}}); };
    go(Move::Along, 12), go(Move::Spray, 14), go(Move::Along, 20), go(Move::Along, 40), go(Move::Spray, 44), go(Move::Along, 100);
    std::vector<double> places;
    for (const Stamp& s : stamps_of(r, 20, moves)) {
        places.push_back(s.x);
        const double left = std::min((100 - s.x) / 40, 1.0), arch = left * (2 - left);
        CHECK(wide(s) == doctest::Approx(20 * (0.6 * arch + 0.4 * std::sqrt(arch))).epsilon(0.001));
    }
    for (size_t i = 0; double x : {0.0, 10.0, 14.0, 24.0, 34.0, 44.0, 54.0, 64.0}) CHECK(places[i++] == doctest::Approx(x));
}

// Turning

TEST_CASE("a tip follows a circle, however finely the way is given") {
    Recipe r;
    r.tip = BLOT, r.rotation = 1, r.angle = 30, r.spacing = 0.3f;
    for (int pieces : {60, 300, 2000}) {
        CAPTURE(pieces);
        const std::vector<Stamp> s = stamps_of(r, 20, circle(300, pieces));
        REQUIRE(s.size() > 300);
        // It goes by the last 6 places, and at first by the next ones. So it is off by half of that at most, and half a piece.
        for (const Stamp& one : s) CHECK(apart(turn_of(one), turns_of({one.x, one.y}) + 0.25 + 30.0 / 360) < 0.002 + 0.5 / pieces);
    }
    r.rotation = -1;
    const std::vector<Stamp> s = stamps_of(r, 20, circle(300, 300));
    for (const Stamp& one : s) CHECK(apart(turn_of(one), -turns_of({one.x, one.y}) - 0.25 + 30.0 / 360) < 0.005);
}

TEST_CASE("a tip that turns only half as far as the way does not jump when it goes round") {
    Recipe r;
    r.tip = BLOT, r.rotation = 0.5f, r.spacing = 0.2f;
    const std::vector<Stamp> s = stamps_of(r, 20, circle(100, 400, 3));
    for (size_t i = 1; i < s.size(); i++) CHECK(apart(turn_of(s[i]), turn_of(s[i - 1])) < 0.01);
    CHECK(apart(turn_of(s.back()), turn_of(s[0])) == doctest::Approx(0.5).epsilon(0.02));
}

TEST_CASE("the first stamp already looks where the stroke goes, and a dot looks to the right") {
    Recipe r;
    r.tip = BLOT, r.rotation = 1;
    const auto down = way(50, [](double t) { return Point{0, 100 * t}; });
    CHECK(turn_of(stamps_of(r, 20, down)[0]) == doctest::Approx(0.25));
    CHECK(turn_of(stamps_of(r, 20, level(0))[0]) == 0);
    // A large one does not turn with each tremble of the hand, but goes by a tenth of its width. And what is seen from
    // afar trembles more, as the hand is as unsteady on the screen as ever.
    auto trembles = [&](float size, double zoom) {
        double most = 0;
        const std::vector<Move> moves = way(400, [](double t) { return Point{2400 * t, 1.5 * std::sin(1000 * t)}; });
        for (const Stamp& s : stamps_of(held(r, size), moves, 7, zoom)) most = std::max(most, apart(turn_of(s), 0));
        return most;
    };
    CHECK(trembles(20, 1) > 0.05);
    CHECK(trembles(500, 1) < 0.015);
    CHECK(trembles(20, 0.1) < 0.015);
    // Nor does any take a first tremble for the way.
    auto shaky = down;
    shaky[1].to.x = -0.5, shaky[1].to.y = -0.2;
    CHECK(turn_of(stamps_of(r, 20, shaky)[0]) == doctest::Approx(0.25).epsilon(0.01));
}

TEST_CASE("a pen turns the tip by where it leans or by how it is twisted") {
    Recipe r;
    r.tip = BLOT, r.angle = 36;
    const Link how{0, 0, 1, 40, 0.2f, 0.3f, 0};
    CHECK(turn_of(stamps_of(r, 20, level(0, how))[0]) == doctest::Approx(0.1));
    r.turned_by = Turner::Lean;
    CHECK(turn_of(stamps_of(r, 20, level(0, how))[0]) == doctest::Approx(0.3));
    r.turned_by = Turner::Twist;
    CHECK(turn_of(stamps_of(r, 20, level(0, how))[0]) == doctest::Approx(0.4));
}

TEST_CASE("each stamp is turned by up to so much of a half turn, and each stroke begins with another angle") {
    Recipe r;
    r.tip = BLOT, r.spacing = 1, r.angle_jitter = 0.5f;
    double most = 0;
    for (const Stamp& s : stamps_of(r, 20, level(20000))) most = std::max(most, apart(turn_of(s), 0));
    CHECK(most <= 0.25);
    CHECK(most > 0.245);
    r.angle_jitter = 0, r.randomized = true;
    const std::vector<Stamp> one = stamps_of(r, 20, level(200), 1), other = stamps_of(r, 20, level(200), 2);
    CHECK(turn_of(one[0]) == turn_of(one.back()));
    CHECK(apart(turn_of(one[0]), turn_of(other[0])) > 0.01);
}

TEST_CASE("half of the stamps are mirrored if that is wanted") {
    Recipe r;
    r.tip = BLOT, r.spacing = 1, r.flip_x = r.flip_y = true;
    int across = 0, down = 0;
    const std::vector<Stamp> s = stamps_of(r, 20, level(40000));
    for (const Stamp& one : s) across += one.tip.xx < 0, down += one.tip.yy < 0;
    CHECK(across == doctest::Approx(1000).epsilon(0.08));
    CHECK(down == doctest::Approx(1000).epsilon(0.08));
}

TEST_CASE("a tip that stays upright looks the same however the canvas is turned or mirrored") {
    Recipe r;
    r.tip = BLOT, r.angle = 25, r.roundness = 0.6f, r.upright = true;
    const Link how{0, 0, 1, 40, 0.1f, 0, 0};
    Camera look;
    for (double turn : {0.0, 0.7, -2.0}) for (bool flipped : {false, true})
    for (bool leans : {false, true}) for (float rotation : {0.0f, 1.0f, 0.4f}) {
        CAPTURE(turn);
        CAPTURE(flipped);
        CAPTURE(leans);
        CAPTURE(rotation);
        look.turn = turn, look.flipped = flipped;
        r.rotation = rotation, r.turned_by = leans ? Turner::Lean : Turner::Nothing;
        auto to_canvas = [&](Point p) { return minus(look.to_canvas(p.x, p.y), look.to_canvas(0, 0)); };
        // The same stroke on the screen, with a pen that leans the same way there.
        for (double length : {0.0, 200.0}) {  // a dot as well
            auto seen_way = [&](const std::function<Point(Point)>& place) {
                Link l = how;
                l.toward = float(turns_of(place(heading(double(how.toward)))));
                return way(40, [&](double t) { return place({length * t, length * t / 3}); }, l);
            };
            const Stamp level = stamps_of(held(r, 30), seen_way([](Point p) { return p; }), 7, Seen(1)).back();
            const Stamp turned = stamps_of(held(r, 30), seen_way(to_canvas), 7, Seen(1, look.lean(), flipped)).back();
            for (Point p : {Point{1, 0}, Point{0, 1}}) {
                const Point on_turned = under(turned.tip, to_canvas(p)), on_level = under(level.tip, p);
                CHECK(on_turned.x == doctest::Approx(on_level.x).epsilon(0.001));
                CHECK(on_turned.y == doctest::Approx(on_level.y).epsilon(0.001));
            }
        }
    }
}

// Grain

TEST_CASE("a grain that rolls along lies under a stroke as if it stood still, and one that does not is dragged along") {
    Recipe r;
    r.grain = GRAIN, r.grain_moves = true, r.grain_scale = 2, r.spacing = 0.3f, r.lateral_jitter = 0.5f;
    // Whether a stamp puts this pixel of the grain on that place of the canvas.
    auto puts = [](const Stamp& s, Point pixel, Point on) {
        const Point p = plus({double(s.grain_x), double(s.grain_y)}, under(s.grain, minus(on, {s.x, s.y})));
        return std::abs(std::remainder(p.x - pixel.x, 64)) < 0.001 && std::abs(std::remainder(p.y - pixel.y, 32)) < 0.001;
    };
    const std::vector<Stamp> rolls = stamps_of(r, 40, circle(100, 200));
    for (const Stamp& s : rolls) CHECK(puts(s, {double(rolls[0].grain_x), double(rolls[0].grain_y)}, {rolls[0].x, rolls[0].y}));
    CHECK(double(rolls[0].grain.xx) == doctest::Approx(0.5));
    r.grain_movement = 0;
    const std::vector<Stamp> dragged = stamps_of(r, 40, circle(100, 200));
    for (const Stamp& s : dragged) CHECK(puts(s, {double(dragged[0].grain_x), double(dragged[0].grain_y)}, {s.x, s.y}));
    // Each stroke begins elsewhere, unless that is turned off. Then it is as if the grain lay still, wherever they begin.
    CHECK(stamps_of(r, 40, level(0), 1)[0].grain_x != stamps_of(r, 40, level(0), 2)[0].grain_x);
    r.grain_offset = false;
    CHECK(stamps_of(r, 40, level(0), 1)[0].grain_x == 0);
    r.grain_movement = 1;
    for (const Stamp& s : stamps_of(r, 40, way(9, [](double t) { return Point{1e6 + 100 * t, 77 * t}; }))) CHECK(puts(s, {5e5, 0}, {1e6, 0}));
}

TEST_CASE("a grain turns with the way, and rolls on evenly as it does") {
    Recipe r;
    r.grain = GRAIN, r.grain_moves = true, r.grain_rotation = 1, r.spacing = 0.3f;
    const std::vector<Stamp> s = stamps_of(r, 20, circle(200, 400));
    for (size_t i = 1; i < s.size(); i++) {
        CHECK(apart(turns_of({double(s[i].grain.xx), double(s[i].grain.xy)}), turns_of({s[i].x, s[i].y}) + 0.25) < 0.01);
        // Always the same way over the grain: along its rows.
        CHECK(std::remainder(double(s[i].grain_x - s[i - 1].grain_x), 64) == doctest::Approx(6).epsilon(0.01));
        CHECK(std::abs(std::remainder(double(s[i].grain_y - s[i - 1].grain_y), 32)) < 0.2);
    }
}

TEST_CASE("the depth of a grain goes by pressure, tilt and chance, but not below its least") {
    Recipe r;
    r.grain = GRAIN, r.grain_moves = true, r.grain_depth = 0.8f, r.grain_depth_pressure = 1, r.grain_depth_least = 0.25f;
    auto depth = [&](float pressure, float tilt) { return double(stamps_of(r, 20, level(0, {0, 0, pressure, tilt}))[0].depth); };
    CHECK(depth(1, 0) == doctest::Approx(0.8));
    CHECK(depth(0.5f, 0) == doctest::Approx(0.4));
    CHECK(depth(0.1f, 0) == doctest::Approx(0.2));
    r.grain_depth_tilt = -0.5f;
    CHECK(depth(1, 0) == doctest::Approx(0.8));
    CHECK(depth(1, 90) == doctest::Approx(0.4));
}

TEST_CASE("a grain that zooms grows with the brush") {
    Recipe r;
    r.grain = GRAIN, r.grain_moves = true;
    CHECK(double(stamps_of(r, 512, level(0))[0].grain.xx) == doctest::Approx(1));
    r.grain_zoom = 1;
    CHECK(double(stamps_of(r, 512, level(0))[0].grain.xx) == doctest::Approx(0.5));
    CHECK(double(stamps_of(r, 64, level(0))[0].grain.xx) == doctest::Approx(4));
}

// Color

TEST_CASE("the stamps of a stroke vary in color as far as the settings let them, and are the same in a second run") {
    constexpr uint32_t ORANGE = 0x2080e0, BLUE = 0xf04010;
    Recipe r;
    r.spacing = 1;
    auto inks = [&] { return stamps_of(held(r, 20), level(2000), 7, 1, {ORANGE, BLUE}); };
    auto spread = [](const std::vector<Stamp>& s, int i) {
        const auto [a, b] = std::minmax_element(s.begin(), s.end(), [i](const Stamp& p, const Stamp& q) { return p.ink[i] < q.ink[i]; });
        return std::pair{a->ink[i], b->ink[i]};
    };
    r.stamp_second = 0.5f;  // half of the way to the second color at most
    CHECK(spread(inks(), 0).first >= (224 + 16) / 2.0f);
    CHECK(spread(inks(), 0).first < 125);
    CHECK(spread(inks(), 0).second > 220);
    CHECK(print_of(inks()) == print_of(inks()));
    r = {}, r.spacing = 1, r.stamp_lightness = 1;
    CHECK(spread(inks(), 2).first == doctest::Approx(32).epsilon(0.1));
    CHECK(spread(inks(), 2).second > 250);
    r = {}, r.spacing = 1, r.stamp_darkness = 1;
    CHECK(spread(inks(), 0).first < 5);
    r = {}, r.spacing = 1, r.stamp_hue = 1;
    for (int i = 0; i < 3; i++) {  // the whole wheel, as strong and bright as before
        CHECK(spread(inks(), i).first == doctest::Approx(32).epsilon(0.01));
        CHECK(spread(inks(), i).second == doctest::Approx(224).epsilon(0.01));
    }
    r = {}, r.spacing = 1, r.stamp_saturation = 1;
    CHECK(spread(inks(), 0).first == doctest::Approx(224));
    CHECK(spread(inks(), 2).first < 20);
    CHECK(spread(inks(), 2).second > 180);
    r.stamp_saturation = 0.25f;  // a quarter of the way to a gray or to a full color at most
    CHECK(spread(inks(), 2).first >= 24);
    CHECK(spread(inks(), 2).second <= 80);
    CHECK(spread(inks(), 2).second > 65);
}

TEST_CASE("a gray stays gray, whatever happens to hue and saturation") {
    Recipe r;
    r.stamp_hue = r.stamp_saturation = 1, r.stamp_lightness = 0.5f;
    for (const Stamp& s : stamps_of(held(r, 20), level(500), 7, 1, 0x606060)) {
        CHECK(s.ink[0] == s.ink[1]);
        CHECK(s.ink[1] == s.ink[2]);
    }
}

TEST_CASE("pressure and tilt bring other colors") {
    constexpr uint32_t RED = 0x2020e0, GREEN = 0x20e020;
    auto ink = [&](const Recipe& r, float pressure, float tilt) {
        const Stamp s = stamps_of(held(r, 20), level(0, {0, 0, pressure, tilt}), 7, 1, {RED, GREEN})[0];
        return std::vector<double>{double(s.ink[0]), double(s.ink[1]), double(s.ink[2])};
    };
    auto near = [](const std::vector<double>& a, const std::vector<double>& b) {
        return std::equal(a.begin(), a.end(), b.begin(), [](double p, double q) { return std::abs(p - q) < 0.01; });
    };
    Recipe r;
    r.pressure_second = 1;
    CHECK(near(ink(r, 0, 0), {224, 32, 32}));
    CHECK(near(ink(r, 0.5f, 0), {128, 128, 32}));
    CHECK(near(ink(r, 1, 0), {32, 224, 32}));
    r.pressure_second = -1;
    CHECK(near(ink(r, 1, 0), {224, 32, 32}));
    CHECK(near(ink(r, 0, 0), {32, 224, 32}));
    r = {}, r.tilt_hue = 1.0f / 3;
    CHECK(near(ink(r, 1, 0), {224, 32, 32}));
    CHECK(near(ink(r, 1, 90), {32, 224, 32}));
    r = {}, r.tilt_brightness = -0.5f, r.pressure_brightness = 0.5f;
    CHECK(near(ink(r, 0, 90), {112, 16, 16}));
    CHECK(near(ink(r, 1, 0), {239.5, 143.5, 143.5}));
    r = {}, r.pressure_saturation = 1;
    CHECK(near(ink(r, 0, 0), {224, 224, 224}));
    CHECK(near(ink(r, 1, 0), {224, 32, 32}));
}

TEST_CASE("a stroke whose color only changes as a whole paints with one color") {
    Recipe r;
    r.stroke_hue = 1;
    const Walker one(held(r, 20), 0x2020e0, 1, 1), other(held(r, 20), 0x2020e0, 1, 2);
    CHECK(!one.has_inks());
    CHECK(one.finish().paint != other.finish().paint);
    CHECK(Walker(held(Recipe{}, 20), 0x123456, 1, 1).finish().paint == 0xff123456);
    r.does = Does::Erase;
    CHECK(Walker(held(r, 20), 0x123456, 1, 1).finish().paint == 0);
}

// The second brush

TEST_CASE("a second brush goes its own way, and is as big as the first one times its size") {
    Recipe second;
    second.spacing = 0.4f, second.size_jitter = 0.3f, second.flow = 0.5f;
    second.stamp_hue = 1, second.size = 3, second.does = Does::Erase, second.paper = 1;  // these do not count
    Recipe r;
    r.second = std::make_shared<const Recipe>(second), r.second_size = 2;
    const Brush b = second_of(held(r, 30));
    CHECK(b.size == 60);
    CHECK(b.flow == 0.5f);
    const Walker w(b, 0, 1, 7);
    CHECK(!w.has_inks());
    CHECK(w.recipe().does == Does::Paint);
    CHECK(w.recipe().paper == 0);
    CHECK(stamps_of(b, level(500))[1].x == doctest::Approx(24));
    // Not even the same chance, moved on by a few stamps.
    const std::vector<Stamp> one = stamps_of(b, level(20000), 100), other = stamps_of(b, level(20000), 100 + SECOND_SEED);
    for (size_t shift = 0; shift < 50; shift++) {
        double both = 0;
        for (size_t i = 0; i + shift < one.size(); i++) both += (wide(one[i]) - 51) * (wide(other[i + shift]) - 51);
        CHECK(std::abs(both / double(one.size())) < 27 * 0.2);
    }
}

TEST_CASE("a setting that does not count in a second brush changes nothing in it") {
    Recipe r = everything();
    for (const Glaze glaze : {Glaze::Intense, Glaze::UniformBlending}) {
        Recipe one = everything_wet();
        one.glaze = glaze;
        r.second = std::make_shared<const Recipe>(one);
        const Recipe was = *second_of(held(r, 30)).make;
        for (const Setting& s : settings()) {
            if (counts_in_second(s)) continue;
            CAPTURE(s.key);
            Recipe other = one;
            const float value = s.get(one);
            const double place = place_of(s, value);
            if (s.unit == Unit::Choice || s.unit == Unit::Switch) s.set(other, value < s.most ? value + 1 : 0);
            else s.set(other, value_at(s, place > 0.5 ? place - 0.45 : place + 0.45));
            r.second = std::make_shared<const Recipe>(other);
            CHECK(*second_of(held(r, 30)).make == was);
        }
    }
}

// What is settled

TEST_CASE("what a walker has settled does not change however the stroke goes on") {
    std::mt19937 bits(3);
    for (uint32_t round = 0; round < 60; round++) {
        CAPTURE(round);
        Recipe r = everything();
        if (bits() % 2) r.taper_end = 0;
        if (bits() % 3 == 0) r.taper_start = 0;
        if (bits() % 3 == 0) r.rotation = r.lateral_jitter = r.linear_jitter = r.grain_rotation = 0;
        if (bits() % 3 == 0) r.tip = {}, r.roundness = 1, r.pressure_roundness = r.tilt_roundness = r.roundness_jitter = r.width_jitter = 0;
        if (bits() % 4 == 0) r = *basic(Tool(bits() % 5));
        const Brush b = held(r, float(1 + bits() % 40));
        const std::vector<Move> moves = scribble(round, int(bits() % 300));
        const std::vector<Stamp> at_once = stamps_of(b, moves);

        Walker walker(b, 0, 1, 7);
        std::vector<Stamp> stamps;
        std::vector<Move> rest;
        for (size_t i = 0; i < moves.size();) {
            const size_t more = std::min<size_t>(1 + bits() % 7, moves.size() - i);
            rest.insert(rest.end(), moves.begin() + std::ptrdiff_t(i), moves.begin() + std::ptrdiff_t(i + more));
            i += more;
            const size_t n = walker.settled(rest);
            walker.go(rest, n, stamps);
            rest.erase(rest.begin(), rest.begin() + std::ptrdiff_t(n));
            if (!walker.waits()) CHECK(rest.empty());
            // A copy that goes on elsewhere does not matter.
            std::vector<Stamp> elsewhere;
            rest.push_back({Move::Along, {9, 9, 1, 0}});
            Walker(walker).end(rest, elsewhere);
            rest.pop_back();
        }
        walker.end(rest, stamps);
        REQUIRE(stamps.size() == at_once.size());
        CHECK(print_of(stamps) == print_of(at_once));
    }
}

TEST_CASE("a walker waits no longer than it has to") {
    Recipe r;
    CHECK(!Walker(held(r, 20), 0, 1, 7).waits());
    r.taper_end = 2;
    Walker w(held(r, 20), 0, 1, 7);
    std::vector<Stamp> stamps;
    std::vector<Move> moves = level(39);
    CHECK(w.settled(moves) == 0);
    moves = level(300);  // the last taper is 40 long, and links are 3
    const size_t n = w.settled(moves);
    CHECK(moves[n - 1].to.x > 255);
    CHECK(moves[n - 1].to.x < 260);
}

TEST_CASE("the stamps of a stroke with everything are the ones they always were, with every compiler") {
    std::vector<Stamp> stamps;
    Walker(held(everything(), 30), {0x3070c0, 0xa03010}, Seen(1.5, 0.3, true), 12345).end(scribble(5, 400), stamps);
    CHECK(stamps.size() == 742);
    // The last bit of `hypot` is another one where the C library was built for newer processors.
    CHECK(print_of(stamps, 1e-4) == 16339196486401127661u);
}

TEST_CASE("a place that is reported twice changes nothing") {
    const std::vector<Move> once = scribble(4, 100);
    std::vector<Move> twice;
    for (const Move& m : once) twice.push_back(m), twice.push_back(m), twice.back().what = m.what == Move::Down ? Move::Along : m.what;
    CHECK(print_of(stamps_of(everything(), 20, twice)) == print_of(stamps_of(everything(), 20, once)));
}

TEST_CASE("nothing gets out of hand, however odd the numbers are") {
    for (float size : {1.0f, 500.0f}) for (double far : {0.0, 1e9}) for (float pressure : {0.0f, 1.0f}) for (float speed : {0.0f, 1e6f}) {
        CAPTURE(size);
        CAPTURE(far);
        CAPTURE(pressure);
        CAPTURE(speed);
        auto place = [&](double t) { return Point{far + 3000 * t, -far + 100 * std::sin(9 * t)}; };
        for (const Recipe& r : {everything(), Recipe{}, *basic(Tool::Pencil)}) {
            const std::vector<Stamp> stamps = stamps_of(r, size, way(20, place, {0, 0, pressure, 80, 0.3f, 0.7f, speed}));
            CHECK(stamps.size() < 30000);
            for (const Stamp& s : stamps) {
                REQUIRE(std::hypot(s.x - far, s.y + far) < 6000);
                REQUIRE(s.extent < 1000);
                REQUIRE(s.flow > 0);
                REQUIRE(s.opacity > 0);
                REQUIRE(s.opacity <= 1);
                REQUIRE(std::isfinite(s.gain + s.depth + s.tip.xx + s.tip.xy + s.tip.yx + s.tip.yy + s.ink[0] + s.ink[1] + s.ink[2]));
                REQUIRE(std::isfinite(s.grain_x + s.grain_y + s.grain.xx + s.grain.xy + s.grain.yx + s.grain.yy));
            }
        }
    }
}

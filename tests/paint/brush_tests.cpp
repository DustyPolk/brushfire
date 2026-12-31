// Whole strokes of brushes that use what a recipe can hold: docs/brush-suite.md.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <set>
#include <string_view>

#include "hands.hpp"
#include "paint/grain.hpp"
#include "paint/numbers.hpp"
#include "paint/turns.hpp"
#include "recipes.hpp"

using namespace hands;
using namespace recipes;

namespace {

constexpr uint64_t MS = 1'000'000, START = 1'000'000'000;
const Colors PAINTS{0x2080e0, 0xf04010};

std::vector<Point> line(Point a, Point b, int pieces = 60) {
    std::vector<Point> out;
    for (int i = 0; i <= pieces; i++) out.push_back(plus(a, times(minus(b, a), double(i) / pieces)));
    return out;
}
void draw(Drawing& d, const Recipe& r, float size, const std::vector<Point>& places) { hands::draw(d, held(r, size), BLACK, 1.0f, places); }

// Something to paint on: a wide stripe that is not quite solid.
void underpaint(Drawing& d, Point at = {}) { stripe(d, faint(with(FULL, 120), 0.8f), 0x60a040, at.x - 150, at.x + 250, at.y + 60); }

// A hand with a pen that is never quite sure: it presses, leans and turns differently all the time, and rests now and then.
std::vector<Touch> restless(uint32_t seed, int touches, Point at = {}, double pace = 5) {
    std::mt19937 bits(seed);
    auto any = [&](double lo, double hi) { return lo + (hi - lo) * double(bits()) / 4294967296.0; };
    std::vector<Touch> out;
    Touch t{at.x, at.y, float(any(0.1, 0.5)), float(any(0, 50)), START, float(any(-0.5, 0.5)), float(any(0, 1))};
    double dir = any(0, 6), press = double(*t.pressure);
    for (int i = 0; i < touches; i++) {
        out.push_back(t);
        dir += any(-0.4, 0.4);
        t.x += std::cos(dir) * pace, t.y += std::sin(dir) * pace;
        press = clamp(press + any(-0.1, 0.15), 0.0, 1.0);
        t.pressure = float(press), t.tilt = clamp(t.tilt + float(any(-4, 4)), 0.0f, 80.0f);
        t.toward += float(any(-0.03, 0.03)), t.twist += float(any(-0.03, 0.03));
        t.at_ns += uint64_t(any(1, 15)) * MS + (bits() % 12 == 0 ? 250 * MS : 0);
    }
    return out;
}

// Draws that, and shows as many pictures between two touches as `pictures` says, at times that it makes up.
void draw(Drawing& d, const Brush& b, const std::vector<Touch>& touches, const std::function<int()>& pictures = [] { return 0; }, Seen seen = 1) {
    d.press(b, PAINTS, seen, touches[0]);
    for (size_t i = 1; i <= touches.size(); i++) {
        const uint64_t from = touches[i - 1].at_ns, to = i < touches.size() ? touches[i].at_ns : from + 300 * MS;
        const int n = pictures();
        for (int k = 1; k <= n; k++) d.tick(from + (to - from) * uint64_t(k) / uint64_t(n + 1));
        if (i < touches.size()) d.follow(touches[i]);
        else d.tick(to);  // it rests there for a moment, so that an airbrush goes on
    }
    d.lift();
}

uint64_t drawn(const Brush& b, const std::vector<Touch>& touches, const std::function<int()>& pictures = [] { return 0; }) {
    Drawing d;
    underpaint(d);
    draw(d, b, touches, pictures, Seen(1.5, 0.4, true));
    return hash_of(d);
}

// Where each stretch of a row begins that is more than half covered.
std::vector<int64_t> stretches(const Drawing& d, int64_t y, int64_t from, int64_t to) {
    std::vector<int64_t> out;
    for (int64_t x = from; x < to; x++)
        if (alpha(d, x, y) >= 128 && alpha(d, x - 1, y) < 128) out.push_back(x);
    return out;
}

int off(uint32_t a, uint32_t b) {  // how far two pixels are apart, by the channel where it is most
    int most = 0;
    for (int i = 0; i < 32; i += 8) most = std::max(most, std::abs(int(a >> i & 0xff) - int(b >> i & 0xff)));
    return most;
}

}  // namespace

// Pictures

TEST_CASE("the pixels of a stroke do not depend on which pictures of it were shown") {
    Recipe r = everything();
    SUBCASE("with everything at once") {}
    SUBCASE("rubbing out") { r.does = Does::Erase; }
    SUBCASE("blending") { r = blended(); }
    SUBCASE("mixing with what is there") { r = everything_wet(); }
    SUBCASE("mixing and going on beyond the opacity, with stamps that go over into each other") {
        r = everything_wet(), r.glaze = Glaze::IntenseBlending;
        r.attack = 1, r.lateral_jitter = 0, r.linear_jitter = 0, r.count = 1;
    }
    SUBCASE("mixing and spraying") { r = everything_wet(), r.sprays = true; }
    SUBCASE("wet paint that runs around a tip much narrower than its square") {
        r = {}, r.glaze = Glaze::UniformBlending, r.blur = 0.6f, r.roundness = 0.4f;
        r.tip = picture(6, 64, [](double, double) { return 1.0; });
    }
    SUBCASE("spraying") { r.sprays = true; }
    SUBCASE("light glaze") { r.glaze = Glaze::Light; }
    SUBCASE("a still grain") { r.grain_moves = false, r.grain_cut = Cut::LinearHeight; }
    SUBCASE("a round tip") {
        r.tip = {}, r.hard = 0.3f;
        r.roundness = 1, r.pressure_roundness = r.tilt_roundness = r.roundness_jitter = r.width_jitter = 0;
    }
    SUBCASE("a plain brush that tapers and sprays") {
        r = {}, r.hard = 0.5f, r.sprays = true;
        r.taper_start = 1, r.taper_end = 4, r.taper_opacity = 0.5f;
    }
    std::mt19937 bits(9);
    struct Round { float size, smooth; double pace; };
    for (const Round& round : {Round{2, 0, 5}, Round{20, 0.8f, 5}, Round{8, 0.5f, 30}}) {  // the last one swings off where the line was shown ahead
        CAPTURE(round.size);
        Brush b = held(r, round.size);
        b.smooth = round.smooth, b.opacity = 0.7f;
        const std::vector<Touch> touches = restless(uint32_t(round.size), 30, {0, 60}, round.pace);
        const uint64_t alone = drawn(b, touches);
        CHECK(drawn(b, touches, [] { return 1; }) == alone);
        CHECK(drawn(b, touches, [&] { return int(bits() % 4); }) == alone);
    }
}

TEST_CASE("the pixels of a large stroke do not depend on that either, though it is laid in portions") {
    Recipe r = everything();
    SUBCASE("with everything at once") {}
    SUBCASE("mixing with what is there") { r = everything_wet(); }
    SUBCASE("blending") { r = blended(); }
    SUBCASE("blending with a finger") { r = *basic(Tool::Blend); }
    std::mt19937 bits(9);
    const std::vector<Touch> touches = restless(3, 12, {0, 60}, 300);
    const uint64_t alone = drawn(held(r, 300), touches);
    CHECK(drawn(held(r, 300), touches, [] { return 1; }) == alone);
    CHECK(drawn(held(r, 300), touches, [&] { return int(bits() % 3); }) == alone);
}

TEST_CASE("a line is shown up to the hand, but one of a slow brush only as far as there is time for") {
    auto ends = [](Glaze glaze) {  // where it does while it is drawn, and in the end
        Recipe r;
        r.glaze = glaze, r.spacing = 0.05f, r.taper_end = 5, r.taper_size = 0.5f;
        Drawing d;
        uint64_t at = START;
        d.press(held(r, 300), BLACK, 1, {0, 0, 1.0f, 0, at});
        for (double x = 100; x <= 3000; x += 100) d.follow({x, 0, 1.0f, 0, at += 8 * MS}), d.tick(at);
        const int64_t shown = d.bounds()->x1;
        d.lift();
        return std::pair{shown, d.bounds()->x1};
    };
    const auto [quick, quick_end] = ends(Glaze::Uniform);
    const auto [slow, slow_end] = ends(Glaze::UniformBlending);
    CHECK(quick > 3000);
    CHECK(slow > 1500);
    CHECK(slow < 2800);
    CHECK(slow_end == doctest::Approx(quick_end).epsilon(0.01));
}

TEST_CASE("a stroke is shown with its end, and that end moves on with it") {
    Recipe r;
    r.taper_start = 1, r.taper_end = 4;
    Drawing d;
    const std::vector<Point> places = line({0, 0}, {400, 0});
    uint64_t at = START;
    d.press(held(r, 30), BLACK, 1, {0, 0, 1.0f, 0, at});
    for (const Point& p : places) {
        d.follow({p.x, p.y, 1.0f, 0, at += 8 * MS});
        d.tick(at);
        if (p.x < 200) continue;
        CHECK(thickness(d, int64_t(p.x) - 125, -40, 40) == 30);
        CHECK(thickness(d, int64_t(p.x) - 60, -40, 40) == doctest::Approx(30 * (0.6 * 0.75 + 0.4 * std::sqrt(0.75))).epsilon(0.1));
        CHECK(thickness(d, int64_t(p.x) - 2, -40, 40) <= 4);
    }
    d.lift();
}

TEST_CASE("an airbrush goes on for as long as it rests, also if it waits for the end of its stroke") {
    Recipe r;
    r.sprays = true, r.hard = 0, r.flow = 0.05f, r.spacing = 0.5f, r.taper_end = 3, r.taper_size = 0.5f;
    auto rested = [&](uint64_t seconds, uint64_t beat) {  // with a picture every so many milliseconds
        Drawing d;
        uint64_t at = START;
        d.press(held(r, 20), BLACK, 1, {0, 0, 1.0f, 0, at});
        auto go = [&](int from, int to) {
            for (int x = from; x <= to; x += 5) d.follow({double(x), 0, 1.0f, 0, at += 8 * MS});
        };
        go(5, 100);
        const uint64_t from = at, until = at + seconds * 1000 * MS;
        for (uint64_t t = from + beat * MS; t < until; t += beat * MS) d.tick(t);
        at = until;
        go(105, 200);
        d.lift();
        return std::pair{hash_of(d), alpha(d, 100, 0)};
    };
    CHECK(rested(0, 16).second < 60);
    CHECK(rested(2, 16).second > 120);
    for (uint64_t seconds : {2, 50}) CHECK(rested(seconds, 16) == rested(seconds, 700));
}

// Size

TEST_CASE("a tapered stroke is thin at both ends and whole in the middle, a short one is a leaf, and a dot is a whole stamp") {
    Recipe r;
    r.taper_start = r.taper_end = 3, r.taper_tip = 0;
    for (float size : {8.0f, 40.0f}) for (double widths : {12.0, 2.0, 0.0}) {
        CAPTURE(size);
        CAPTURE(widths);
        const double w = double(size), all = w * widths, end = std::min(3 * w, all / 2);
        Drawing d;
        draw(d, r, size, line({0, 0}, {all, 0}));
        CHECK(thickness(d, int64_t(all / 2), -50, 50) == int(w));
        auto radius = [&](double x) {
            const double t = all > 0 ? std::min({x / end, (all - x) / end, 1.0}) : 1;
            return w / 2 * t * (2 - t);
        };
        for (double part : {0.02, 0.1, 0.25, 0.4, 0.6, 0.75, 0.9, 0.98}) {
            CAPTURE(part);
            const double x = std::floor(all * part);
            double square = 0;  // of how high all circles of the stroke together reach there
            for (double c = 0; c <= all; c += 0.25) square = std::max(square, radius(c) * radius(c) - (c - x - 0.5) * (c - x - 0.5));
            CHECK(std::abs(thickness(d, int64_t(x), -50, 50) - 2 * std::sqrt(square)) <= 2);
        }
    }
}

TEST_CASE("a stroke is as wide as the brush says, from the smallest size to the largest") {
    for (float size : {1.0f, 12.0f, 500.0f}) for (const Picture& tip : {Picture{}, SQUARE}) {
        CAPTURE(size);
        Recipe r;
        r.tip = tip, r.spacing = 0.2f;
        Drawing d;
        const double y = size == 1 ? 0.5 : 0;
        draw(d, r, size, line({0, y}, {100, y}));
        CHECK(thickness(d, 50, -300, 300) == doctest::Approx(double(size)).epsilon(0.02));  // the edge of an enlarged picture is soft
    }
}

// Places

TEST_CASE("stamps are as far apart as the spacing says, and jitter makes the gaps longer on the mean") {
    Recipe r;
    r.spacing = 2;
    Drawing even;
    draw(even, r, 6, line({0, 0}, {3000, 0}));
    const std::vector<int64_t> dots = stretches(even, 0, -10, 3010);
    REQUIRE(dots.size() == 251);
    for (size_t i = 0; i < dots.size(); i++) CHECK(dots[i] == 12 * int64_t(i) - 3);
    r.spacing_jitter = 0.5f;
    Drawing uneven;
    draw(uneven, r, 6, line({0, 0}, {3000, 0}));
    CHECK(double(stretches(uneven, 0, -10, 3010).size()) == doctest::Approx(3000 / 12.0 / 1.5).epsilon(0.05));
}

TEST_CASE("scattered stamps stay within the limits and use all of them") {
    Recipe r;
    r.spacing = 0.5f, r.lateral_jitter = 1.5f, r.tip = SQUARE;
    Drawing d;
    draw(d, r, 10, line({0, 0}, {3000, 0}));
    const Area b = *d.bounds();
    CHECK(b.y0 >= -15 - 5 - 1);
    CHECK(b.y0 <= -15 - 5 + 2);
    CHECK(b.y1 <= 15 + 5 + 1);
    CHECK(b.y1 >= 15 + 5 - 2);
    CHECK(b.x0 >= -6);
    CHECK(b.x1 <= 3006);
}

TEST_CASE("a flat tip follows a circle if it turns with the stroke, and else makes thick and thin") {
    for (const Picture& tip : {Picture{}, SQUARE}) {
        Recipe r;
        r.tip = tip, r.roundness = 0.15f, r.angle = 90, r.rotation = 1, r.spacing = 0.25f;
        std::vector<Point> ring;
        for (int i = 0; i <= 200; i++) ring.push_back(plus({300, 300}, times(heading(i / 200.0), 200)));
        // How thick the line is at some place of the circle, seen from its middle.
        auto thick = [](const Drawing& d, double turn) {
            int n = 0;
            for (double far = 150; far < 250; far += 0.25) {
                const Point p = plus({300, 300}, times(heading(turn), far));
                n += alpha(d, int64_t(std::floor(p.x)), int64_t(std::floor(p.y))) >= 128;
            }
            return n / 4.0;
        };
        Drawing turns, stays;
        draw(turns, r, 30, ring);
        for (int i = 0; i < 16; i++) CHECK(std::abs(thick(turns, i / 16.0) - 30) <= 2);
        r.rotation = 0;
        draw(stays, r, 30, ring);
        CHECK(std::abs(thick(stays, 0.25) - 30) <= 2);  // here it goes across, and the tip stands upright
        CHECK(std::abs(thick(stays, 0) - 30 * 0.15) <= 2);
    }
}

TEST_CASE("a stroke that falls off gets clearer evenly, and ends where the formula says") {
    Recipe r;
    r.fall_off = 0.5f;
    Drawing d;
    draw(d, r, 10, line({0, 0}, {600, 0}));
    const double length = 10 * (0.5 + 60 * 0.25);
    CHECK(std::abs(double(d.bounds()->x1) - (length + 5)) <= 3);
    for (double part : {0.25, 0.5, 0.75}) CHECK(alpha(d, int64_t(length * part), 0) / 255.0 == doctest::Approx(1 - part).epsilon(0.08));
    // A large hard tip does not leave a ring with each of its stamps.
    r.fall_off = 0.8f;
    Drawing hard;
    draw(hard, r, 60, line({0, 0}, {300, 0}));
    for (int64_t x = 35; x < 200; x++) CHECK(std::abs(int(alpha(hard, x, 0)) - int(alpha(hard, x + 1, 0))) <= 4);
    r.fall_off = 0.5f;
    // What is between two shades is rounded either way by chance, or a long one would come in steps.
    Drawing wide;
    draw(wide, r, 40, line({0, 0}, {600, 0}));
    int uneven = 0;
    for (int64_t x = 50; x < 550; x++) uneven += alpha(wide, x, 1) != alpha(wide, x, 2);
    CHECK(uneven > 100);
}

TEST_CASE("where a hard stroke fades, its edge stays where it was") {
    Recipe r;
    r.taper_end = 4, r.taper_size = 0, r.taper_opacity = 1;
    Drawing d;
    draw(d, r, 60, line({0, 0}, {540, 0}));
    auto beside = [&](int64_t x) { return double(alpha(d, x, 30)) / double(alpha(d, x, 0)); };  // the edge is on the side of that pixel
    CHECK(beside(100) < 0.3);
    for (int64_t x = 310; x < 420; x++) CHECK(std::abs(beside(x) - beside(100)) < 0.05);
}

// Grain

TEST_CASE("a grain that lies still is in the same place under every stroke, and one that moves is not") {
    Recipe r;
    r.grain = GRAIN, r.grain_scale = 1.5f, r.spacing = 0.1f;
    auto differs = [&](const std::vector<Point>& first, const std::vector<Point>& second) {  // in the middle, where they cross
        Drawing one, other;
        draw(one, r, 60, first), draw(other, r, 60, second);
        int most = 0;
        for (int y = -12; y < 12; y++) for (int x = -12; x < 12; x++) most = std::max(most, off(one.pixel(x, y), other.pixel(x, y)));
        return most;
    };
    const std::vector<Point> across = line({-100, 0}, {100, 0}), down = line({30, -120}, {-30, 90});
    CHECK(differs(across, down) <= 1);  // but for the noise that rounds it
    r.grain_moves = true;
    CHECK(differs(across, down) > 100);
    // One that rolls lies under all strokes as if it lay still if none of them begins elsewhere on it.
    CHECK(differs({{-8, 3}}, {{10, -5}}) > 100);
    r.grain_offset = false;
    CHECK(differs({{-8, 3}}, {{10, -5}}) <= 1);
}

TEST_CASE("a grain that is dragged along leaves streaks, and one that rolls does not") {
    Recipe r;
    r.grain = GRAIN, r.grain_moves = true, r.spacing = 0.02f, r.tip = SQUARE, r.glaze = Glaze::Light;
    auto change = [&] {  // from one pixel to the next, along the stroke and across it
        Drawing d;
        draw(d, r, 40, line({0, 0}, {300, 0}));
        double along = 0, across = 0;
        for (int y = -15; y < 15; y++) for (int x = 100; x < 200; x++) {
            along += std::abs(double(alpha(d, x, y)) - double(alpha(d, x + 1, y)));
            across += std::abs(double(alpha(d, x, y)) - double(alpha(d, x, y + 1)));
        }
        return along / across;
    };
    CHECK(change() > 0.7);
    r.grain_movement = 0;
    CHECK(change() < 0.1);
}

// Color

TEST_CASE("the stamps of a stroke vary in color, and are the same in a second run") {
    Recipe r;
    r.spacing = 1.5f, r.stamp_hue = 0.5f, r.stamp_darkness = 0.5f, r.stamp_second = 0.3f;
    auto run = [&](double y) {
        Drawing d;
        hands::draw(d, held(r, 12), PAINTS.first, 1.0f, line({0, y}, {900, y}));
        std::set<uint32_t> inks;
        for (int i = 0; i < 50; i++) inks.insert(d.pixel(18 * i, int64_t(y)));
        return std::pair{hash_of(d), inks};
    };
    CHECK(run(0).second.size() > 45);
    CHECK(run(0).first == run(0).first);
    CHECK(run(0).second != run(256).second);  // another stroke has other luck
}

TEST_CASE("each stroke has a color of its own if that is wanted") {
    Recipe r;
    r.stroke_hue = 1;
    Drawing d;
    std::set<uint32_t> inks;
    for (int i = 0; i < 12; i++) {
        hands::draw(d, held(r, 12), PAINTS.first, 1.0f, line({0, 20.0 * i}, {100, 20.0 * i}));
        inks.insert(d.pixel(50, 20 * i));
        for (int x = 5; x < 95; x++) CHECK(d.pixel(x, 20 * i) == d.pixel(50, 20 * i));
    }
    CHECK(inks.size() > 9);
}

// The second brush

TEST_CASE("there is only paint where both brushes are") {
    Recipe dots;
    dots.spacing = 2;
    Recipe r;
    r.second = std::make_shared<const Recipe>(dots), r.second_size = 0.5f;
    Drawing d, whole;
    draw(d, r, 40, line({0, 0}, {400, 0}));
    r.second = std::make_shared<const Recipe>(), r.second_size = 2;
    draw(whole, r, 40, line({0, 0}, {400, 0}));
    r.second = {};
    Drawing alone;
    draw(alone, r, 40, line({0, 0}, {400, 0}));
    CHECK(stretches(d, 0, -30, 430).size() == 11);
    CHECK(thickness(d, 200, -30, 30) == 20);
    CHECK(d.bounds()->x1 <= 412);
    // One that is just like the first one still has other luck, so there are few places where both are.
    r.spacing = 1, r.lateral_jitter = 2;
    Drawing first, both;
    draw(first, r, 20, line({0, 0}, {900, 0}));
    r.second = std::make_shared<const Recipe>(r), r.second_size = 1;
    draw(both, r, 20, line({0, 0}, {900, 0}));
    CHECK(double(print_of(both.layer().sheet).alpha) < 0.5 * double(print_of(first.layer().sheet).alpha));
    // Far away from the second one, on tiles where it has never been, there is nothing.
    r = {}, r.second = std::make_shared<const Recipe>(), r.second_size = 0.1f;
    Drawing narrow;
    draw(narrow, r, 500, line({0, 0}, {400, 0}));
    CHECK(narrow.bounds()->y0 >= -27);
    CHECK(narrow.bounds()->y1 <= 27);
    // One that covers all of the first one leaves it as it is.
    CHECK(thickness(whole, 200, -30, 30) == 40);
    for (int64_t x = -25; x < 425; x += 5) for (int64_t y = -25; y < 25; y++) CHECK(off(whole.pixel(x, y), alone.pixel(x, y)) <= 1);
}

TEST_CASE("a grain of the second brush that lies still is in the same place under every stroke") {
    Recipe rough, r;
    rough.grain = GRAIN;
    r.second = std::make_shared<const Recipe>(rough), r.second_size = 1.5f;
    Drawing one, other, smooth;
    draw(one, r, 60, {{-8, 3}}), draw(other, r, 60, {{10, -5}});
    r.second = {};
    draw(smooth, r, 60, {{0, 0}});
    int most = 0, cut = 0;
    for (int y = -12; y < 12; y++) for (int x = -12; x < 12; x++) {
        most = std::max(most, off(one.pixel(x, y), other.pixel(x, y)));
        cut = std::max(cut, off(one.pixel(x, y), smooth.pixel(x, y)));
    }
    CHECK(most <= 1);
    CHECK(cut > 100);
}

// Strength

TEST_CASE("the stamps of a brush with little flow add up, and a stroke is as strong as the pen presses") {
    Recipe r;
    r.flow = 0.1f, r.spacing = 0.1f;
    Drawing faint;
    draw(faint, r, 40, line({0, 0}, {200, 0}));
    CHECK(alpha(faint, 100, 0) / 255.0 == doctest::Approx(1 - std::pow(0.9, 10)).epsilon(0.05));
    // Also where there would be more of them than half a pixel lets through.
    r.flow = 0.05f, r.spacing = 0.02f;
    for (float size : {6.0f, 12.0f, 40.0f}) {
        CAPTURE(size);
        Drawing dense;
        draw(dense, r, size, line({0, 0}, {200, 0}));
        CHECK(alpha(dense, 100, 0) / 255.0 == doctest::Approx(1 - std::pow(0.95, 50)).epsilon(0.03));
    }
    r = {}, r.pressure_opacity = 1;
    std::vector<Touch> touches;
    for (int i = 0; i <= 100; i++) touches.push_back({4.0 * i, 0, 0.2f + 0.008f * float(i), 0, START + uint64_t(i) * 8 * MS});
    Drawing rising;
    draw(rising, held(r, 40), touches);
    for (int x : {50, 200, 380}) CHECK(alpha(rising, x, 0) / 255.0 == doctest::Approx(0.2 + 0.002 * (x + 20)).epsilon(0.03));
}

// Erasing, locked layers, the selected area

TEST_CASE("a brush with a picture for a tip rubs out in that shape, and only where there is something") {
    Drawing d;
    underpaint(d);
    const Drawing before = [] { Drawing copy; underpaint(copy); return copy; }();
    const size_t tiles = d.layer().sheet.count();
    Recipe r;
    r.tip = SQUARE, r.spacing = 0.1f, r.does = Does::Erase;
    draw(d, r, 30, line({0, 60}, {100, 60}));
    for (int64_t y = 60 - 40; y < 60 + 40; y++) for (int64_t x = -30; x < 130; x++) {
        const bool inside = x >= -14 && x < 114 && y >= 46 && y < 74, near = x >= -16 && x < 116 && y >= 44 && y < 76;
        if (inside) CHECK(d.pixel(x, y) == 0);
        if (!near) CHECK(d.pixel(x, y) == before.pixel(x, y));
    }
    draw(d, r, 30, line({0, 700}, {900, 700}));  // where there is nothing
    CHECK(d.layer().sheet.count() == tiles);
}

TEST_CASE("on a locked layer a pictured tip changes the color of what is there, and nothing else") {
    Recipe r = everything();
    SUBCASE("with dry paint") {}
    SUBCASE("with wet paint") { r = everything_wet(); }
    SUBCASE("blending") { r = blended(); }
    Drawing d;
    underpaint(d);
    const Drawing before = [] { Drawing copy; underpaint(copy); return copy; }();
    d.toggle_lock(d.layer().id);
    const size_t tiles = d.layer().sheet.count();
    draw(d, held(r, 40), restless(4, 60, {0, 60}));
    bool changed = false;
    const Area b = *before.bounds();
    CHECK(*d.bounds() == b);
    CHECK(d.layer().sheet.count() == tiles);
    for (int64_t y = b.y0; y < b.y1; y++) for (int64_t x = b.x0; x < b.x1; x++) {
        REQUIRE(alpha(d, x, y) == alpha(before, x, y));
        changed = changed || d.pixel(x, y) != before.pixel(x, y);
    }
    CHECK(changed);
    const uint64_t hash = hash_of(d);
    r.does = Does::Erase;
    draw(d, held(r, 40), restless(4, 60, {0, 60}));
    CHECK(hash_of(d) == hash);
}

TEST_CASE("a pictured tip only paints in the selected area") {
    auto in_two_colors = [] { Drawing d; underpaint(d); stripe(d, with(FULL, 30), RED, -150, 250, 60); return d; };
    Drawing d = in_two_colors();
    const Drawing before = in_two_colors();
    d.select({{20, 20}, {90, 20}, {90, 90}, {20, 90}}, Joins::New);
    Recipe r = everything();
    SUBCASE("painting") {}
    SUBCASE("painting with wet paint") { r = everything_wet(); }
    SUBCASE("rubbing out") { r.does = Does::Erase; }
    SUBCASE("blending") { r = blended(); }
    draw(d, held(r, 60), restless(2, 60, {40, 60}));
    bool changed = false;
    for (int64_t y = -100; y < 250; y++) for (int64_t x = -250; x < 350; x++) {
        const bool inside = x >= 20 && x < 90 && y >= 20 && y < 90;
        if (inside) changed = changed || d.pixel(x, y) != before.pixel(x, y);
        else REQUIRE(d.pixel(x, y) == before.pixel(x, y));
    }
    CHECK(changed);
}

// Back again

TEST_CASE("undoing gives back the exact pixels, and redoing those of the stroke") {
    std::vector<Recipe> brushes{everything_wet(), blended(), everything(), everything()};
    brushes[3].does = Does::Erase;
    for (const Recipe& r : brushes) {
        Drawing d;
        underpaint(d);
        const Print before = print_of(d.layer().sheet);
        draw(d, held(r, 35), restless(8, 60, {0, 60}), [] { return 1; });
        const Print after = print_of(d.layer().sheet);
        CHECK(after != before);
        CHECK(d.undo());
        CHECK(print_of(d.layer().sheet) == before);
        CHECK(d.redo());
        CHECK(print_of(d.layer().sheet) == after);
    }
}

TEST_CASE("a shape of any brush leaves nothing behind where it is pulled away from") {
    Recipe r = everything();
    SUBCASE("painting") {}
    SUBCASE("painting with wet paint") { r = everything_wet(); }
    SUBCASE("rubbing out") { r.does = Does::Erase; }
    SUBCASE("blending") { r = blended(); }
    auto shape = [](double x) { return Shape::line({x, 0}, {x + 90, 100}, false); };
    Drawing d, at_once;
    for (Drawing* one : {&d, &at_once}) underpaint(*one), one->begin_shape(shape(one == &d ? 200 : 0), held(r, 25), PAINTS, 1);
    for (double x : {200.0, 100.0, -300.0, 0.0}) d.reshape(shape(x)), d.tick(0);
    at_once.tick(0);
    CHECK(hash_of(d) == hash_of(at_once));
    d.settle();
    CHECK(d.undo());
    Drawing bare;
    underpaint(bare);
    CHECK(print_of(d.layer().sheet) == print_of(bare.layer().sheet));
}

TEST_CASE("a large shape takes several pictures, and is seen as it was until it is done") {
    Recipe r = everything_wet();
    SUBCASE("painting") { r.spacing = 0.03f; }
    SUBCASE("blending") { r = blended(), r.spacing = 0.03f; }
    SUBCASE("blending with a finger") { r = *basic(Tool::Blend); }
    auto shape = [](double x) { return Shape::line({x, 0}, {x + 900, 700}, false); };
    auto begin = [&](Drawing& d, double x) {
        underpaint(d);
        d.begin_shape(shape(x), held(r, 300), PAINTS, 1);
    };
    struct Seen { int pictures = 0, news = 0; };  // until it is done, and in how many of them there was something new
    auto wait = [](Drawing& d) {
        Seen out;
        while (d.is_behind()) {
            const uint64_t was = hash_of(d);
            d.tick(0);
            out.pictures++, out.news += hash_of(d) != was;
        }
        return out;
    };
    auto alone = [&](double x) {
        Drawing d;
        begin(d, x);
        wait(d);
        return hash_of(d);
    };
    Drawing d;
    begin(d, 0);
    const Seen first = wait(d);
    CHECK(first.pictures > 1);
    CHECK(first.news == 1);
    // While the hand pulls it on there is something new now and then, and once it lets go only the last one counts.
    for (bool pulled : {true, false}) {
        d.reshape(shape(200));
        d.tick(0);
        d.reshape(shape(300));
        if (!pulled) d.lift();
        CHECK(wait(d).news == (pulled ? 2 : 1));
        CHECK(hash_of(d) == alone(300));
        d.reshape(shape(0));
        wait(d);
    }
    // If something else comes next, that waits until all is there.
    Drawing at_once;
    begin(at_once, 0);
    d.reshape(shape(300));
    d.tick(0);
    d.reshape(shape(0));
    for (Drawing* one : {&d, &at_once}) one->settle();
    CHECK(hash_of(d) == hash_of(at_once));
}

TEST_CASE("a pen that presses harder before it moves makes a stroke as if it had pressed that hard from the start") {
    Recipe r;
    r.taper_end = 2, r.rotation = 1, r.tip = BLOT, r.spacing = 0.03f;
    SUBCASE("in size") { r.pressure_size = 0.8f; }
    SUBCASE("in how flat the tip is") { r.pressure_roundness = 0.8f; }
    SUBCASE("in its color") { r.pressure_second = 1; }
    SUBCASE("in how much wet paint it lays") { r.pressure_flow = 0.8f, r.glaze = Glaze::IntenseBlending; }
    SUBCASE("in how strongly it blends") { r.pressure_opacity = 0.8f, r.does = Does::Blend; }
    auto stroke = [&](std::vector<float> presses) {
        std::vector<Touch> touches;
        // It trembles a little where it is set down.
        for (size_t i = 0; i < presses.size(); i++) touches.push_back({0.5 * double(i), 0, presses[i], 0, START + i * 8 * MS});
        for (int i = 1; i < 40; i++) touches.push_back({4.0 * i, 0, 0.9f, 0, touches.back().at_ns + 8 * MS});
        return drawn(held(r, 20), touches, [] { return 1; });
    };
    CHECK(stroke({0.1f, 0.4f, 0.7f, 0.9f}) == stroke({0.9f, 0.9f, 0.9f, 0.9f}));
}

// Odd strokes

TEST_CASE("nothing breaks, however fast, far away, large, small or light a stroke is") {
    struct Odd { float size, pressure; Point from, to; };
    const std::initializer_list<Odd> strokes = {
        {1, 1, {1e9, -1e9}, {1e9 + 3000, -1e9}}, {1, 0, {}, {3000, 0}}, {500, 0, {}, {300, 0}}, {500, 1, {1e9, -1e9}, {1e9 + 300, -1e9}}};
    std::vector<Recipe> brushes{everything(), everything_wet(), blended(), {}, {}, {}};
    brushes[4].glaze = Glaze::UniformBlending, brushes[4].attack = brushes[4].blur = 0.5f;
    brushes[5].does = Does::Blend;
    for (const Odd& o : strokes) for (const Recipe& r : brushes) {
        CAPTURE(o.size);
        CAPTURE(o.pressure);
        Drawing d;
        underpaint(d, o.from);
        const Print before = print_of(d.layer().sheet);
        // All of it within a hundredth of a second.
        const Point bend = plus(times(plus(o.from, o.to), 0.5), {0, 40});
        std::vector<Touch> touches;
        for (Point p : {o.from, bend, o.to}) touches.push_back({p.x, p.y, o.pressure, 80, START + touches.size() * 5 * MS});
        draw(d, held(r, o.size), touches);
        const Area b = *d.bounds();
        CHECK(double(b.x0) > o.from.x - 2500);
        CHECK(double(b.x1) < o.to.x + 2500);
        CHECK(double(b.y1 - b.y0) < 5000);
        if (print_of(d.layer().sheet) != before) d.undo();
        CHECK(print_of(d.layer().sheet) == before);
    }
}

TEST_CASE("a tip whose picture is all black leaves nothing") {
    std::vector<Recipe> brushes(3);
    brushes[1].glaze = Glaze::UniformBlending, brushes[1].blur = 1;
    brushes[2].does = Does::Blend;
    for (Recipe& r : brushes) {
        r.tip = picture(20, 10, [](double, double) { return 0.0; });
        Drawing d;
        underpaint(d);
        const Print before = print_of(d.layer().sheet);
        draw(d, r, 40, {{0, 0}, {60, 90}, {200, 60}});
        CHECK(print_of(d.layer().sheet) == before);
    }
}

TEST_CASE("the pixels of the same stroke are the same far away from the origin") {
    Recipe r = everything();
    SUBCASE("with dry paint") {}
    SUBCASE("with wet paint") { r = everything_wet(); }
    SUBCASE("blending") { r = blended(); }
    // Without anything that goes by chance or by the place, but for the noise.
    for (const Setting& s : settings())
        if (std::string_view(s.key).find("jitter") != std::string_view::npos || s.section == Section::Color) s.put(r, 0);
    r.randomized = r.flip_x = r.flip_y = false;
    r.second = {}, r.paper = 0;
    r.grain_offset = false, r.grain_zoom = 0, r.grain_movement = 0.5f;  // so the far place is on the same one of the grain
    const int64_t far = int64_t(1) << 30;
    Drawing here, there;
    hands::draw(here, held(r, 20), PAINTS.first, 1.0f, line({0, 0}, {200, 70}));
    hands::draw(there, held(r, 20), PAINTS.first, 1.0f, line({double(far), double(far)}, {double(far + 200), double(far + 70)}));
    int most = 0;
    for (int y = -20; y < 90; y++) for (int x = -20; x < 220; x++) most = std::max(most, off(here.pixel(x, y), there.pixel(far + x, far + y)));
    CHECK(most <= 1);
}

// All settings

TEST_CASE("each setting changes the pixels, but for where the table says why it does not") {
    std::vector<Recipe> brushes{everything(), everything(), everything(), blended(), everything_wet(), {}, {}};
    brushes[1].grain_moves = false;
    brushes[2].does = Does::Erase;
    Recipe& rough = brushes[5];  // a round brush that is not flattened
    rough.hard = 0.5f, rough.taper_end = 1, rough.count = 2, rough.lateral_jitter = 0.2f;

    std::vector<Point> bend;
    for (int i = 0; i <= 20; i++) bend.push_back({3.0 * i, 20 + 0.1 * i * i});
    auto pixels = [&](const Recipe& r) {
        Drawing d;
        underpaint(d);
        Sheet sheet = d.layer().sheet;
        Stroke stroke(fresh(std::make_shared<const Recipe>(r)), PAINTS, false, Seen(1, 0.5, true), {0, 0, 1.0f, 0, START}, paper_grain(), sheet);
        stroke.redraw(bend, {0.6f, 45, 0.1f, 0.3f, 0.5f});
        stroke.finish();
        return print_of(sheet).hash;
    };
    std::set<std::string_view> works;
    for (const Recipe& r : brushes) {
        const uint64_t was = pixels(r);
        for (const Setting& s : settings()) {
            const std::string_view key = s.key;
            CAPTURE(key);
            // The next choice, the other way round, or well away from where it is.
            const float value = s.get(r);
            const double place = place_of(s, value);
            Recipe other = r;
            if (s.unit == Unit::Choice) s.set(other, value < s.most ? value + 1 : 0);
            else if (s.unit == Unit::Switch) s.set(other, 1 - value);
            else s.set(other, value_at(s, place > 0.5 ? place - 0.45 : place + 0.45));
            const bool same = pixels(other) == was;
            if (s.idle(r)) CHECK(same);
            else if (!same) works.insert(key);
        }
    }
    for (const Setting& s : settings()) {
        // These steady the hand, or only say where a slider begins, or need a hand that rests, or a mouse.
        const std::string_view key = s.key;
        if (s.section == Section::Steady || key == "sprays" || key == "mouse_pressure") continue;
        if (key.starts_with("least_") || key.starts_with("most_")) continue;
        CAPTURE(key);
        CHECK(works.contains(key));
    }
}

// What the trail tells about the hand.
#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <span>
#include <vector>

#include "doctest.h"
#include "paint/trail.hpp"
#include "paint/turns.hpp"

using namespace paint;

namespace {

constexpr uint64_t START = 1'000'000'000, MS = 1'000'000;

using Goes = std::function<Point(double ms)>;
using Touches = std::vector<Touch>;

// What a mouse or a pen tells while it goes somewhere, so many times a second. A mouse is only ever on whole pixels, and is
// silent while it stays on one.
Touches mouse(double hz, double until, const Goes& goes) {
    Touches all;
    for (double ms = 0; ms <= until; ms += 1000 / hz) {
        const Point p = goes(ms), on = {std::round(p.x), std::round(p.y)};
        if (all.empty() || on != Point{all.back().x, all.back().y}) all.push_back({on.x, on.y, {}, 0, START + uint64_t(ms * 1e6)});
    }
    return all;
}
Touches pen(double hz, double until, const Goes& goes, const std::function<float(double ms)>& presses = [](double) { return 0.5f; }) {
    Touches all;
    for (double ms = 0; ms <= until; ms += 1000 / hz) all.push_back({goes(ms).x, goes(ms).y, presses(ms), 0, START + uint64_t(ms * 1e6)});
    return all;
}

// A hand trembles some 8 to 11 times a second, by up to two pixels here.
Point shaken(Point p, double ms) {
    const double t = ms / 1000 * 2 * std::numbers::pi;
    return plus(p, {std::sin(t * 8.3) + std::sin(t * 11.1 + 2), std::sin(t * 9.1 + 1) + std::sin(t * 10.7 + 4)});
}
// Along straight lines from corner to corner.
Goes along(std::vector<Point> corners, double speed) {
    return [=](double ms) {
        double left = ms * speed;
        for (size_t i = 1; i < corners.size(); i++) {
            const Point way = minus(corners[i], corners[i - 1]);
            if (left <= length(way)) return plus(corners[i - 1], times(way, left / length(way)));
            left -= length(way);
        }
        return corners.back();
    };
}
constexpr double RADIUS = 90;
Goes around(double speed) {
    return [=](double ms) { return Point{RADIUS * std::sin(ms * speed / RADIUS), -RADIUS * std::cos(ms * speed / RADIUS)}; };
}
Goes shaking(const Goes& goes) {
    return [=](double ms) { return shaken(goes(ms), ms); };
}

struct Line {
    std::vector<Link> way;                // all of it, from the first place on
    size_t lifted;                        // so many of these were there when the hand let go
    std::vector<Link> tips, hands;        // after each report
};
Line drawn(const Steady& how, const Touches& all) {
    Trail trail(how, all[0]);
    Line line{{trail.tip()}, 0, {trail.tip()}, {trail.hand()}};
    for (size_t i = 1; i < all.size(); i++) {
        trail.follow(all[i], line.way);
        line.tips.push_back(trail.tip());
        line.hands.push_back(trail.hand());
    }
    line.lifted = line.way.size();
    trail.lift(line.way);
    return line;
}

Point place(const Link& l) { return {l.x, l.y}; }

const std::vector<Steady> KINDS = {{}, {.smooth = 0.4f}};

}  // namespace

// What a link tells of the hand

TEST_CASE("the speed of the hand is told steadily, whatever reports it and however often") {
    for (double speed : {0.3, 1.0}) {
        const Goes goes = along({{0, 0}, {2000, 700}}, speed);
        for (const Touches& all : {mouse(1000, 900, goes), mouse(125, 900, goes), pen(130, 900, goes)}) {
            const Line line = drawn({}, all);
            for (const Link& l : line.way)
                if (length(place(l)) > 100 * speed) CHECK(std::abs(l.speed / speed - 1) < 0.1);
        }
    }
}

TEST_CASE("the tremble of a hand hardly shows in its speed") {
    const Line line = drawn({}, mouse(1000, 1500, shaking(along({{0, 0}, {800, 0}}, 0.5))));
    for (const Link& l : line.way)
        if (l.x > 60) CHECK(std::abs(l.speed / 0.5 - 1) < 0.12);
}

TEST_CASE("a hand that goes around in small loops is told as fast as it is") {
    const Goes loops = [](double ms) { return Point{25 * std::sin(ms * 1.5 / 25), 25 * std::cos(ms * 1.5 / 25)}; };
    for (const Touches& all : {mouse(1000, 600, loops), pen(130, 600, loops)}) {
        const Line line = drawn({}, all);
        for (size_t i = line.way.size() / 3; i < line.way.size(); i++) CHECK(std::abs(line.way[i].speed / 1.5 - 1) < 0.15);
    }
}

TEST_CASE("more reports on the same way leave the speed as it is") {
    const Goes goes = [](double ms) { return Point{ms * ms / 1000, 60 * std::sin(ms / 90)}; };
    // In between, the second one tells the places on the straight way from one report of the first to the next.
    const Touches few = pen(125, 800, goes), many = pen(1000, 800, [&](double ms) {
        const double from = std::floor(ms / 8) * 8;
        return plus(goes(from), times(minus(goes(from + 8), goes(from)), (ms - from) / 8));
    });
    const Line one = drawn({}, few), other = drawn({}, many);
    for (size_t i = 0; i < few.size(); i++) CHECK(std::abs(one.hands[i].speed - other.hands[i * 8].speed) < 0.001f);
}

TEST_CASE("the speed falls to nothing while the hand rests") {
    for (const Steady& how : {Steady{}, Steady{.smooth = 0.5f}}) {
        const Touches all = mouse(1000, 700, along({{0, 0}, {1000, 0}}, 0.8));
        Trail trail(how, all[0]);
        std::vector<Link> way;
        for (size_t i = 1; i < all.size(); i++) trail.follow(all[i], way);
        float before = trail.tip().speed;
        CHECK(before > 0.5f);
        while (trail.due() != NEVER) {
            trail.go_on(way);
            CHECK(trail.tip().speed <= before);
            before = trail.tip().speed;
        }
        CHECK(before < 0.001f);
        CHECK(trail.hand().speed == 0);
    }
}

TEST_CASE("between two places of the hand its speed changes evenly") {
    // It gets faster and faster around a bend, and tells its place seldom.
    const Line line = drawn({}, pen(50, 400, [](double ms) { return around(ms / 500)(ms); }));
    int stretches = 0;
    for (size_t i = 2; i < line.way.size(); i++) {
        const float now = line.way[i].speed - line.way[i - 1].speed, before = line.way[i - 1].speed - line.way[i - 2].speed;
        CHECK(now > 0);
        if (std::abs(now - before) > 1e-4f) stretches++;
    }
    CHECK(line.way.size() > 60);
    CHECK(stretches <= 20);
}

TEST_CASE("a pen that turns past a whole turn is not taken to turn all the way back") {
    Touches all = pen(130, 500, along({{0, 0}, {300, 0}}, 0.5));
    for (size_t i = 0; i < all.size(); i++) all[i].toward = i < 20 ? 0.95f : 0.05f, all[i].twist = i < 20 ? 0.1f : 0.9f;
    for (const Steady& how : KINDS) {
        const Line line = drawn(how, all);
        for (const Link& l : line.way) {
            CHECK(std::abs(turn_between(0, l.toward, 1)) < 0.051);
            CHECK(std::abs(turn_between(0, l.twist, 1)) < 0.101);
        }
        CHECK(turn_between(0, line.way.back().toward, 1) == doctest::Approx(0.05).epsilon(0.01));
        CHECK(turn_between(0, line.way.back().twist, 1) == doctest::Approx(-0.1).epsilon(0.01));
    }
}

TEST_CASE("which way a pen leans and how it is twisted is smoothed like its tilt") {
    Trail trail({}, {0, 0, 0.5f, 0, START});
    std::vector<Link> way;
    for (int i = 1; i <= 10; i++) {
        trail.follow({i * 3.0, 0, 0.5f, 40, START + i * 8 * MS, 0.2f, 0.1f}, way);
        const Link hand = trail.hand();
        CHECK(hand.tilt < 40);
        CHECK(hand.toward / 0.2f == doctest::Approx(hand.tilt / 40).epsilon(0.001));
        CHECK(hand.twist / 0.1f == doctest::Approx(hand.tilt / 40).epsilon(0.001));
    }
}

// All of it

TEST_CASE("what a stroke becomes depends on the hand, and not on when it was looked at") {
    // With rests in it, short and long.
    Touches all;
    double late = 0;
    for (const Touch& t : pen(400, 1500, shaking(around(0.4)), [](double ms) { return float(0.5 + 0.4 * std::sin(ms / 70)); })) {
        all.push_back(t);
        if (all.size() % 97 == 0) late += double(all.size());
        all.back().at_ns += uint64_t(late * 1e6);
    }
    for (const Steady& how : KINDS) {
        auto seen = [&](uint64_t every, bool pictures) {
            Trail trail(how, all[0]);
            std::vector<Link> way;
            for (size_t i = 1; i < all.size(); i++) {
                for (uint64_t at = all[i - 1].at_ns; every > 0 && at < all[i].at_ns; at += every) {
                    while (trail.due() <= at) trail.go_on(way);
                    std::vector<Link> shown;
                    if (pictures) Trail(trail).run_ahead(trail.ahead(), shown);
                }
                trail.follow(all[i], way);
            }
            trail.lift(way);
            return way;
        };
        const std::vector<Link> once = seen(0, false);
        CHECK(once.size() > 300);
        for (const std::vector<Link>& way : {seen(MS, false), seen(16 * MS, true), seen(37 * MS, true)}) {
            REQUIRE(way.size() == once.size());
            bool same = true;
            for (size_t i = 0; i < way.size(); i++)
                same = same && place(way[i]) == place(once[i]) && way[i].pressure == once[i].pressure && way[i].speed == once[i].speed;
            CHECK(same);
        }
    }
}

TEST_CASE("the line goes on to where the hand let go") {
    for (const Steady& how : KINDS)
        for (const Touches& all : {mouse(1000, 1100, shaking(around(0.5))), mouse(125, 30, around(1)), Touches{{7, 8, {}, 0, START}},
                                   Touches{{0, 0, {}, 0, 0}, {50, 0, {}, 0, 0}, {50, 90, {}, 0, 0}, {-20, 40, {}, 0, 0}}}) {
            const Line line = drawn(how, all);
            CHECK(place(line.way.back()) == Point{all.back().x, all.back().y});
            for (const Link& l : line.way) CHECK(std::abs(l.x) + std::abs(l.y) < 200);
        }
}

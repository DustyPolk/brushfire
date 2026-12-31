// How the trail steadies a hand, and what it tells about it. The limits are wide: they are about what is seen in a line.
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
double apart(const Link& a, const Link& b) { return length(minus(place(a), place(b))); }

// The nearest that a line comes to a place.
double nearest(const std::vector<Link>& way, Point p) {
    double least = 1e9;
    for (size_t i = 1; i < way.size(); i++) {
        const Point a = place(way[i - 1]), u = minus(place(way[i]), a), v = minus(p, a);
        const double all = dot(u, u);
        least = std::min(least, length(minus(v, times(u, all > 0 ? std::clamp(dot(u, v) / all, 0.0, 1.0) : 0))));
    }
    return least;
}
// How much a line wobbles that should go along y = 0, without its two ends.
double wobble(const std::vector<Link>& way) {
    double sum = 0, all = 0;
    for (size_t i = 1; i < way.size(); i++) {
        if (way[i].x < way.back().x * 0.2 || way[i].x > way.back().x * 0.8) continue;
        sum += way[i].y * way[i].y * apart(way[i], way[i - 1]);
        all += apart(way[i], way[i - 1]);
    }
    return std::sqrt(sum / all);
}
// Places along a line that are so many pixels apart.
std::vector<Point> even(std::span<const Link> way, double gap) {
    std::vector<Point> out{place(way[0])};
    for (const Link& l : way)
        while (length(minus(place(l), out.back())) >= gap) {
            const Point step = minus(place(l), out.back());
            out.push_back(plus(out.back(), times(step, gap / length(step))));
        }
    return out;
}
double degrees(Point a, Point b) { return std::abs(std::atan2(cross(a, b), dot(a, b))) * 180 / std::numbers::pi; }
// The most that they turn at one of them.
double sharpest(const std::vector<Point>& places) {
    double most = 0;
    for (size_t i = 2; i < places.size(); i++)
        most = std::max(most, degrees(minus(places[i - 1], places[i - 2]), minus(places[i], places[i - 1])));
    return most;
}

const Steady ROPE{.motion_filtering = 1}, MEAN{.stabilization = 1}, PRESSURE{.pressure_smoothing = 1};
const Steady TIGHT{.motion_filtering = 1, .expression = 1};
const std::vector<Steady> KINDS = {{}, {.smooth = 0.4f}, ROPE, TIGHT, MEAN, PRESSURE, {.motion_filtering = 0.2f}, {.stabilization = 0.2f},
                                   {.motion_filtering = 0.6f, .expression = 0.5f, .zoom = 2}, {0.3f, 0.4f, 0.5f, 0.7f, 0.6f, 0.5}};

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
    for (const Steady& how : {Steady{}, MEAN, Steady{.smooth = 0.5f}}) {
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

// Pressure

TEST_CASE("smoothed pressure is late by up to 0.4 s, however often the pen reports") {
    auto presses = [](double ms) { return float(0.1 + ms / 2000); };
    for (float much : {0.25f, 1.0f})
        for (double hz : {130, 1000}) {
            const Line line = drawn({.pressure_smoothing = much}, pen(hz, 1200, along({{0, 0}, {1000, 0}}, 0.5), presses));
            CHECK(line.tips.back().pressure == doctest::Approx(presses(1200 - 400 * double(much))).epsilon(0.01));
            CHECK(place(line.tips.back()) == place(line.hands.back()));
        }
}

TEST_CASE("smoothed pressure gets to that of a pen that rests") {
    for (const Steady& how : {PRESSURE, Steady{.stabilization = 1, .pressure_smoothing = 1}}) {
        Trail trail(how, {0, 0, 0.2f, 0, START});
        std::vector<Link> way;
        trail.follow({10, 0, 0.8f, 0, START + 10 * MS}, way);
        CHECK(trail.tip().pressure < 0.3f);
        while (trail.due() != NEVER) trail.go_on(way);
        CHECK(trail.tip().pressure == 0.8f);
    }
}

TEST_CASE("thick and thin stay where the pen pressed, however long the rope") {
    const Goes goes = along({{0, 0}, {600, 0}}, 0.5);
    const Line line = drawn(ROPE, pen(130, 1200, goes, [&](double ms) { return goes(ms).x < 300 ? 0.9f : 0.1f; }));
    for (const Link& l : line.way) {
        if (l.x < 290) CHECK(l.pressure == 0.9f);
        if (l.x > 310) CHECK(l.pressure == 0.1f);
    }
}

TEST_CASE("a grip holds the tip like the hand from then on") {
    Trail trail({0.3f, 0.5f, 0.5f, 0, 1}, {0, 0, 0.1f, 0, START});
    std::vector<Link> way;
    trail.follow({1, 0, 0.9f, 30, START + 8 * MS, 0.2f}, way);
    CHECK(trail.tip().pressure < 0.5f);
    trail.grip();
    const Link hand = trail.hand();
    CHECK(trail.tip().pressure == hand.pressure);
    CHECK(trail.tip().tilt == hand.tilt);
    CHECK(trail.tip().toward == hand.toward);
    way.clear();
    for (int i = 2; i < 100; i++) trail.follow({i * 4.0, 0, 0.9f, hand.tilt, START + i * 8 * MS, hand.toward}, way);
    trail.lift(way);
    for (const Link& l : way) CHECK(l.pressure == doctest::Approx(0.9f));
}

// The rope

TEST_CASE("the tip only moves when the rope is taut, and then toward the hand") {
    for (double zoom : {0.5, 1.0, 2.0}) {
        const double rope = 30 / zoom;  // it is as long on the screen, however near the canvas is
        Trail trail({.motion_filtering = 0.5f, .zoom = zoom}, {0, 0, {}, 0, START});
        std::vector<Link> way;
        uint64_t at = START;
        auto go = [&](double x, double y) {
            trail.follow({x, y, {}, 0, at += 8 * MS}, way);
            return place(trail.tip());
        };
        CHECK(go(rope * 0.9, 0) == Point{0, 0});
        const Point drawn = go(rope * 2, 0);
        CHECK(length(minus(drawn, {rope, 0})) < 1e-6);
        CHECK(go(rope * 0.5, rope * 0.7) == drawn);  // back again, so it is slack
        Point tip = drawn;
        for (int i = 1; i <= 50; i++) {
            const Point was = tip, hand = {rope * 0.5 + i * rope * 0.05, rope * (0.7 + i * 0.04)};
            tip = go(hand.x, hand.y);
            CHECK(length(minus(hand, tip)) < rope + 1e-6);
            if (tip != was) CHECK(degrees(minus(tip, was), minus(hand, tip)) < 5);
        }
        CHECK(length(minus(tip, drawn)) > rope);
    }
}

TEST_CASE("expression keeps the corners that a rope cuts off") {
    const std::vector<Point> corners = {{0, 0}, {300, 0}, {300, 300}, {120, 0}, {20, 200}, {60, 200}};
    auto cut = [&](float expression, double hz) {
        const Line line = drawn({.motion_filtering = 1, .expression = expression}, mouse(hz, 2800, shaking(along(corners, 0.5))));
        double sum = 0;
        for (size_t i = 1; i + 1 < corners.size(); i++) sum += nearest(line.way, corners[i]);
        return sum / double(corners.size() - 2);
    };
    for (double hz : {125, 1000}) {
        const double none = cut(0, hz), half = cut(0.5f, hz), all = cut(1, hz);
        CHECK(none > 30);
        CHECK(half < none * 0.75);
        CHECK(all < 7);
    }
}

TEST_CASE("expression leaves a circle its size and round, and still takes the wobble out of a line") {
    auto circle = [](float expression) {
        const Line line = drawn({.motion_filtering = 1, .expression = expression}, mouse(1000, 2200, shaking(around(0.5))));
        return even(std::span(line.way).first(line.lifted).last(line.lifted / 2), 6);
    };
    auto radius = [](const std::vector<Point>& places) {
        double sum = 0;
        for (Point p : places) sum += length(p);
        return sum / double(places.size());
    };
    CHECK(radius(circle(0)) < RADIUS * 0.8);
    CHECK(radius(circle(1)) > RADIUS * 0.95);
    CHECK(sharpest(circle(0.7f)) < 12);  // a true one turns by 4 degrees there
    // Also after a corner, where the rope has to get straight again.
    const Touches hand = mouse(1000, 1900, shaking(along({{0, -150}, {0, 0}, {800, 0}}, 0.5)));
    CHECK(wobble(drawn(TIGHT, hand).way) < 0.4 * wobble(drawn({}, hand).way));
}

// The mean

TEST_CASE("stabilization goes by time and not by how often the hand reports") {
    const Goes goes = along({{0, 0}, {2000, 0}}, 1);
    for (float much : {0.2f, 1.0f})
        for (const Touches& all : {mouse(1000, 1200, goes), mouse(125, 1200, goes), pen(130, 1200, goes), pen(8000, 1200, goes)}) {
            const Line line = drawn({.stabilization = much}, all);
            // The mean of the last 0.6 s is 0.3 s old.
            CHECK(line.hands.back().x - line.tips.back().x == doctest::Approx(300 * much).epsilon(0.03));
        }
}

TEST_CASE("a hand that rests is reached") {
    const Touches all = mouse(1000, 900, shaking(around(0.4)));
    for (const Steady& how : KINDS) {
        if (how.motion_filtering > 0) continue;  // a rope is only as near as it is long
        Trail trail(how, all[0]);
        std::vector<Link> way;
        for (size_t i = 1; i < all.size(); i++) trail.follow(all[i], way);
        double before = apart(trail.tip(), trail.hand());
        while (trail.due() != NEVER) {
            trail.go_on(way);
            CHECK(apart(trail.tip(), trail.hand()) <= before + 1e-9);
            before = apart(trail.tip(), trail.hand());
        }
        CHECK(place(trail.tip()) == place(trail.hand()));
        CHECK(place(way.back()) == place(trail.hand()));
    }
}

TEST_CASE("after a long rest the first step of the hand is steadied like the others") {
    Trail trail(MEAN, {0, 0, {}, 0, START});
    std::vector<Link> way;
    trail.follow({100, 0, {}, 0, START + 5000 * MS}, way);
    CHECK(trail.tip().x < 5);
    CHECK(trail.hand().speed > 1);
}

// All of it

TEST_CASE("steadying takes the wobble out of a line, and the tip lags by a known time") {
    struct Want { Steady how; double part, lag; };  // how much of the wobble may be left, and by how many ms the tip is late
    for (double hz : {125, 1000}) {
        const Touches hand = mouse(hz, 1600, shaking(along({{0, 0}, {800, 0}}, 0.5)));
        const double before = wobble(drawn({}, hand).way);
        CHECK(before > 0.7);
        for (const Want& w : {Want{{.motion_filtering = 0.5f}, 0.5, 60}, Want{ROPE, 0.3, 120}, Want{{.stabilization = 0.2f}, 0.4, 60},
                              Want{{.stabilization = 0.5f}, 0.2, 150}, Want{MEAN, 0.2, 300}}) {
            const Line line = drawn(w.how, hand);
            CAPTURE(w.how.motion_filtering);
            CAPTURE(w.how.stabilization);
            CHECK(wobble(line.way) < before * w.part);
            CHECK(std::abs((line.hands.back().x - line.tips.back().x) / 0.5 - w.lag) < 15);
        }
    }
}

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

TEST_CASE("the end of a much steadied line is a curve that arrives as the hand did, and no hook") {
    for (const Steady& how : {ROPE, TIGHT, MEAN, Steady{.stabilization = 0.5f, .motion_filtering = 0.7f},
                              Steady{.motion_filtering = 1, .expression = 0.5f}}) {
        CAPTURE(how.motion_filtering);
        CAPTURE(how.stabilization);
        const Line line = drawn(how, mouse(1000, 1000, around(0.4)));
        const std::vector<Point> last = even(std::span(line.way).subspan(line.lifted - 10), 2);
        REQUIRE(last.size() > 20);
        CHECK(sharpest(last) < 15);
        const Point went = minus(around(0.4)(1000), around(0.4)(990)), arrives = minus(last.back(), last[last.size() - 4]);
        CHECK(degrees(went, arrives) < 25);
    }
    // A corner just before the end stays one with expression, and what comes after it does not sag.
    const Line foot = drawn(TIGHT, mouse(1000, 300, along({{0, 0}, {0, 110}, {40, 110}}, 0.5)));
    CHECK(nearest(foot.way, {0, 110}) < 6);
    for (const Link& l : foot.way) CHECK(l.y < 112);
}

TEST_CASE("with much steadying the line trails the hand, and with little it is shown up to it") {
    auto ahead = [](const Steady& how) { return Trail(how, {0, 0, {}, 0, START}).ahead(); };
    CHECK(ahead(PRESSURE) == 1);
    CHECK(ahead({.motion_filtering = 0.2f}) == 1);
    CHECK(ahead({.stabilization = 0.2f}) == 1);
    CHECK(ahead(ROPE) == 0);
    CHECK(ahead(MEAN) == 0);
    CHECK(ahead({.smooth = 0.2f, .stabilization = 0.2f, .motion_filtering = 0.2f}) == 0);
    CHECK(ahead({.stabilization = 0.35f}) == doctest::Approx(0.6));
    for (const Steady& how : KINDS)
        for (double part : {0.0, 0.3, 0.7, 1.0}) {
            Trail trail(how, {0, 0, {}, 0, START});
            std::vector<Link> way{trail.tip()};
            for (int i = 1; i < 60; i++) trail.follow({i * 4.0, 30 * std::sin(i * 0.2), {}, 0, START + i * 8 * MS}, way);
            const Point tip = place(trail.tip()), hand = place(trail.hand());
            trail.run_ahead(part, way);
            CHECK(length(minus(place(way.back()), plus(tip, times(minus(hand, tip), part)))) < 1e-6);
        }
}

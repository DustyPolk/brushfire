// Whether lines drawn by a shaky hand become the shapes they are meant to be, and what pulling does to those.
#include "doctest.h"
#include "paint/numbers.hpp"
#include "shaky.hpp"

using namespace shaky;

namespace {

// How far the places are at most from the outline of a shape.
double off_by(const std::vector<Point>& places, const Shape& s) {
    double most = 0;
    const auto line = s.outline();
    for (Point p : places) {
        double least = 1e9;
        for (size_t i = 1; i < line.size(); i++) {
            Point way = minus(line[i], line[i - 1]);
            double t = clamp(dot(minus(p, line[i - 1]), way) / std::max(dot(way, way), 1e-9), 0.0, 1.0);
            least = std::min(least, length(minus(p, plus(line[i - 1], times(way, t)))));
        }
        most = std::max(most, least);
    }
    return most;
}

// The math library may round the last digit up or down, as the one of Ubuntu does that is made for newer processors.
doctest::Approx about(double x) { return doctest::Approx(x).epsilon(1e-12); }

template <class T> T meant(const std::vector<Point>& path) {
    auto s = Shape::meant(path, 1);
    REQUIRE(s);
    REQUIRE(s->as<T>());
    return *s->as<T>();
}

}  // namespace

TEST_CASE("the reference shapes come out as in the old app (24.1)") {
    Straight line = meant<Straight>({{0, 0}, {50, 1}, {100, -1}, {200, 3}});
    CHECK(line == Straight{{{0, 0}, {200, 3}}, false});
    Formed box = meant<Formed>({{0, 0}, {100, 3}, {201, 0}, {203, 60}, {200, 121}, {90, 118}, {-2, 120}, {1, 60}, {2, 4}});
    CHECK(box.form == Form::Rectangle);
    CHECK(box.pose.mid.x == about(101.3930203923575));
    CHECK(box.pose.mid.y == about(60.44040508946282));
    CHECK(box.pose.w == about(100.74389564621517));
    CHECK(box.pose.h == about(58.480847447951206));
    CHECK(box.pose.turn == 0);
    Curve bow = meant<Curve>({{0, 0}, {40, 30}, {85, 48}, {130, 50}, {170, 35}, {200, 0}});
    REQUIRE(bow.places.size() == 4);
    CHECK(bow.places[0] == Point{0, 0});
    CHECK(bow.places[1].x == about(57.866907436672186));
    CHECK(bow.places[1].y == about(52.963851641386086));
    CHECK(bow.places[2].x == about(151.15385654322964));
    CHECK(bow.places[2].y == about(78.55173473880942));
    CHECK(bow.places[3] == Point{200, 0});
    Formed ring = meant<Formed>({{100, 0}, {71, 72}, {0, 101}, {-70, 70}, {-99, 0}, {-71, -70}, {1, -100}, {72, -71}, {101, -3}});
    CHECK(ring.form == Form::Ellipse);
    CHECK(ring.pose.mid.x == about(1.0863418511037366));
    CHECK(ring.pose.mid.y == about(0.07039814160764686));
    CHECK(ring.pose.w == about(95.34026053901637));
    CHECK(ring.pose.h == about(95.34026053901637));
}

TEST_CASE("the reference pose is pulled as in the old app (24.1)") {
    const Pose p{{100, 50}, 40, 20, 0.3};
    const Grip corner{GripKind::Edge, 0, 1, 1};
    Pose a = p.pulled(corner, p.at(40, 20), {170, 90}, false, Sides::Stop);
    CHECK(a.mid.x == about(112.10004137277004));
    CHECK(a.mid.y == about(61.58480165260272));
    CHECK(a.w == about(54.98315402184449));
    CHECK(a.h == about(27.491577010922246));
    Pose b = p.pulled(corner, p.at(40, 20), {170, 90}, true, Sides::Stop);
    CHECK(b.mid.x == about(118.84847228410128));
    CHECK(b.mid.y == about(54.53623097551715));
    CHECK(b.w == about(59.347181252623));
    CHECK(b.h == about(18.763522549365234));
    CHECK(p.pulled({GripKind::Turn}, {100, 20}, {140, 30}, true, Sides::Stop).turn == about(1.308996938995747));
}

TEST_CASE("a shaky circle is meant to be a circle, whether its ends meet or not") {
    for (auto [from, to] : {std::pair{0.0, 360.0}, {-90.0, 245.0}, {40.0, 425.0}, {200.0, -160.0}}) {
        Formed f = meant<Formed>(arc({500, 400}, 150, 138, from, to, 6));
        CHECK(f.form == Form::Ellipse);
        CHECK(f.pose.w == f.pose.h);
        CHECK(std::abs(f.pose.w - 144) < 7);
        CHECK(near(f.pose.mid, {500, 400}, 9));
    }
}

TEST_CASE("a long ellipse stays one, and keeps the way it lies") {
    auto drawn = arc({0, 0}, 200, 80, 10, 375, 4);
    Formed f = meant<Formed>(drawn);
    CHECK(f.form == Form::Ellipse);
    CHECK(f.pose.turn == 0);
    CHECK(std::abs(f.pose.w - 200) < 8);
    CHECK(std::abs(f.pose.h - 80) < 8);
    for (Point& p : drawn) p = rotate(p, 0.6);
    Pose other = meant<Formed>(drawn).pose;
    CHECK(std::abs(other.turn - 0.6) < 0.05);
    CHECK(other.w > other.h);
}

TEST_CASE("a shaky line is straight between where it began and where it ended") {
    auto drawn = by_hand({{100, 100}, {700, 260}}, 6);
    CHECK(meant<Straight>(drawn) == Straight{{drawn.front(), drawn.back()}, false});
    // One that goes there and halfway back is no line.
    auto back = by_hand({{100, 100}, {700, 100}, {400, 104}}, 1);
    CHECK_FALSE(Shape::meant(back, 1) == Shape::line(back.front(), back.back(), false));
}

TEST_CASE("an arc and an s stay curves, but lose the shaking") {
    std::vector<Point> snake;
    for (size_t i = 0; i < 150; i++) snake.push_back(missed({double(i) * 4, 90 * std::sin(double(i) * 0.042)}, i, 5));
    for (const auto& drawn : {arc({0, 0}, 300, 300, 200, 320, 5), snake}) {
        Shape s{meant<Curve>(drawn)};
        const auto& places = s.as<Curve>()->places;
        CHECK(places.size() <= 10);
        CHECK(places[0] == drawn[0]);
        CHECK(off_by(drawn, s) < 14);
        // It never turns by much from one place to the next.
        const auto line = s.outline();
        double most = 0;
        for (size_t i = 2; i < line.size(); i++) {
            Point a = minus(line[i - 1], line[i - 2]), b = minus(line[i], line[i - 1]);
            most = std::max(most, std::abs(std::atan2(cross(a, b), dot(a, b))));
        }
        CHECK(most < 0.12);
    }
}

TEST_CASE("rectangles, triangles and zigzags get straight sides and sharp corners") {
    Formed f = meant<Formed>(by_hand({{100, 100}, {500, 108}, {494, 300}, {96, 296}, {103, 104}}, 4));
    CHECK(f.form == Form::Rectangle);
    CHECK(f.pose.turn == 0);
    CHECK(std::abs(f.pose.w - 200) < 8);
    CHECK(std::abs(f.pose.h - 96) < 8);
    CHECK(near(f.pose.mid, {298, 202}, 8));

    const std::vector<Point> peak = {{300, 100}, {520, 420}, {80, 380}, {300, 100}};
    Straight three = meant<Straight>(by_hand(peak, 4));
    CHECK(three.closed);
    REQUIRE(three.corners.size() == 3);
    for (Point p : peak) CHECK((near(three.corners[0], p, 12) || near(three.corners[1], p, 12) || near(three.corners[2], p, 12)));

    const std::vector<Point> zigzag = {{0, 0}, {150, 200}, {300, 0}, {450, 200}};
    Straight turns = meant<Straight>(by_hand(zigzag, 4));
    CHECK(!turns.closed);
    REQUIRE(turns.corners.size() == 4);
    for (size_t i = 0; i < 4; i++) CHECK(near(turns.corners[i], zigzag[i], 12));
}

TEST_CASE("a closed line that is no ellipse becomes a smooth loop") {
    std::vector<Point> bean;
    for (size_t i = 0; i <= 200; i++) {
        double a = double(i) / 200 * 2 * std::numbers::pi, r = 150 + 60 * std::cos(3 * a);
        bean.push_back(missed({r * std::cos(a), r * std::sin(a)}, i, 3));
    }
    Shape s{meant<Curve>(bean)};
    const auto line = s.outline();
    CHECK(line.front() == line.back());
    CHECK(off_by(bean, s) < 20);
    // A loop has one handle less than it has ends of pieces, and its first place moves both ends.
    const auto& places = s.as<Curve>()->places;
    CHECK(s.grips(1, 0).size() == places.size() / 3 + 1);
    Shape moved = s.pulled({GripKind::Node, 0}, places[0], plus(places[0], {30, 0}), false);
    CHECK(moved.as<Curve>()->is_loop());
    CHECK(moved.as<Curve>()->places[0] == plus(places[0], {30, 0}));
}

TEST_CASE("a dot is meant to be nothing, however close one looks") {
    CHECK(!Shape::meant({{5, 5}, {5, 5}}, 1));
    CHECK(!Shape::meant({{5, 5}, {9, 7}}, 1));
    CHECK(Shape::meant({{5, 5}, {9, 7}}, 0.1));
    CHECK(!Shape::meant({}, 1));
    CHECK(!Shape::meant({{5, 5}}, 0));
}

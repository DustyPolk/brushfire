// Shapes on the canvas while they can still be changed, and what undoing makes of them.
#include "doctest.h"
#include "hands.hpp"
#include "recipes.hpp"
#include "shaky.hpp"

using namespace hands;
using recipes::held;
using shaky::arc;
using shaky::near;

namespace {

// Draws most of a circle by hand, and lets go.
void draw_circle(Drawing& d, Brush brush) { draw(d, brush, BLACK, 0.8f, arc({300, 300}, 120, 112, -80, 270, 5)); }

Shape square(double x, double y, double side) { return Shape::formed(Form::Rectangle, {x, y}, {x + side, y + side}, false); }

// Pulls the shape in three steps, with a picture after each, and lets go.
void tug(Drawing& d, Grip g, Point from, Point to) {
    for (int k = 1; k <= 3; k++) {
        d.pull(g, from, plus(from, times(minus(to, from), k / 3.0)), false);
        d.tick(0);
    }
    d.lift();
}

Pose pose_of(const Shape& s) {
    REQUIRE(s.as<Formed>());
    return s.as<Formed>()->pose;
}

constexpr Grip WHOLE{GripKind::Whole};
constexpr Grip edge(double x, double y) { return {GripKind::Edge, 0, x, y}; }

}  // namespace

TEST_CASE("some shapes come out bit for bit as before") {
    const Brush ink{basic(Tool::Ink), 6, 1, 0};
    auto print = [&](Shape s) {
        Drawing d;
        d.begin_shape(std::move(s), ink, 0, 1);
        d.settle();
        return print_of(d.layer().sheet);
    };
    CHECK(print(Shape::formed(Form::Ellipse, {50, 50}, {250, 150}, false)) == Print{1787576346459729901u, 1, 755856, {46, 46, 254, 154}});
    CHECK(print({Curve{{{40, 60}, {90, 10}, {160, 240}, {230, 120}}}}) == Print{817400911241375725u, 1, 391562, {36, 49, 234, 159}});
    CHECK(print(Shape::formed(Form::Rectangle, {50, 50}, {450, 350}, false)) == Print{16785292833055674561u, 4, 2191822, {46, 46, 454, 354}});
}

TEST_CASE("a line that was made perfect comes back by undoing, pixel by pixel") {
    for (Brush b : FRESH) {
        CAPTURE(b.make->name);
        Drawing d;
        // Something to rub out, and something below that must not change.
        draw(d, with(INK, 200), RED, 1.0f, {{200, 300}, {400, 300}});
        const uint64_t bare = hash_of(d);
        draw_circle(d, with(b, 14));
        const uint64_t by_hand = hash_of(d), state = d.history().state();
        CHECK(d.perfect());
        d.tick(0);
        const uint64_t shape = hash_of(d);
        CHECK(shape != by_hand);
        CHECK(d.has_shape());
        CHECK(d.can_undo());
        CHECK(!d.can_redo());
        CHECK(d.undo());
        CHECK(hash_of(d) == by_hand);
        CHECK(d.history().state() == state);
        CHECK(!d.has_shape());
        CHECK(d.redo());
        CHECK(hash_of(d) == shape);
        CHECK(d.undo());
        CHECK(d.undo());
        CHECK(hash_of(d) == bare);
        CHECK(d.redo());
        CHECK(hash_of(d) == by_hand);
        // It can be made perfect again.
        CHECK(d.perfect());
        d.settle();
        CHECK(hash_of(d) == shape);
    }
}

TEST_CASE("a perfect circle is as wide and as thick everywhere") {
    Drawing d;
    draw_circle(d, INK);
    CHECK(d.perfect());
    d.settle();
    REQUIRE(d.layer().sheet.bounds());
    const Area b = *d.layer().sheet.bounds();
    CHECK(std::abs((b.x1 - b.x0) - (b.y1 - b.y0)) <= 1);
    const int64_t x = (b.x0 + b.x1) / 2, y = (b.y0 + b.y1) / 2;
    const int up = thickness(d, x, b.y0 - 2, y), low = thickness(d, x, y, b.y1 + 2);
    CHECK(std::abs(up - low) <= 1);
    CHECK(up >= 6);
    CHECK(up <= 10);
}

TEST_CASE("a line has thin ends with a brush that tapers, and a closed shape has none") {
    Recipe even, second;
    second.spacing = 0.1f;
    even.second = std::make_shared<const Recipe>(second), even.second_cut = Cut::Multiply;
    Recipe tapers = even;
    second.taper_start = 2, second.taper_opacity = 1;
    tapers.taper_start = 1, tapers.taper_end = 3, tapers.taper_opacity = 0.5f, tapers.second = std::make_shared<const Recipe>(second);
    auto drawn = [](const Recipe& r, const Shape& s) {
        Drawing d;
        d.begin_shape(s, held(r, 20), BLACK, 1);
        d.settle();
        return hash_of(d);
    };
    CHECK(drawn(tapers, Shape::line({50, 50}, {350, 100}, false)) != drawn(even, Shape::line({50, 50}, {350, 100}, false)));
    for (Form form : {Form::Rectangle, Form::Ellipse, Form::Triangle}) {
        const Shape shape = Shape::formed(form, {50, 50}, {350, 250}, false);
        CHECK(drawn(tapers, shape) == drawn(even, shape));
    }
    // It is the same with a ring that was drawn by hand.
    auto made_perfect = [](const Recipe& r) {
        Drawing d;
        draw_circle(d, held(r, 20));
        CHECK(d.perfect());
        d.settle();
        return hash_of(d);
    };
    CHECK(made_perfect(tapers) == made_perfect(even));
}

TEST_CASE("what comes by chance is another for each shape, and stays the same while one is changed") {
    Recipe r;
    r.lateral_jitter = r.size_jitter = r.stroke_lightness = 0.5f;
    Drawing d;
    auto drawn = [&](uint64_t at_ns) {
        d.begin_shape(square(100, 100, 200), held(r, 20), RED, 1, at_ns);
        d.tick(0);
        return hash_of(d);
    };
    const uint64_t first = drawn(1'000'000'000);
    d.reshape(square(400, 100, 300));
    d.tick(0);
    CHECK(hash_of(d) != first);
    d.reshape(square(100, 100, 200));
    d.tick(0);
    CHECK(hash_of(d) == first);
    // It is taken back, and drawn again a second later.
    CHECK(d.undo());
    CHECK(drawn(2'000'000'000) != first);
}

TEST_CASE("a stroke that has got its color by chance keeps it when it is made perfect") {
    Recipe r;
    r.stroke_hue = r.stroke_lightness = 0.5f;
    Drawing d;
    draw_circle(d, held(r, 20));
    auto color = [&] {
        for (const Key k : d.layer().sheet.sorted_keys())
            for (const uint32_t p : d.layer().sheet.tile(0, k)->pixels)
                if (p >> 24 == 255) return p;
        return 0u;
    };
    const uint32_t by_hand = color();
    CHECK(by_hand != 0);
    CHECK(d.perfect());
    d.tick(0);
    CHECK(color() == by_hand);
}

TEST_CASE("a shape leaves nothing behind where it is pulled away from") {
    Drawing d;
    draw(d, INK, RED, 1.0f, {{0, 50}, {900, 60}});
    const uint64_t bare = hash_of(d);
    const size_t tiles = d.layer().sheet.count();
    d.begin_shape(square(20, 20, 200), MARKER, BLACK, 1);
    d.tick(0);
    const uint64_t there = hash_of(d);
    tug(d, WHOLE, {0, 0}, {3000, 2000});
    CHECK(alpha(d, 3020, 2100) > 0);
    CHECK(alpha(d, 20, 150) == 0);
    tug(d, WHOLE, {3000, 2000}, {0, 0});
    CHECK(hash_of(d) == there);
    // Each time the hand let go was a change of its own, and then there is the shape itself.
    CHECK(d.undo());
    d.tick(0);
    CHECK(alpha(d, 3020, 2100) > 0);
    CHECK(d.can_redo());
    CHECK(d.undo());
    d.tick(0);
    CHECK(hash_of(d) == there);
    CHECK(d.redo());
    CHECK(d.redo());
    CHECK(!d.redo());
    d.tick(0);
    CHECK(hash_of(d) == there);
    d.settle();
    CHECK(hash_of(d) == there);
    CHECK(!d.has_shape());
    CHECK(d.undo());
    CHECK(hash_of(d) == bare);
    CHECK(d.layer().sheet.count() == tiles);
}

TEST_CASE("a shape that rubs out only does so where it is in the end") {
    Drawing d;
    draw(d, with(INK, 300), RED, 1.0f, {{100, 300}, {800, 300}});
    const uint64_t bare = hash_of(d);
    d.begin_shape(square(200, 250, 100), FRESH[size_t(Tool::Eraser)], BLACK, 1);
    d.tick(0);
    CHECK(alpha(d, 250, 250) == 0);
    tug(d, WHOLE, {0, 0}, {400, 0});
    d.settle();
    CHECK(alpha(d, 250, 250) == 255);
    CHECK(alpha(d, 650, 250) == 0);
    CHECK(d.undo());
    CHECK(hash_of(d) == bare);
}

TEST_CASE("whatever is done to the layers, the shape stays on its own") {
    Drawing d;
    d.begin_shape(square(20, 20, 100), INK, BLACK, 1);
    d.add_layer();
    CHECK(!d.has_shape());
    CHECK((d.layers()[0].sheet.pixel(20, 60) >> 24) == 255);
    CHECK(d.layers()[1].sheet.count() == 0);
    d.begin_shape(square(20, 20, 100), INK, RED, 1);
    d.fade_layer(0.5f);
    d.fade_layer(0.4f);
    d.lift();
    CHECK(!d.has_shape());
    CHECK(d.layers()[1].sheet.pixel(20, 60) == 0xff0000ff);
    // The opacity, the shape, the layer and the other shape.
    for (int i = 0; i < 4; i++) CHECK(d.undo());
    CHECK(!d.can_undo());
    CHECK(d.layers().size() == 1);
    CHECK(d.layer().sheet.count() == 0);
}

TEST_CASE("only the last line can be made perfect, and only on its own layer") {
    Drawing d;
    CHECK(!d.perfect());
    draw(d, INK, BLACK, 1.0f, {{100, 100}});
    CHECK(!d.perfect());
    draw_circle(d, INK);
    const uint64_t below = d.layer().id;
    d.add_layer();
    CHECK(!d.perfect());
    CHECK(d.undo());
    CHECK(d.layer().id == below);
    CHECK(d.perfect());
}

TEST_CASE("a circle keeps its proportions by its corners, and is stretched by its sides") {
    const Shape ring = Shape::formed(Form::Ellipse, {0, 0}, {100, 100}, true);
    Pose big = pose_of(ring.pulled(edge(1, 1), {100, 100}, {180, 140}, false));
    CHECK(std::abs(big.w - big.h) < 0.001);
    CHECK(std::abs(big.w - 80) < 0.001);
    CHECK(near(big.at(-big.w, -big.h), {0, 0}, 0.001));  // the opposite corner stays
    Pose free = pose_of(ring.pulled(edge(1, 1), {100, 100}, {180, 140}, true));
    CHECK(free.w == 90);
    CHECK(free.h == 70);
    Pose wide = pose_of(ring.pulled(edge(-1, 0), {0, 50}, {-60, 90}, false));
    CHECK(wide.w == 80);
    CHECK(wide.h == 50);
    CHECK(near(wide.mid, {20, 50}, 0.001));
}

TEST_CASE("a turned form is pulled along its own sides") {
    const double quarter = std::numbers::pi / 2;
    const Shape turned{Formed{Form::Rectangle, {{0, 0}, 100, 40, quarter}}};
    // Its right side points down now.
    Pose p = pose_of(turned.pulled(edge(1, 0), {0, 100}, {30, 150}, false));
    CHECK(std::abs(p.w - 125) < 0.001);
    CHECK(std::abs(p.h - 40) < 0.001);
    CHECK(near(p.mid, {0, 25}, 0.001));
    // 30 degrees, and in steps.
    Pose more = pose_of(turned.pulled({GripKind::Turn}, {100, 0}, {100, 58}, true));
    CHECK(std::abs(more.turn - quarter - std::numbers::pi / 6) < 0.001);
}

TEST_CASE("the middle of a line bends it, and a curve can be made straight again") {
    const Shape line = Shape::line({0, 0}, {300, 0}, false);
    const Shape bow = line.pulled({GripKind::Bend}, {150, 0}, {150, 80}, false);
    const auto grips = bow.grips(1, 0);
    REQUIRE(grips.size() == 4);
    CHECK(grips[2].grip.kind == GripKind::Bend);
    CHECK(near(grips[2].at, {150, 80}, 0.001));
    CHECK(bow.regular() == line);
}

TEST_CASE("being more regular makes squares, circles and lines that go in steps") {
    Pose p = pose_of(Shape::formed(Form::Rectangle, {0, 0}, {90, 40}, false).regular());
    CHECK(p.w == p.h);
    CHECK(std::abs(p.w - 30) < 0.001);
    const Shape flat = Shape::line({0, 0}, {300, 12}, false).regular();
    REQUIRE(flat.as<Straight>());
    const auto& c = flat.as<Straight>()->corners;
    CHECK(std::abs(c[0].y - c[1].y) < 0.001);
    CHECK(std::abs(c[0].y - 6) < 0.001);
    const Shape even = Shape{Straight{{{0, 0}, {90, 10}, {30, 80}}, true}}.regular();
    REQUIRE(even.as<Straight>());
    const auto& three = even.as<Straight>()->corners;
    const double side = length(minus(three[0], three[1]));
    CHECK(even.as<Straight>()->closed);
    CHECK(std::abs(length(minus(three[1], three[2])) - side) < 0.001);
    CHECK(std::abs(length(minus(three[2], three[0])) - side) < 0.001);
}

TEST_CASE("a line cannot be made perfect any more once the way back to before it is gone") {
    std::vector<Layer> all(2);
    for (int32_t i = 0; i < 1100; i++) all[1].sheet.exchange({100 + i, 100}, Pixels(AREA, 0xff0000ffu));
    Drawing d(std::move(all), 0);
    draw(d, {basic(Tool::Ink), 10, 1, 0}, 0, 1.0f, {{0, 0}, {100, 33}, {200, 66}, {300, 100}});
    const uint64_t before = hash_of(d);
    d.delete_layer(d.layers()[1].id);  // so big that nothing before it is kept
    d.undo();
    REQUIRE(!d.can_undo());
    CHECK(!d.perfect());
    CHECK(hash_of(d) == before);
}

TEST_CASE("a line that goes straight out and back again does not become an endless ellipse") {
    // A mouse keeps to its row, or to its column.
    for (bool upright : {false, true}) for (int row = 1; row < 200; row += 7) for (int apart : {0, 1}) {
        Drawing d;
        std::vector<Point> places;
        auto go = [&](double along, double across) { places.push_back(upright ? Point{across, along} : Point{along, across}); };
        for (int i = 0; i <= 200; i += 10) go(100 + i, row);
        for (int i = 200; i >= 0; i -= 10) go(100 + i, row + apart);
        draw(d, INK, BLACK, {}, places);
        if (!d.perfect()) continue;
        if (const auto box = d.frame(1)) CHECK(length(minus((*box)[2], (*box)[0])) < 500);
    }
}

TEST_CASE("a shape that blends carries paint onto empty tiles, however it is dragged there") {
    const Brush BLEND{basic(Tool::Blend), 40, 1, 0, 0.5f, 1};
    const Shape near_one = Shape::line({150, 128}, {180, 128}, false), far_one = Shape::line({150, 128}, {600, 128}, false);
    Drawing dragged, at_once;
    for (Drawing* d : {&dragged, &at_once}) draw(*d, with(FULL, 60), RED, 1.0f, {{100, 128}, {200, 128}});
    dragged.begin_shape(near_one, BLEND, 0, 1);
    dragged.tick(1);
    dragged.reshape(far_one);
    dragged.tick(2);
    at_once.begin_shape(far_one, BLEND, 0, 1);
    for (Drawing* d : {&dragged, &at_once}) d->settle();
    CHECK(alpha(at_once, 300, 128) == 255);
    CHECK(hash_of(dragged) == hash_of(at_once));
}

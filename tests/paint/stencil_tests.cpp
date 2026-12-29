// The area that was selected: what is in it, and that paint stays in there.
#include <cmath>
#include <ctime>
#include <numbers>

#include "doctest.h"
#include "hands.hpp"
#include "paint/stencil.hpp"

using namespace hands;
using Much = Stencil::Much;

namespace {

std::vector<Point> boxy(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }

std::vector<Point> round(Point mid, double r) {
    std::vector<Point> out;
    for (int i = 0; i < 400; i++) out.push_back(plus(mid, rotate({r, 0}, i * std::numbers::pi / 200)));
    return out;
}

Stencil area_of(std::vector<Point> around) {
    Stencil s;
    s.join(std::move(around), Joins::New);
    return s;
}

// How much of a pixel is inside, from 0 to 255.
uint32_t in(const Stencil& s, int64_t x, int64_t y, int level = 0) {
    const auto& p = s.part(level, {int32_t(x >> 8), int32_t(y >> 8)});
    if (p.much != Much::Some) return p.much == Much::All ? 255 : 0;
    return 255 - (p.pixels[size_t((y & 255) * SIDE + (x & 255))] >> 24);
}

// All that is inside, in pixels of the level.
double size_of(const Stencil& s, Area box, int level = 0) {
    double sum = 0;
    for (int64_t y = box.y0; y < box.y1; y++)
        for (int64_t x = box.x0; x < box.x1; x++) sum += in(s, x, y, level) / 255.0;
    return sum;
}

}  // namespace

TEST_CASE("an area holds what the line goes around, and half of a pixel where it goes through one") {
    const Stencil s = area_of(boxy(10.5, 20, 300, 290.25));
    CHECK(in(s, 9, 100) == 0);
    CHECK(in(s, 10, 100) == 128);
    CHECK(in(s, 11, 100) == 255);
    CHECK(in(s, 299, 100) == 255);
    CHECK(in(s, 300, 100) == 0);
    CHECK(in(s, 100, 19) == 0);
    CHECK(in(s, 100, 20) == 255);
    CHECK(in(s, 100, 289) == 255);
    CHECK(in(s, 100, 290) == 64);
    CHECK(s.bounds() == Area{10, 20, 300, 291});
    CHECK(s.has(200, 200));
    CHECK(!s.has(200, 291));
}

TEST_CASE("a round area is as big as it should be, wherever it is and from however far away") {
    const double r = 330;
    for (Point mid : {Point{0, 0}, Point{100.3, -70.8}, Point{100'000.5, -80'000.25}}) {
        const Stencil s = area_of(round(mid, r));
        for (int level : {0, 1, 3}) {
            const double small = 1.0 / (1 << level), x = mid.x * small, y = mid.y * small, reach = r * small + 3;
            const Area box{int64_t(std::floor(x - reach)), int64_t(std::floor(y - reach)), int64_t(std::ceil(x + reach)), int64_t(std::ceil(y + reach))};
            CHECK(size_of(s, box, level) == doctest::Approx(std::numbers::pi * r * r * small * small).epsilon(0.002));
        }
    }
}

TEST_CASE("a large area is only worked out where somebody looks, and all or nothing takes no room") {
    const Stencil s = area_of(boxy(-1e7, -1e7, 1e7, 1e7));
    CHECK(!s.is_empty());
    CHECK(s.part(0, {5, -7}).much == Much::All);
    CHECK(s.part(0, {5, -7}).pixels.empty());
    CHECK(s.part(0, {50'000, 0}).much == Much::None);
    CHECK(s.part(0, {39'062, 0}).much == Much::Some);  // the edge is in here
}

TEST_CASE("areas are added, taken away and turned inside out") {
    Stencil s = area_of(boxy(0, 0, 100, 100));
    s.join(boxy(50, 50, 200, 80), Joins::Add);
    CHECK(size_of(s, {-5, -5, 300, 200}) == 100 * 100 + 100 * 30);
    s.join(boxy(20, 20, 60, 60), Joins::Take);
    CHECK(size_of(s, {-5, -5, 300, 200}) == 100 * 100 + 100 * 30 - 40 * 40);
    CHECK(in(s, 40, 40) == 0);
    CHECK(in(s, 150, 60) == 255);
    const Area box{-64, -5, 256, 200};
    const Bits marks = s.marks(box);
    int unlike = 0;
    for (int64_t y = box.y0; y < box.y1; y++)
        for (int64_t x = box.x0; x < box.x1; x++) unlike += marks.has(size_t(x - box.x0), size_t(y - box.y0)) != s.has(x, y);
    CHECK(unlike == 0);
    s.invert();
    CHECK(!s.bounds());
    CHECK(in(s, 40, 40) == 255);
    CHECK(in(s, 150, 60) == 0);
    CHECK(s.part(0, {900, -900}).much == Much::All);
    // Another one takes the place of all of that.
    s.join(boxy(0, 0, 10, 10), Joins::New);
    CHECK(size_of(s, {-5, -5, 300, 200}) == 100);
    s.join(boxy(-1, -1, 11, 11), Joins::Take);
    CHECK(s.is_empty());
}

TEST_CASE("where an area is selected, every brush only paints in there") {
    for (const Brush& fresh : FRESH) {
        CAPTURE(name_of(fresh.tool));
        Drawing d;
        stripe(d, with(FULL, 120), RED, 40, 700, 100);
        d.add_layer();
        for (double x : {100.0, 200.0, 300.0, 400.0, 500.0}) stripe(d, with(FULL, 50), 0x20c020, x, x + 30, 100);
        d.merge_down();
        const Drawing& was = d;
        std::vector<uint32_t> before;
        for (int64_t y = 0; y < 256; y++)
            for (int64_t x = 0; x < 800; x++) before.push_back(was.pixel(x, y));
        const uint64_t hash = hash_of(d);
        d.select(round({330, 100}, 90.3), Joins::New);
        Brush b = fresh;
        b.size = 60, b.opacity = 1;
        stripe(d, b, 0xff0000, 60, 720, 100);
        int beside = 0, inside_it = 0;
        for (int64_t y = 0; y < 256; y++)
            for (int64_t x = 0; x < 800; x++) {
                const bool other = d.pixel(x, y) != before[size_t(y * 800 + x)];
                if (std::hypot(double(x) + 0.5 - 330, double(y) + 0.5 - 100) > 92) beside += other;
                else inside_it += other;
            }
        CHECK(beside == 0);
        CHECK(inside_it > 2000);
        CHECK(d.undo());
        CHECK(hash_of(d) == hash);
        CHECK(d.area());
    }
}

TEST_CASE("the edge of what is painted in an area is as soft as that of the area") {
    Drawing d;
    d.select(boxy(50.5, 0, 400, 300), Joins::New);
    stripe(d, with(FULL, 80), RED, 0, 450, 100);
    CHECK(alpha(d, 49, 100) == 0);
    CHECK(alpha(d, 50, 100) == 128);
    CHECK(alpha(d, 51, 100) == 255);
    CHECK(alpha(d, 399, 100) == 255);
    CHECK(alpha(d, 400, 100) == 0);
    // It goes for any layer, and until it is dropped.
    d.add_layer();
    stripe(d, with(FULL, 80), 0x00ff00, 0, 450, 100);
    CHECK(d.layer().sheet.pixel(20, 100) == 0);
    CHECK(d.layer().sheet.pixel(100, 100) == 0xff00ff00);
    d.drop_area();
    stripe(d, with(FULL, 80), 0x00ff00, 0, 450, 100);
    CHECK(d.layer().sheet.pixel(20, 100) == 0xff00ff00);
}

TEST_CASE("a stroke beside the area is no step, and leaves no tiles") {
    Drawing d;
    d.select(boxy(600, 600, 700, 700), Joins::New);
    const uint64_t state = d.history().state();
    for (const Brush& b : FRESH) draw(d, with(b, 30), RED, 1.0f, {{20, 20}, {300, 80}, {400, 700}});
    CHECK(d.history().state() == state);
    CHECK(d.layer().sheet.count() == 0);
    // Nor is one that only comes by it on the same tile.
    draw(d, with(INK, 10), RED, 1.0f, {{520, 520}, {580, 520}});
    CHECK(d.history().state() == state);
    CHECK(d.layer().sheet.count() == 0);
}

TEST_CASE("shapes and locked layers keep to the area too") {
    Drawing d;
    stripe(d, with(FULL, 80), RED, 100, 300, 100);
    d.toggle_lock(d.layer().id);
    d.select(boxy(0, 0, 200, 300), Joins::New);
    d.begin_shape(Shape::line({0, 100}, {500, 100}, false), with(FULL, 20), 0xff0000, 1);
    d.tick(0);
    d.settle();
    CHECK(d.pixel(150, 100) == 0xffff0000);
    CHECK(d.pixel(250, 100) == 0xff0000ff);
    CHECK(d.pixel(30, 100) == 0);
    CHECK(d.pixel(400, 100) == 0);
}

TEST_CASE("an area is filled up to its edge, also where nothing is drawn") {
    Drawing d;
    const Area sight{0, 0, 1000, 800};
    CHECK(d.fill(150, 150, RED, sight) == Filled::Open);
    d.select(boxy(100, 100, 400, 330), Joins::New);
    CHECK(d.fill(50, 50, RED, sight) == Filled::Beside);
    CHECK(d.fill(150, 150, RED, sight) == Filled::Done);
    int other = 0;
    for (int64_t y = 60; y < 360; y++)
        for (int64_t x = 60; x < 440; x++) other += d.pixel(x, y) != (x >= 100 && x < 400 && y >= 100 && y < 330 ? 0xff0000ffu : 0u);
    CHECK(other == 0);
    CHECK(d.fill(150, 150, RED, sight) == Filled::Same);
    CHECK(d.undo());
    CHECK(d.layer().sheet.count() == 0);
    // A round one has a soft edge, and a line through it still closes off one side of it.
    d.drop_area();
    stripe(d, with(INK, 12), BLACK, 100, 500, 300);
    d.select(round({300, 300}, 100.5), Joins::New);
    CHECK(d.fill(300, 250, RED, sight) == Filled::Done);
    CHECK(d.pixel(300, 220) == 0xff0000ff);
    CHECK(d.pixel(300, 380) == 0);
    CHECK(d.pixel(150, 250) == 0);
    int soft = 0;
    for (int64_t x = 190; x < 300; x++) soft += alpha(d, x, 230) > 0 && alpha(d, x, 230) < 255;
    CHECK(soft > 0);
    CHECK(soft < 4);
}

TEST_CASE("the area stays while its paint is only taken up, and goes with a piece that is moved") {
    Drawing d;
    stripe(d, with(FULL, 60), RED, 100, 300, 100);
    CHECK(take_up(d, boxy(0, 0, 200, 300)) == Picked::Done);
    d.settle();
    CHECK(d.area());
    CHECK(d.take_up() == Picked::Done);
    d.pull({GripKind::Whole}, {150, 100}, {150, 300}, false);
    CHECK(d.area());
    d.settle();
    CHECK(!d.area());
    CHECK(d.pixel(150, 300) == 0xff0000ff);
    CHECK(d.pixel(150, 100) == 0);
    // Undoing that it was taken up lets go of the area as well.
    CHECK(d.undo());
    CHECK(take_up(d, boxy(0, 0, 200, 300)) == Picked::Done);
    CHECK(d.undo());
    CHECK(!d.area());
    CHECK(d.pixel(150, 100) == 0xff0000ff);
    // Without what is in there, it is still selected.
    CHECK(take_up(d, boxy(0, 0, 200, 300)) == Picked::Done);
    d.delete_piece();
    CHECK(d.area());
    CHECK(d.pixel(150, 100) == 0);
    CHECK(d.pixel(250, 100) == 0xff0000ff);
}

TEST_CASE("an area from which all was taken away is empty, however large it was") {
    for (double wide : {900.0, 8000.0, 30'000.0}) for (double more : {1.0, 2.0, 8.0, 100.0}) {
        Stencil s = area_of(boxy(3, 3, wide, wide * 0.6));
        CHECK(!s.is_empty());
        s.join(boxy(3 - more, 3 - more, wide + more, wide * 0.6 + more), Joins::Take);
        CHECK(s.is_empty());
        s.join(boxy(wide / 2, 5, wide / 2 + 3, 8), Joins::Add);  // a few pixels somewhere in there
        CHECK(!s.is_empty());
    }
    // Something thin is left all around, or on one side.
    Stencil rim = area_of(boxy(0, 0, 20'000, 20'000));
    rim.join(boxy(1, 1, 19'999, 19'999), Joins::Take);
    CHECK(!rim.is_empty());
    rim.join(boxy(-1, -1, 19'999, 20'001), Joins::Take);
    CHECK(!rim.is_empty());
}

TEST_CASE("a line across all of a large area does not make it slow to find out that there is something in it") {
    // Along the bottom and up the right side, with the hand let go at the top: the last line goes back all the way.
    std::vector<Point> around;
    for (double x = 0; x < 76'800; x += 200) around.push_back({x, 43'197});
    for (double y = 43'200; y > 0; y -= 200) around.push_back({76'797, y});
    auto took = [](auto f) {
        const std::clock_t start = std::clock();
        f();
        return std::clock() - start;
    };
    const Stencil s = area_of(around), other = area_of(around);
    const auto one = took([&] { CHECK(!s.is_empty()); });
    // It had to look at 35,000 tiles for that once, and now at a few. These are the ones along the bottom.
    const auto many = took([&] { for (int x = 0; x < 300; x++) CHECK(other.part(0, {x, 43'197 >> 8}).much == Much::Some); });
    INFO(one, " and ", many);
    CHECK(one < many);
}

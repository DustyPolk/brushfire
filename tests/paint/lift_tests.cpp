// Whether a piece of a layer comes out, goes along and gets set down as it was.
#include "doctest.h"
#include "hands.hpp"

using namespace hands;

namespace {

const Brush BRICK{basic(Tool::Marker), 60, 1, 0};
constexpr Grip WHOLE{GripKind::Whole}, TURN{GripKind::Turn}, CORNER{GripKind::Edge, 0, 1, 1};

// A red and a green line beside each other, and a soft blue one across both.
Drawing scene(double dx = 0, double dy = 0) {
    Drawing d;
    draw(d, BRICK, 0x0000ff, 1.0f, {{200 + dx, 200 + dy}, {200 + dx, 400 + dy}});
    draw(d, BRICK, 0x00ff00, 1.0f, {{400 + dx, 200 + dy}, {400 + dx, 400 + dy}});
    draw(d, {basic(Tool::Air), 50, 0.5f, 0, 0, 0.3f}, 0xff0000, 1.0f, {{150 + dx, 300 + dy}, {450 + dx, 300 + dy}});
    return d;
}

std::vector<Point> boxy(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }
const auto LEFT_ONE = boxy(100, 100, 300, 500);  // around the red line of the scene

// Pulls in some steps, with a picture after each, and lets go.
void haul(Drawing& d, Grip g, Point from, Point to, bool alter = false) {
    for (int k = 1; k <= 4; k++) {
        d.pull(g, from, plus(from, times(minus(to, from), k / 4.0)), alter);
        d.tick(0);
    }
    d.lift();
}

// The middle of the box around the piece.
Point middle_of(const Drawing& d) {
    const auto f = d.frame(1);
    REQUIRE(f);
    return times(plus((*f)[0], (*f)[2]), 0.5);
}

Area bounds_of(const Drawing& d) {
    REQUIRE(d.layer().sheet.bounds());
    return *d.layer().sheet.bounds();
}

}  // namespace

TEST_CASE("a turned piece comes out bit for bit as before") {
    Drawing d;
    d.begin_shape(Shape::formed(Form::Rectangle, {50, 50}, {450, 350}, false), {basic(Tool::Ink), 6, 1, 0}, 0, 1);
    CHECK(d.fill(200, 200, 0x2040ff, {0, 0, 500, 400}) == Filled::Done);
    CHECK(d.take_up() == Picked::Done);
    d.pull(TURN, {250, 0}, {400, 60}, true);
    d.settle();
    CHECK(print_of(d.layer().sheet) == Print{79106914015105523u, 7, 31696991, {-2, -52, 502, 452}});
}

TEST_CASE("taking up a piece and setting it down changes nothing") {
    Drawing d = scene();
    const uint64_t before = hash_of(d), state = d.history().state();
    const Mark mark = d.mark();
    CHECK(take_up(d, LEFT_ONE) == Picked::Done);
    CHECK(d.has_handles());
    CHECK(!d.has_shape());
    CHECK(d.holds({200, 300}, 1));
    CHECK(!d.holds({400, 300}, 1));
    d.tick(0);
    CHECK(d.mark() == mark);
    CHECK(hash_of(d) == before);
    d.settle();
    CHECK(!d.has_handles());
    CHECK(d.history().state() == state);
    CHECK(hash_of(d) == before);
    // Undoing after taking it up only puts it away.
    CHECK(d.take_up() == Picked::Done);
    CHECK(d.undo());
    CHECK(!d.has_handles());
    CHECK(hash_of(d) == before);
    CHECK(d.history().state() == state);
}

TEST_CASE("a piece goes by whole pixels, and leaves an empty place") {
    Drawing d = scene();
    const Pixels was = d.layer().sheet.copy_of({0, 1}).pixels;
    const uint64_t state = d.history().state();
    CHECK(take_up(d, LEFT_ONE) == Picked::Done);
    haul(d, WHOLE, {200, 300}, {173.3, 811.6});
    CHECK(d.pixel(200, 300) == 0);
    CHECK(alpha(d, 400, 300) == 255);
    d.settle();
    CHECK(d.history().state() == state + 1);
    int other = 0;
    for (int64_t y = 256; y < 512; y++)
        for (int64_t x = 0; x < 256; x++) other += d.pixel(x - 27, y + 512) != was[size_t((y - 256) * 256 + x)];
    CHECK(other == 0);
    CHECK(d.undo());
    CHECK(alpha(d, 200, 300) == 255);
    CHECK(d.pixel(173, 811) == 0);
    CHECK(d.layer().sheet.count() == 4);
}

TEST_CASE("there and back again is as before, and no step") {
    Drawing d = scene(-300, -271);
    const uint64_t before = hash_of(d), state = d.history().state();
    CHECK(take_up(d, boxy(-250, -100, 40, 60)) == Picked::Done);
    haul(d, WHOLE, {0, 0}, {700, 33});
    CHECK(hash_of(d) != before);
    haul(d, WHOLE, {700, 33}, {0, 0});
    CHECK(hash_of(d) == before);
    d.settle();
    CHECK(d.history().state() == state);
    CHECK(hash_of(d) == before);
}

TEST_CASE("each pull is taken back by itself, and all of them are one step in the end") {
    Drawing d = scene();
    std::vector<uint64_t> prints = {hash_of(d)};
    const uint64_t state = d.history().state();
    CHECK(take_up(d, LEFT_ONE) == Picked::Done);
    haul(d, WHOLE, {200, 300}, {320, 340});
    prints.push_back(hash_of(d));
    haul(d, CORNER, {300, 500}, {420, 700});
    prints.push_back(hash_of(d));
    haul(d, TURN, {320, 100}, {500, 200});
    prints.push_back(hash_of(d));
    for (size_t i = 0; i < 3; i++) {
        CHECK(d.undo());
        d.tick(0);
        CHECK(hash_of(d) == prints[2 - i]);
    }
    CHECK(d.has_handles());
    for (size_t i = 1; i < 4; i++) {
        CHECK(d.can_redo());
        CHECK(d.redo());
        d.tick(0);
        CHECK(hash_of(d) == prints[i]);
    }
    CHECK(!d.can_redo());
    CHECK(!d.redo());
    d.settle();
    CHECK(d.history().state() == state + 1);
    CHECK(hash_of(d) == prints[3]);
    CHECK(d.undo());
    CHECK(hash_of(d) == prints[0]);
    CHECK(d.history().state() == state);
    CHECK(d.redo());
    CHECK(hash_of(d) == prints[3]);
}

TEST_CASE("turning many times blurs no more than turning once") {
    Drawing d = scene(), e = scene();
    CHECK(d.take_up() == Picked::Done);
    CHECK(e.take_up() == Picked::Done);
    const Point mid = middle_of(d), hand{0, -250};
    for (int k = 0; k < 5; k++) haul(d, TURN, plus(mid, rotate(hand, STEP * k)), plus(mid, rotate(hand, STEP * (k + 1))));
    haul(e, TURN, plus(mid, hand), plus(mid, rotate(hand, STEP * 5)));
    uint32_t most = 0;
    for (int64_t y = 50; y < 550; y++)
        for (int64_t x = 50; x < 550; x++) most = std::max(most, apart(d.pixel(x, y), e.pixel(x, y)));
    CHECK(most <= 2);
    CHECK(d.pixel(int64_t(mid.x), int64_t(mid.y)) != 0);
}

TEST_CASE("a quarter turn puts every pixel in its place") {
    const double quarter = std::numbers::pi / 2;
    Drawing d;
    draw(d, BRICK, 0x0000ff, 1.0f, {{200, 200}, {330, 270}});
    draw(d, with(BRICK, 20), 0x00ff00, 1.0f, {{200, 200}, {230, 280}});
    CHECK(d.take_up() == Picked::Done);
    const Area b = bounds_of(d);
    const int64_t w = b.x1 - b.x0, h = b.y1 - b.y0;
    std::vector<uint32_t> was;
    for (int64_t i = 0; i < w * h; i++) was.push_back(d.pixel(b.x0 + i % w, b.y0 + i / w));
    const Point mid = middle_of(d);
    haul(d, TURN, plus(mid, {0, -200}), plus(mid, {200, 0}));
    uint32_t most = 0;
    // Its corners are on whole pixels then only if both sides are even, or both odd.
    if ((w + h) % 2 == 0) {
        const int64_t x1 = int64_t(std::round(mid.x + double(h) / 2)), y0 = int64_t(std::round(mid.y - double(w) / 2));
        for (int64_t i = 0; i < w * h; i++) most = std::max(most, apart(d.pixel(x1 - 1 - i / w, y0 + i % w), was[size_t(i)]));
    }
    CHECK(most <= 1);
    for (int k = 1; k < 4; k++) {
        const Point a = rotate({0, -200}, quarter * k);
        haul(d, TURN, plus(mid, a), plus(mid, rotate(a, quarter)));
    }
    for (int64_t i = 0; i < w * h; i++) most = std::max(most, apart(d.pixel(b.x0 + i % w, b.y0 + i / w), was[size_t(i)]));
    CHECK(most <= 1);
}

TEST_CASE("a piece gets bigger and smaller, and fine lines become an even grey") {
    Drawing d;
    // Lines that are 4 wide, 4 apart.
    for (double x = 102; x < 612; x += 8) draw(d, with(BRICK, 4), BLACK, 1.0f, {{x, 100}, {x, 600}});
    CHECK(d.take_up() == Picked::Done);
    const Area b = bounds_of(d);
    const Point a{double(b.x0), double(b.y0)}, c{double(b.x1), double(b.y1)};
    haul(d, CORNER, c, plus(a, times(minus(c, a), 0.1)));
    const Area small = bounds_of(d);
    CHECK(std::abs(small.x1 - small.x0 - (b.x1 - b.x0) / 10) <= 2);
    CHECK(small.x0 == b.x0);
    CHECK(small.y0 == b.y0);
    int uneven = 0;
    for (int64_t y = small.y0 + 4; y < small.y1 - 4; y++)
        for (int64_t x = small.x0 + 4; x < small.x1 - 4; x++) uneven += alpha(d, x, y) < 95 || alpha(d, x, y) > 165;
    CHECK(uneven == 0);
    // Back to twice its size, from the lines as they were.
    haul(d, CORNER, {double(small.x0) + (c.x - a.x) * 0.1, double(small.y0) + (c.y - a.y) * 0.1}, plus(a, times(minus(c, a), 2)));
    const Area big = bounds_of(d);
    CHECK(std::abs(big.x1 - big.x0 - 2 * (b.x1 - b.x0)) <= 2);
    // The first line is 8 wide now, and as black as ever.
    const int64_t first = b.x0 + 2 * (102 - b.x0);
    CHECK(alpha(d, first, 600) == 255);
    CHECK(alpha(d, first + 8, 600) == 0);
}

TEST_CASE("what is set down goes over what is there") {
    Drawing d = scene();
    CHECK(take_up(d, LEFT_ONE) == Picked::Done);
    haul(d, WHOLE, {200, 300}, {400, 300});
    CHECK(d.pixel(400, 220) == 0xff0000ff);
    CHECK(d.pixel(200, 220) == 0);
    haul(d, WHOLE, {400, 300}, {700, 300});
    // It took nothing along.
    CHECK(d.pixel(400, 220) == 0xff00ff00);
    CHECK(d.pixel(700, 220) == 0xff0000ff);
}

TEST_CASE("a piece can be taken away") {
    Drawing d = scene();
    const uint64_t before = hash_of(d), state = d.history().state();
    CHECK(take_up(d, LEFT_ONE) == Picked::Done);
    d.delete_piece();
    CHECK(!d.has_handles());
    CHECK(d.history().state() == state + 1);
    CHECK(d.pixel(200, 300) == 0);
    CHECK(alpha(d, 400, 300) == 255);
    CHECK(d.undo());
    CHECK(hash_of(d) == before);
    // Also after it was pulled somewhere, and all of the layer.
    d.drop_area();
    CHECK(d.take_up() == Picked::Done);
    haul(d, WHOLE, {0, 0}, {900, 0});
    d.delete_piece();
    CHECK(d.layer().sheet.count() == 0);
    CHECK(d.undo());
    CHECK(hash_of(d) == before);
    CHECK(d.history().state() == state);
}

TEST_CASE("a line around nothing takes up nothing") {
    Drawing d = scene();
    CHECK(take_up(d, boxy(600, 100, 800, 500)) == Picked::Nothing);
    CHECK(d.area());
    CHECK(!d.has_handles());
    d.select({{200, 200}, {210, 200}}, Joins::New);
    CHECK(!d.area());
    CHECK(Drawing().take_up() == Picked::Nothing);
    // Too much at once.
    draw(d, BRICK, BLACK, 1.0f, {{20'000, 20'000}, {20'010, 20'000}});
    CHECK(d.take_up() == Picked::Vast);
    CHECK(!d.has_handles());
}

TEST_CASE("a line that crosses itself has all inside that it goes around") {
    const Area a{-10, -10, 90, 30};
    const Bits b = inside(boxy(0, 0, 65, 20), a);
    int n = 0;
    for (size_t y = 0; y < 40; y++)
        for (size_t x = 0; x < 100; x++) n += b.has(x, y);
    CHECK(n == 65 * 20);
    CHECK(b.has(10, 10));
    CHECK(b.has(74, 29));
    CHECK(!b.has(75, 29));
    CHECK(!b.has(10, 9));
    // Twice around, as a hand that goes on past where it began.
    auto twice = boxy(0, 0, 65, 20);
    for (Point p : boxy(5, 5, 60, 15)) twice.push_back(p);
    twice.push_back({5, 5});
    CHECK(inside(twice, a).has(40, 20));
}

TEST_CASE("however a piece is turned and stretched, it is drawn from its own pixels") {
    // Every pixel of it is the same, so what is drawn is that, or less at the edges.
    constexpr uint32_t COLOR = 0xff408020;
    Piece p = Piece::blank(301, 187);
    for (size_t y = 0; y < p.h; y++)
        for (size_t x = 0; x < p.w; x++) p.at(x, y) = COLOR;
    Pixels to(AREA);
    int wrong = 0;
    // Its edges are inside of the tile, as that is where a row could go too far.
    for (int i = 0; i < 6000; i++) {
        const double k = i;
        const Pose pose{{128 + 90 * std::sin(k * 0.7), 128 + 90 * std::cos(k * 1.3)}, 15 + std::fmod(k * 7.3, 90), 15 + std::fmod(k * 3.1, 70), k * 0.0317};
        std::fill(to.begin(), to.end(), 0);
        const bool any = draw_piece(p, 0, 0, p.w, p.h, pose, i % 2 == 1, {0, 0}, to.data());
        wrong += !any || to[size_t(std::floor(pose.mid.y) * 256 + std::floor(pose.mid.x))] != COLOR;
    }
    CHECK(wrong == 0);
}

TEST_CASE("a big piece is only rough while the hand pulls at it") {
    Drawing d, e;
    for (double x : {100.0, 900.0, 1700.0})
        for (Drawing* one : {&d, &e}) draw(*one, BRICK, 0x2080ff, 1.0f, {{x, 100}, {1800 - x, 1100}});
    CHECK(d.take_up() == Picked::Done);
    CHECK(e.take_up() == Picked::Done);
    const Point from{900, -100}, to{1200, -80};
    d.pull(TURN, from, to, false);
    d.tick(0);
    const uint64_t rough = hash_of(d);
    d.lift();
    d.tick(0);
    CHECK(hash_of(d) != rough);
    // Also if it is set down before there is another picture.
    e.pull(TURN, from, to, false);
    e.tick(0);
    CHECK(hash_of(e) == rough);
    e.settle();
    CHECK(hash_of(e) == hash_of(d));
}

TEST_CASE("what is as far apart as can be is too much to take up") {
    std::vector<Layer> all(1);
    for (int32_t at : {INT32_MIN, 0, INT32_MAX}) all[0].sheet.exchange({at, at}, Pixels(AREA, 0xff000000u));
    Drawing d(std::move(all));
    CHECK(d.take_up() == Picked::Vast);
}

TEST_CASE("a piece stops growing before it is bigger than what could be taken up") {
    std::vector<Layer> all(1);
    all[0].sheet.exchange({0, 0}, Pixels(AREA, 0xff000000u));
    Drawing d(std::move(all));
    REQUIRE(d.take_up() == Picked::Done);
    d.pull(CORNER, {256, 256}, {2000, 2000}, false);
    d.pull(CORNER, {256, 256}, {100'000, 100'000}, false);
    d.tick(0);
    const Area most = bounds_of(d);
    CHECK(most.x1 > 1900);
    CHECK(double(most.x1 - most.x0) * double(most.y1 - most.y0) < 65e6);
    d.pull(CORNER, {256, 256}, {300, 300}, false);  // and gets smaller again
    d.tick(0);
    CHECK(bounds_of(d).x1 < 310);
}

TEST_CASE("asking for what was undone does nothing in the middle of a pull") {
    Drawing d = scene(), other = scene();
    for (Drawing* one : {&d, &other}) {
        REQUIRE(one->take_up() == Picked::Done);
        haul(*one, WHOLE, {200, 300}, {250, 300});
        one->undo();  // so there would be something
        one->pull(WHOLE, {200, 300}, {300, 300}, false);
        one->tick(0);
        if (one == &d) CHECK(!d.redo());
        one->pull(WHOLE, {200, 300}, {300, 300}, false);
        one->lift();
        one->settle();
    }
    CHECK(hash_of(d) == hash_of(other));
}

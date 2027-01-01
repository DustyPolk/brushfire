// Whether paint stays where the lines keep it.
#include "doctest.h"
#include "hands.hpp"

using namespace hands;

namespace {

using Corners = std::vector<Point>;
using Place = std::pair<int64_t, int64_t>;

const Brush LINER{basic(Tool::Ink), 6, 1, 0};
constexpr uint32_t GREEN = 0x00c000;
constexpr Area SIGHT{0, 0, 1000, 800};

constexpr uint32_t solid(uint32_t color) { return 0xff000000 | color; }

// Draws a line through some corners, straight from each to the next.
void trace(Drawing& d, Brush brush, uint32_t color, const Corners& corners) {
    for (size_t i = 1; i < corners.size(); i++) draw(d, brush, color, 1.0f, {corners[i - 1], corners[i]});
}

// A box from (100, 100) to (400, 300), with a gap of some pixels in the middle of its right side.
Drawing boxed(double gap, double dx = 0, double dy = 0) {
    Drawing d;
    // The ends of the lines are round, and as far out as half the pen is wide.
    const double half = gap > 0 ? 3 : 0, a = 200 - gap / 2 - half, b = 200 + gap / 2 + half;
    trace(d, LINER, BLACK, {{400 + dx, a + dy}, {400 + dx, 100 + dy}, {100 + dx, 100 + dy}, {100 + dx, 300 + dy}, {400 + dx, 300 + dy}, {400 + dx, b + dy}});
    return d;
}

bool all_solid(const Drawing& d, int64_t x0, int64_t x1, int64_t y) {
    for (int64_t x = x0; x < x1; x++)
        if (alpha(d, x, y) != 255) return false;
    return true;
}

}  // namespace

TEST_CASE("a filled shape comes out bit for bit as before") {
    Drawing d;
    d.begin_shape(Shape::formed(Form::Rectangle, {50, 50}, {450, 350}, false), LINER, 0, 1);
    CHECK(d.fill(200, 200, 0x2040ff, {0, 0, 500, 400}) == Filled::Done);
    CHECK(print_of(d.layer().sheet) == Print{4023725673877411813u, 4, 31703862, {46, 46, 454, 354}});
}

TEST_CASE("a closed box is filled into its corners, and nothing around it") {
    Drawing d = boxed(0);
    const uint64_t state = d.history().state();
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    CHECK(d.history().state() == state + 1);
    for (auto [x, y] : {Place{250, 200}, {104, 104}, {395, 104}, {104, 295}, {395, 295}, {104, 200}}) CHECK(d.pixel(x, y) == solid(GREEN));
    for (auto [x, y] : {Place{94, 200}, {250, 94}, {406, 200}, {250, 306}, {50, 50}}) CHECK(d.pixel(x, y) == 0);
    // The line is still there, and nothing of the paper shines through beside it.
    CHECK(d.pixel(100, 200) == solid(BLACK));
    CHECK(d.pixel(250, 300) == solid(BLACK));
    CHECK(all_solid(d, 100, 300, 200));
    CHECK(d.undo());
    CHECK(d.pixel(250, 200) == 0);
    CHECK(d.history().state() == state);
    CHECK(d.redo());
    CHECK(d.pixel(250, 200) == solid(GREEN));
    // Once more is no change.
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Same);
    CHECK(d.history().state() == state + 1);
}

TEST_CASE("small gaps are closed, and big ones are not") {
    for (double gap : {2.0, 6.0, 12.0, 15.0}) {
        Drawing d = boxed(gap);
        CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
        CHECK(d.pixel(104, 104) == solid(GREEN));
        CHECK(d.pixel(390, 200) == solid(GREEN));
        CHECK(d.pixel(415, 200) == 0);
        CHECK(d.pixel(500, 200) == 0);
    }
    Drawing d = boxed(30);
    const uint64_t state = d.history().state();
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Open);
    CHECK(d.history().state() == state);
    CHECK(d.pixel(250, 200) == 0);
}

TEST_CASE("sharp corners are filled to the end") {
    Drawing d;
    trace(d, with(LINER, 3), BLACK, {{100, 100}, {600, 160}, {100, 220}, {100, 100}});
    CHECK(d.fill(150, 160, GREEN, SIGHT) == Filled::Done);
    // The lines are 6 apart here, and the spot is 17 wide.
    CHECK(d.pixel(570, 160) == solid(GREEN));
    CHECK(all_solid(d, 105, 580, 160));
    CHECK(d.pixel(620, 160) == 0);
}

TEST_CASE("a place without an end is not filled") {
    Drawing d;
    CHECK(d.fill(10, 10, GREEN, SIGHT) == Filled::Open);
    trace(d, LINER, BLACK, {{100, 100}, {400, 100}, {400, 300}});
    const uint64_t state = d.history().state();
    // Beside the line, far away from it, and where nobody looks.
    for (auto [x, y] : {Place{300, 200}, {900, 700}, {90'000, -90'000}}) CHECK(d.fill(x, y, GREEN, SIGHT) == Filled::Open);
    CHECK(d.history().state() == state);
}

TEST_CASE("a place that is bigger than the window is filled as well") {
    for (Area small : {Area{200, 150, 300, 250}, Area{390, 290, 392, 292}, SIGHT}) {
        Drawing d;
        trace(d, LINER, BLACK, {{-900, -700}, {1900, -700}, {1900, 1400}, {-900, 1400}, {-900, -700}});
        CHECK(d.fill(250, 200, GREEN, small) == Filled::Done);
        for (auto [x, y] : {Place{-890, -690}, {1890, 1390}, {-890, 1390}, {0, 0}}) CHECK(d.pixel(x, y) == solid(GREEN));
        CHECK(d.pixel(1910, 0) == 0);
    }
}

TEST_CASE("lines can be on another layer, above or below") {
    Drawing d = boxed(0);
    const uint64_t lines = d.layer().id;
    d.add_layer();
    const uint64_t above = d.layer().id;
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    // It does not hide the lines that are under it.
    CHECK(d.pixel(100, 200) == solid(BLACK));
    CHECK(d.pixel(250, 200) == solid(GREEN));
    CHECK(d.pixel(250, 98) == solid(BLACK));
    CHECK(d.undo());
    d.move_layer(above, 0);
    d.lift();
    d.choose(above);
    CHECK(d.at() == 0);
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    // It goes on under them, up to the middle.
    const Sheet& own = d.layer().sheet;
    CHECK(own.pixel(250, 200) == solid(GREEN));
    CHECK(own.pixel(101, 200) == solid(GREEN));
    CHECK(own.pixel(98, 200) == 0);
    d.choose(lines);
    CHECK(d.layer().sheet.pixel(250, 200) == 0);
    CHECK(d.pixel(100, 200) == solid(BLACK));
}

TEST_CASE("what is painted takes on another colour, with soft edges") {
    Drawing d;
    draw(d, with(LINER, 80), RED, 1.0f, {{200, 200.4}, {300, 200.4}});
    std::vector<uint32_t> before;
    for (int64_t y = 140; y < 200; y++) before.push_back(d.pixel(250, y));
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    int soft = 0;
    for (size_t i = 0; i < before.size(); i++) {
        const uint32_t p = d.pixel(250, 140 + int64_t(i));
        // As solid as before, and nothing red is left.
        CHECK((p >> 24) == (before[i] >> 24));
        CHECK((p & 255) <= 1);
        soft += p >> 24 > 0 && p >> 24 < 255;
    }
    CHECK(soft > 0);
    CHECK(d.pixel(250, 200) == solid(GREEN));
}

TEST_CASE("a line that is wide here and thin there is one thing") {
    Drawing d;
    trace(d, with(LINER, 12), RED, {{100, 200}, {200, 200}});
    trace(d, with(LINER, 3), RED, {{200, 200}, {300, 200}});
    trace(d, with(LINER, 12), RED, {{300, 200}, {400, 200}});
    CHECK(d.fill(150, 200, GREEN, SIGHT) == Filled::Done);
    int other = 0;
    for (int64_t x = 100; x < 400; x++) other += d.pixel(x, 200) != solid(GREEN);
    CHECK(other == 0);
}

TEST_CASE("a strand is filled from end to end, also where it is thin, and not the one beside it") {
    Drawing d;
    const Brush fine = with(LINER, 3);
    // 11 wide, then 7, then 13, and pointed at the end.
    trace(d, fine, BLACK, {{100, 100}, {150, 100}, {200, 102}, {260, 99}, {340, 106}});
    trace(d, fine, BLACK, {{100, 100}, {100, 114}, {150, 114}, {200, 112}, {260, 115}, {340, 106}});
    // The one beside it is open to it for a bit.
    trace(d, fine, BLACK, {{100, 114}, {100, 128}, {340, 128}, {340, 106}});
    draw(d, with(RUBBER, 3), BLACK, 1.0f, {{130, 112}, {130, 116}});
    CHECK(d.fill(120, 107, GREEN, SIGHT) == Filled::Done);
    CHECK(all_solid(d, 104, 325, 107));
    CHECK(d.pixel(300, 106) == solid(GREEN));
    CHECK(d.pixel(200, 107) == solid(GREEN));
    CHECK(d.pixel(130, 121) == 0);
    CHECK(d.pixel(300, 121) == 0);
    CHECK(d.pixel(200, 95) == 0);
}

TEST_CASE("a click into a corner fills the whole place, and does not get out through a gap") {
    Drawing d = boxed(12);
    CHECK(d.fill(104, 104, GREEN, SIGHT) == Filled::Done);
    CHECK(d.pixel(250, 200) == solid(GREEN));
    CHECK(d.pixel(395, 295) == solid(GREEN));
    CHECK(d.pixel(420, 200) == 0);
}

TEST_CASE("under a thick line that is see-through, there is no rim") {
    Drawing d;
    trace(d, {basic(Tool::Marker), 24, 0.5f, 0}, BLACK, {{100, 100}, {400, 100}, {400, 300}, {100, 300}, {100, 100}});
    std::vector<uint32_t> before;
    for (int64_t y = 85; y < 110; y++) before.push_back(d.pixel(250, y));
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    for (int64_t y = 85; y < 110; y++) CHECK(d.pixel(250, y) == before[size_t(y - 85)]);
    // From the line to the paint, it goes from one to the other and nowhere else.
    uint32_t last = 0;
    for (int64_t y = 105; y < 120; y++) {
        const uint32_t green = (d.pixel(250, y) >> 8) & 255;
        CHECK(green >= last);
        last = green;
    }
    CHECK(last == 192);
}

TEST_CASE("a small closed place in another one is left out") {
    Drawing d = boxed(0);
    // An eye of 9 pixels, which is too narrow for the spot.
    trace(d, with(LINER, 3), BLACK, {{200, 200}, {212, 200}, {212, 212}, {200, 212}, {200, 200}});
    CHECK(d.fill(300, 200, GREEN, SIGHT) == Filled::Done);
    CHECK(d.pixel(206, 206) == 0);
    CHECK(d.pixel(195, 206) == solid(GREEN));
    CHECK(d.fill(206, 206, RED, SIGHT) == Filled::Done);
    CHECK(d.pixel(206, 206) == solid(RED));
    CHECK(d.pixel(195, 206) == solid(GREEN));
}

TEST_CASE("without a colour, a place is cleared") {
    Drawing d = boxed(0);
    CHECK(d.fill(250, 200, {}, SIGHT) == Filled::Same);
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    d.add_layer();
    draw(d, with(LINER, 80), RED, 1.0f, {{600, 200}, {700, 200}});
    CHECK(d.fill(650, 200, {}, SIGHT) == Filled::Done);
    // Nothing is left of it, and no empty tiles either.
    CHECK(!d.layer().sheet.bounds());
    CHECK(d.layer().sheet.count() == 0);
    CHECK(d.pixel(250, 200) == solid(GREEN));
    CHECK(d.undo());
    CHECK(d.pixel(650, 200) == solid(RED));
}

TEST_CASE("on a locked layer, only the colour of what is there changes") {
    Drawing d;
    draw(d, {basic(Tool::Air), 90, 0.6f, 0}, RED, 1.0f, {{200, 200}, {260, 200}});
    d.toggle_lock(d.layer().id);
    auto alphas = [&] {
        std::vector<uint32_t> out;
        for (int64_t i = 0; i < 19'200; i++) out.push_back(alpha(d, 150 + i % 160, 140 + i / 160));
        return out;
    };
    const auto before = alphas();
    CHECK(d.fill(230, 200, GREEN, SIGHT) == Filled::Done);
    CHECK((alphas() == before));
    const uint32_t p = d.pixel(230, 200);
    CHECK((p & 255) == 0);
    CHECK(((p >> 8) & 255) > 30);
}

TEST_CASE("the colours of a filled place and of its tiles do not depend on where it is") {
    Drawing d = boxed(8), e = boxed(8, -1137, 419);
    CHECK(d.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    CHECK(e.fill(250 - 1137, 200 + 419, GREEN, {-1200, 400, 0, 900}) == Filled::Done);
    int other = 0;
    for (int64_t y = 90; y < 310; y++)
        for (int64_t x = 90; x < 420; x++) other += d.pixel(x, y) != e.pixel(x - 1137, y + 419);
    CHECK(other == 0);
}

TEST_CASE("masks grow like a round spot, and flood only where they may") {
    Bits b = Bits::blank(3, 150);
    b.set(70, 60);
    const Bits g = b.grown(8);
    int n = 0;
    for (size_t y = 0; y < 150; y++)
        for (size_t x = 0; x < 192; x++) {
            if (!g.has(x, y)) continue;
            n++;
            const int dx = int(x) - 70, dy = int(y) - 60;
            CHECK(dx * dx + dy * dy <= 72);
        }
    CHECK(n > 190);
    CHECK(n < 240);
    // A wall with one hole in it.
    Bits free = ~Bits::blank(3, 150);
    for (size_t y = 0; y < 150; y++)
        if (y != 20) free.words[y * 3 + 1] &= ~(uint64_t(1) << 40);
    Bits f = b.flooded(free);
    CHECK(f.has(191, 149));
    CHECK(f.has(0, 0));
    CHECK(f.has(104, 20));
    CHECK(!f.has(104, 21));
    free.words[20 * 3 + 1] &= ~(uint64_t(1) << 40);
    f = b.flooded(free);
    CHECK(f.has(103, 149));
    CHECK(!f.has(105, 20));
    CHECK((f.sides(4) == std::array{true, true, false, true}));
}

TEST_CASE("a fill with the color that is under the pointer still fills the rest of the place") {
    Drawing shaded = boxed(0);
    CHECK(shaded.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    CHECK(shaded.fill(250, 200, GREEN, SIGHT) == Filled::Same);
    draw(shaded, {basic(Tool::Marker), 40, 0.1f, 0}, BLACK, 1.0f, {{200, 200}, {300, 200}});
    CHECK(shaded.pixel(250, 200) != solid(GREEN));
    CHECK(shaded.fill(130, 280, GREEN, SIGHT) == Filled::Same);
    CHECK(shaded.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    CHECK(shaded.pixel(250, 200) == solid(GREEN));
    CHECK(shaded.pixel(200, 215) == solid(GREEN));

    // The color is on the layer below, and a stroke of it on this one.
    Drawing below = boxed(0);
    CHECK(below.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    below.add_layer();
    draw(below, {basic(Tool::Marker), 40, 1, 0}, GREEN, 1.0f, {{200, 200}, {300, 200}});
    CHECK(below.fill(250, 200, GREEN, SIGHT) == Filled::Done);
    CHECK(below.layer().sheet.pixel(130, 280) == solid(GREEN));
}

TEST_CASE("a second click changes nothing, also if the lines look much like the paint") {
    for (float hard : {0.0f, 0.5f, 1.0f}) for (float size : {3.0f, 8.0f, 30.0f}) for (uint32_t line : {0x000000u, 0x4888d8u, 0x808080u})
        for (uint32_t paint : {0x60a0f0u, 0x101010u, 0x90a0b0u, 0xffffffu}) {
            Drawing d;
            d.begin_shape(Shape::formed(Form::Rectangle, {100, 100}, {400, 300}, false), {basic(Tool::Ink), size, 1, 0, hard}, line, 1);
            REQUIRE(d.fill(250, 200, paint, SIGHT) != Filled::Open);
            const auto before = print_of(d.layer().sheet);
            CAPTURE(hard);
            CAPTURE(size);
            CAPTURE(line);
            CAPTURE(paint);
            CHECK(d.fill(250, 200, paint, SIGHT) == Filled::Same);
            CHECK(print_of(d.layer().sheet) == before);
        }
}

TEST_CASE("a second click changes nothing, whatever the lines on another layer look like") {
    for (uint32_t gray = 0; gray < 256; gray += 15) for (float shown : {1.0f, 0.9f, 0.6f}) {
        const uint32_t paint = gray * 0x010101u;
        Drawing d;
        d.begin_shape(Shape::formed(Form::Rectangle, {100, 100}, {300, 250}, false), FRESH[size_t(Tool::Ink)], BLACK, 1);
        d.settle();
        d.add_layer();
        d.fade_layer(shown);
        REQUIRE(d.fill(200, 170, paint, SIGHT) == Filled::Done);
        const auto before = print_of(d.layer().sheet);
        CAPTURE(gray);
        CAPTURE(shown);
        CHECK(d.fill(200, 170, paint, SIGHT) == Filled::Same);
        CHECK(print_of(d.layer().sheet) == before);
    }
}

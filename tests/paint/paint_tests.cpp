// What the brushes leave on the canvas, pixel by pixel, and whether undoing really takes it back.
#include <cmath>
#include <functional>

#include "doctest.h"
#include "hands.hpp"
#include "paint/grain.hpp"

using namespace hands;

TEST_CASE("a dot of ink is round and as wide as the brush") {
    Drawing d;
    draw(d, INK, RED, 1.0f, {{100, 100}});
    CHECK(d.pixel(100, 100) == 0xff0000ff);
    CHECK(thickness(d, 100, 50, 150) == 10);
    // Its corners are clear, and nothing went beyond it.
    CHECK(alpha(d, 95, 95) == 0);
    CHECK(alpha(d, 100, 106) == 0);
    CHECK(d.layer().sheet.bounds() == Area{95, 95, 105, 105});
}

TEST_CASE("a line has no seams where tiles meet") {
    Drawing d;
    draw(d, INK, BLACK, 1.0f, {{200, 0}, {240, 0}, {280, 0}, {320, 0}});
    // It lies across the corner of four tiles.
    CHECK(d.layer().sheet.count() == 4);
    for (int x = 205; x < 316; x++) {
        CHECK(thickness(d, x, -20, 20) == 10);
        CHECK(alpha(d, x, 0) == 255);
        CHECK(alpha(d, x, -1) == 255);
    }
    CHECK(alpha(d, 320, 0) == 255);
    CHECK(alpha(d, 330, 0) == 0);
}

TEST_CASE("tiles left of and above the origin work like all others") {
    Drawing here, there;
    draw(here, INK, BLACK, 0.6f, {{20, 30}, {60, 90}, {120, 40}});
    draw(there, INK, BLACK, 0.6f, {{-5100, -2530}, {-5060, -2470}, {-5000, -2520}});
    int unlike = 0;
    for (int y = 0; y < 120; y++)
        for (int x = 0; x < 150; x++) unlike += here.pixel(x, y) != there.pixel(x - 5120, y - 2560);
    CHECK(unlike == 0);
}

TEST_CASE("the canvas is as sharp ten million pixels out") {
    Drawing d;
    draw(d, INK, BLACK, 1.0f, {{10'000'100, -10'000'100}});
    CHECK(thickness(d, 10'000'100, -10'000'150, -10'000'050) == 10);
}

TEST_CASE("pressing harder makes ink wider") {
    Drawing d;
    Brush ink = with(INK, 40);
    draw(d, ink, BLACK, 0.1f, {{50, 50}, {100, 50}, {150, 50}});
    draw(d, ink, BLACK, 1.0f, {{50, 150}, {100, 150}, {150, 150}});
    int light = thickness(d, 100, 0, 100);
    CHECK(light >= 8);
    CHECK(light <= 11);
    CHECK(thickness(d, 100, 100, 200) == 40);
}

TEST_CASE("a mouse draws a thinner line when it is flicked") {
    Drawing slow, fast;
    std::vector<Point> steps, leaps;
    for (int i = 0; i < 200; i++) steps.push_back({double(i), 50});
    for (int i = 0; i < 20; i++) leaps.push_back({i * 60.0, 50});
    draw(slow, with(INK, 40), BLACK, {}, steps);
    draw(fast, with(INK, 40), BLACK, {}, leaps);
    CHECK(thickness(slow, 150, 0, 100) >= 38);
    CHECK(thickness(fast, 900, 0, 100) < 20);
}

TEST_CASE("a click of the mouse leaves a whole dot") {
    Drawing d;
    draw(d, INK, BLACK, {}, {{100, 100}});
    CHECK(thickness(d, 100, 50, 150) == 10);
}

// The pressure comes after the touch, and is gone again before the pen is.
static const float TAP[] = {0, 0.3f, 0.7f, 1, 1, 1, 0.6f, 0.2f, 0};

TEST_CASE("a pen that taps leaves a dot as wide as it pressed") {
    Drawing d;
    uint64_t at = 1'000'000'000;
    for (int i = 0; i < 9; i++, at += 8'000'000) {
        Touch t{100, 100, TAP[i], 0, at};
        if (i == 0) d.press(with(INK, 40), BLACK, 1, t);
        else d.follow(t);
    }
    d.lift();
    CHECK(thickness(d, 100, 50, 150) >= 36);
}

TEST_CASE("a marker is even where its stroke crosses itself, and darker where two cross") {
    Drawing d;
    // Right, down, back left and up again across the first line.
    draw(d, MARKER, BLACK, {}, {{50, 100}, {120, 100}, {190, 100}, {190, 160}, {120, 160}, {120, 100}, {120, 40}});
    uint32_t once = alpha(d, 80, 100);
    CHECK(once >= 126);
    CHECK(once <= 129);
    CHECK(alpha(d, 120, 100) == once);
    draw(d, MARKER, BLACK, {}, {{80, 60}, {80, 100}, {80, 140}});
    uint32_t twice = alpha(d, 80, 100);
    CHECK(twice >= 189);
    CHECK(twice <= 193);
}

TEST_CASE("an eraser takes paint away, and a tile with nothing left on it goes") {
    Drawing d;
    draw(d, INK, BLACK, 1.0f, {{60, 60}, {90, 60}, {120, 60}});
    Brush eraser{Tool::Eraser, 16, 1, 0};
    draw(d, eraser, RED, {}, {{90, 30}, {90, 60}, {90, 90}});
    CHECK(alpha(d, 90, 60) == 0);
    CHECK(alpha(d, 65, 60) == 255);
    CHECK(d.layer().sheet.count() == 1);
    draw(d, with(eraser, 200), RED, {}, {{90, 60}});
    CHECK(d.layer().sheet.count() == 0);
    CHECK(!d.layer().sheet.bounds());
    // Rubbing where there is nothing makes no tiles, and nothing to undo.
    uint64_t state = d.history().state();
    draw(d, eraser, RED, {}, {{5000, 5000}, {5100, 5000}});
    CHECK(d.layer().sheet.count() == 0);
    CHECK(d.history().state() == state);
    CHECK(d.undo());
    CHECK(alpha(d, 65, 60) == 255);
    CHECK(alpha(d, 90, 60) == 0);
}

TEST_CASE("an airbrush is soft, and sprays on while it is held still") {
    Drawing d;
    Touch t{128, 128, {}, 0, 1'000'000'000};
    d.press({Tool::Air, 100, 1, 0}, BLACK, 1, t);
    d.tick(t.at_ns + 1'000'000);
    uint32_t first = alpha(d, 128, 128);
    for (uint64_t i = 1; i <= 60; i++) d.tick(t.at_ns + i * 7'000'000);
    uint32_t later = alpha(d, 128, 128);
    d.lift();
    CHECK(first > 0);
    CHECK(first < 40);
    CHECK(later > first * 3);
    // It thins out towards the edge.
    CHECK(alpha(d, 153, 128) < later);
    CHECK(alpha(d, 153, 128) > alpha(d, 170, 128));
    CHECK(alpha(d, 185, 128) == 0);
}

TEST_CASE("a flick far out only takes up the tiles near its line") {
    Sheet sheet;
    Stroke s({Tool::Ink, 8, 1, 0}, BLACK, false, 0.02, {0, 0, {}, 0, 0}, paper_grain(), sheet);
    s.touch_down();
    s.follow({25'600, 25'600, {}, 0, 8'000'000});
    s.lift();
    // The line goes through 101 tiles from corner to corner, and the box around it has 10000.
    CHECK(s.tiles() < 400);
    s.show();
    CHECK((sheet.pixel(12800, 12800) >> 24) == 255);
    CHECK((sheet.pixel(25590, 25590) >> 24) == 255);
}

TEST_CASE("an airbrush fades out where its stroke ends") {
    Drawing d;
    draw(d, {Tool::Air, 100, 1, 0}, BLACK, {}, {{100, 100}, {150, 100}, {200, 100}, {250, 100}});
    // No step anywhere across the end of the stroke.
    for (int x = 200; x < 310; x++) CHECK(int(alpha(d, x, 100)) - int(alpha(d, x + 1, 100)) < 12);
    CHECK(alpha(d, 305, 100) == 0);
}

// Smoothing

namespace {

using Pressing = std::function<std::optional<float>(double)>;
const Pressing MOUSE = [](double) { return std::nullopt; };
const Pressing HARD = [](double) { return 1.0f; };

// A mouse that tells where it is a thousand times a second, in whole pixels, for `ms` milliseconds.
void scribble(Drawing& d, Brush brush, const Pressing& pressure, int ms, const std::function<Point(double)>& place) {
    for (int i = 0; i <= ms; i++) {
        Point p = place(i);
        Touch t{std::round(p.x), std::round(p.y), pressure(i), 0, 1'000'000'000 + uint64_t(i) * 1'000'000};
        if (i == 0) d.press(brush, BLACK, 1, t);
        else d.follow(t);
        if (i % 7 == 6) d.tick(t.at_ns);
    }
}

// How far the middle of a line that goes across strays from `y`.
double stray(const Drawing& d, int x0, int x1, int y) {
    double sum = 0;
    for (int x = x0; x < x1; x++) {
        double all = 0, high = 0;
        for (int row = y - 30; row < y + 30; row++) {
            double a = alpha(d, x, row);
            all += a;
            high += a * (row + 0.5);
        }
        double off = high / all - y;
        sum += off * off;
    }
    return std::sqrt(sum / (x1 - x0));
}

}  // namespace

TEST_CASE("smoothing takes the shaking out of a line, the more of it the more") {
    std::vector<double> strays;
    for (float much : {0.0f, 0.25f, 0.5f, 1.0f}) {
        Drawing d;
        // Nine times a second, three pixels up and down.
        scribble(d, smooth(INK, much), MOUSE, 1000, [](double ms) { return Point{ms * 0.6, 100 + 3 * std::sin(ms * 0.0565)}; });
        d.lift();
        double now = stray(d, 200, 460, 100);
        CHECK(now < (strays.empty() ? 1000 : strays.back()));
        strays.push_back(now);
    }
    CHECK(strays[0] > 1.5);
    CHECK(strays[3] < strays[0] * 0.15);
}

TEST_CASE("a smoothed line ends where the hand let go") {
    for (float much : {0.0f, 0.3f, 1.0f}) {
        Drawing d;
        scribble(d, smooth(INK, much), HARD, 500, [](double ms) { return Point{ms, 100}; });
        d.lift();
        CHECK(alpha(d, 503, 100) == 255);
        CHECK(alpha(d, 507, 100) == 0);
        for (int x = 0; x < 500; x++) CHECK(thickness(d, x, 80, 120) == 10);
    }
}

TEST_CASE("the line catches up with a hand that waits") {
    Drawing d;
    scribble(d, smooth(INK, 1), MOUSE, 500, [](double ms) { return Point{ms, 100}; });
    REQUIRE(d.tip());
    CHECK(d.tip()->x < 420);
    CHECK(d.tip()->x > 300);
    for (uint64_t i = 0; i < 150; i++) d.tick(1'500'000'000 + i * 7'000'000);
    CHECK(std::abs(d.tip()->x - 500) < 1);
    CHECK(std::abs(d.tip()->y - 100) < 1);
    d.lift();
    CHECK(!d.tip());
}

TEST_CASE("smoothing leaves a corner where it was") {
    struct Want { float smooth; double most; };
    for (Want w : {Want{0, 6}, {0.5f, 28}, {1, 64}}) {
        Drawing d;
        scribble(d, smooth(with(INK, 2), w.smooth), HARD, 1000,
                 [](double ms) { return ms < 500 ? Point{ms * 0.6, 0} : Point{300, (ms - 500) * 0.6}; });
        d.lift();
        // Going in from the corner, how far it is to the line.
        int far = 0;
        while (alpha(d, 300 - far, far) < 64 && far < 100) far++;
        CHECK(far * 1.415 <= w.most);
    }
}

TEST_CASE("thick and thin stay where the pen pressed, however far the line trails") {
    Drawing d;
    scribble(d, smooth(with(INK, 40), 1), [](double ms) { return ms < 700 ? 1.0f : 0.2f; }, 1400,
             [](double ms) { return Point{ms * 0.6, 100}; });
    d.lift();
    CHECK(thickness(d, 300, 50, 150) >= 38);
    CHECK(thickness(d, 600, 50, 150) <= 16);
    int x = 300;
    while (thickness(d, x, 50, 150) > 26) x++;
    CHECK(x > 390);
    CHECK(x < 450);
}

TEST_CASE("a quick tap of the pen leaves its whole dot with smoothing too") {
    Drawing d;
    for (int i = 0; i < 9; i++) {
        // A hand is never quite still.
        Touch t{100 + (i % 3) * 0.3, 100, TAP[i], 0, 1'000'000'000 + uint64_t(i) * 8'000'000};
        if (i == 0) d.press(smooth(with(INK, 40), 1), BLACK, 1, t);
        else d.follow(t);
    }
    d.lift();
    CHECK(thickness(d, 100, 50, 150) >= 36);
}

TEST_CASE("a pencil shows the grain of the paper") {
    const Brush pencil{Tool::Pencil, 40, 1, 0};
    const std::vector<Point> line = {{40, 100}, {100, 100}, {160, 100}, {220, 100}};
    Drawing d;
    draw(d, pencil, BLACK, 0.4f, line);
    uint32_t low = 255, high = 0;
    for (int x = 80; x < 180; x++) {
        low = std::min(low, alpha(d, x, 100));
        high = std::max(high, alpha(d, x, 100));
    }
    CHECK(high > low + 80);
    // Pressing hard fills the valleys.
    Drawing hard;
    draw(hard, pencil, BLACK, 1.0f, line);
    uint32_t sum = 0;
    for (int x = 80; x < 180; x++) sum += alpha(hard, x, 100);
    CHECK(sum / 100 > 200);
}

TEST_CASE("undo gives back every pixel, and redo makes the strokes again") {
    Drawing d;
    std::vector<uint64_t> prints = {hash_of(d)}, states = {d.history().state()};
    for (int i = 0; i < TOOLS; i++) {
        Brush b = with(FRESH[size_t(i)], 30);
        // The last one needs paint to blend.
        double x = b.tool == Tool::Blend ? 90 : i * 90.0;
        draw(d, b, RED, 0.7f, {{x, 0}, {x + 60, 50}, {x - 40, 300}});
        // The eraser goes over what the others left.
        draw(d, with(FRESH[size_t(Tool::Eraser)], 12), RED, {}, {{0, 20}, {400, 30}});
        prints.push_back(hash_of(d));
        states.push_back(d.history().state());
    }
    const size_t n = prints.size();
    for (size_t i = 1; i < n; i++) {
        CHECK(d.undo());
        CHECK(d.undo());
        CHECK(hash_of(d) == prints[n - 1 - i]);
        CHECK(d.history().state() == states[n - 1 - i]);
    }
    CHECK(d.layer().sheet.count() == 0);
    CHECK(!d.undo());
    for (size_t i = 1; i < n; i++) {
        CHECK(d.redo());
        CHECK(d.redo());
        CHECK(hash_of(d) == prints[i]);
        CHECK(d.history().state() == states[i]);
    }
    CHECK(!d.redo());
}

TEST_CASE("the oldest strokes can no longer be undone once the way back takes up too much room") {
    Drawing d;
    // Over 68 tiles, two rows of 34.
    const std::vector<Point> across = {{0, 512}, {8000, 512}};
    const Brush wide{Tool::Marker, 500, 0.5f, 0};
    draw(d, wide, BLACK, {}, across);
    // Where there was nothing, nothing has to be kept.
    CHECK(d.layer().sheet.count() == 68);
    CHECK(d.history().kept() == 0);
    for (int i = 0; i < 20; i++) draw(d, wide, BLACK, {}, across);
    CHECK(d.history().kept() == MOST / 68 * 68);
    uint64_t steps = 0;
    while (d.undo()) steps++;
    CHECK(steps == MOST / 68);
    CHECK(d.history().kept() == 0);
    while (d.redo()) steps--;
    CHECK(steps == 0);
    CHECK(d.history().kept() == MOST / 68 * 68);
}

TEST_CASE("a new stroke does away with what could be made again") {
    Drawing d;
    draw(d, INK, BLACK, 1.0f, {{10, 10}});
    draw(d, INK, BLACK, 1.0f, {{50, 10}});
    uint64_t two = d.history().state();
    CHECK(d.undo());
    CHECK(d.can_redo());
    draw(d, INK, BLACK, 1.0f, {{90, 10}});
    CHECK(!d.can_redo());
    // Another state than the one that was given up, though as many strokes led to it.
    CHECK(d.history().state() != two);
}

TEST_CASE("undoing in the middle of a stroke takes that stroke back") {
    Drawing d;
    draw(d, INK, BLACK, 1.0f, {{10, 10}});
    uint64_t before = hash_of(d);
    d.press(INK, BLACK, 1, {60, 60, {}, 0, 5'000'000'000});
    d.follow({120, 60, {}, 0, 5'008'000'000});
    d.tick(5'010'000'000);
    CHECK(hash_of(d) != before);
    CHECK(d.undo());
    CHECK(hash_of(d) == before);
    CHECK(!d.is_drawing());
}

TEST_CASE("the smaller copies follow the canvas") {
    Drawing d;
    draw(d, with(INK, 300), RED, 1.0f, {{256, 256}});
    for (int level = 1; level < LEVELS; level++) {
        const Tile* t = d.shown_tile(0, level, {0, 0});
        REQUIRE(t);
        // The middle of the dot and a place beside it, seen from farther away.
        size_t middle = 256u >> level, beside = 440u >> level;
        CHECK(t->pixels[middle * 256 + middle] == 0xff0000ff);
        CHECK(t->pixels[beside * 256 + beside] == 0);
    }
    CHECK(d.undo());
    CHECK(!d.shown_tile(0, 5, {0, 0}));
    CHECK(!d.layer().sheet.tile(1, {0, 0}));
}

// Whether the blending brush mixes what is there, and only that.
#include <cmath>
#include <random>

#include "doctest.h"
#include "hands.hpp"
#include "paint/smear.hpp"

using namespace hands;

namespace {

const Brush BAND{basic(Tool::Marker), 100, 1, 0};
const Brush MIXER{basic(Tool::Blend), 40, 0.8f, 0};

// Goes through some places in small steps, as a hand does.
void drag(Drawing& d, Brush brush, uint32_t color, const std::vector<Point>& places) {
    uint64_t at = 1'000'000'000;
    d.press(brush, color, 1, {places[0].x, places[0].y, 1.0f, 0, at});
    for (size_t i = 1; i < places.size(); i++) {
        const Point a = places[i - 1], b = places[i];
        for (int k = 1; k <= 40; k++) {
            const double t = k / 40.0;
            at += 4'000'000;
            d.follow({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, 1.0f, 0, at});
        }
        d.tick(at);
    }
    d.lift();
}

// Red on the left of x = 200 + `dx` and blue on the right of it, both solid.
Drawing two(double dx = 0, double dy = 0) {
    Drawing d;
    for (double y : {60.0, 120.0, 180.0, 240.0}) drag(d, BAND, 0x0000ff, {{60 + dx, y + dy}, {240 + dx, y + dy}});
    // The end of this band is straight, as a row of small lines makes it.
    for (double y = 20; y < 280; y += 2) drag(d, with(BAND, 12), 0xff0000, {{206 + dx, y + dy}, {390 + dx, y + dy}});
    return d;
}

std::vector<uint32_t> part(const Drawing& d, Area a) {
    std::vector<uint32_t> out;
    for (int64_t y = a.y0; y < a.y1; y++)
        for (int64_t x = a.x0; x < a.x1; x++) out.push_back(d.pixel(x, y));
    return out;
}

}  // namespace

TEST_CASE("blending one colour changes nothing, and is no step") {
    Drawing d;
    for (double y : {60.0, 120.0, 180.0, 240.0}) drag(d, BAND, 0x3080c0, {{60, y}, {440, y}});
    const uint64_t state = d.history().state();
    drag(d, MIXER, 0, {{120, 120}, {400, 170}, {130, 200}});
    CHECK(d.history().state() == state);
    int other = 0;
    for (uint32_t p : part(d, {100, 100, 420, 220})) other += p != 0xff3080c0;
    CHECK(other == 0);
}

TEST_CASE("two colours mix, and get neither darker nor more see-through") {
    Drawing d = two();
    CHECK(d.pixel(196, 150) == 0xff0000ff);
    CHECK(d.pixel(204, 150) == 0xffff0000);
    const uint64_t state = d.history().state();
    const Area there{140, 130, 260, 180};
    const auto before = part(d, there);
    std::vector<Point> places;
    for (int i = 0; i < 6; i++) {
        places.push_back({170, 140.0 + i * 4});
        places.push_back({230, 142.0 + i * 4});
    }
    drag(d, MIXER, 0, places);
    CHECK(d.history().state() == state + 1);
    int mixed = 0, wrong = 0;
    for (uint32_t p : part(d, there)) {
        const uint32_t red = p & 255, blue = (p >> 16) & 255;
        wrong += p >> 24 != 255 || red + blue < 254 || red + blue > 256;
        mixed += red > 60 && blue > 60;
    }
    CHECK(wrong == 0);
    CHECK(mixed > 1000);
    // What the brush was not on is as it was.
    CHECK(d.pixel(196, 220) == 0xff0000ff);
    CHECK(d.pixel(204, 220) == 0xffff0000);
    CHECK(d.undo());
    CHECK((part(d, there) == before));
}

TEST_CASE("a strong brush drags paint farther than a weak one") {
    uint32_t last = 0;
    for (float opacity : {0.15f, 0.4f, 0.7f, 1.0f}) {
        Drawing d = two();
        drag(d, faint(MIXER, opacity), 0, {{150, 150}, {340, 150}});
        // How red it is where it was blue.
        uint32_t sum = 0;
        for (int64_t x = 205; x < 340; x++) sum += d.pixel(x, 150) & 255;
        CHECK(sum > last + 150);
        last = sum;
    }
    // With all its strength, the brush takes the paint along to the end.
    CHECK(last > 135 * 220);
}

TEST_CASE("it makes no difference where the edges of the tiles are") {
    Drawing d = two(), e = two(37, 101);
    drag(d, MIXER, 0, {{150, 100}, {250, 160}, {160, 190}});
    drag(e, MIXER, 0, {{187, 201}, {287, 261}, {197, 291}});
    const auto a = part(d, {110, 60, 300, 230});
    CHECK((a == part(e, {147, 161, 337, 331})));
    CHECK(std::any_of(a.begin(), a.end(), [](uint32_t p) { return (p & 0xffffff) != 0xff && (p & 0xffffff) != 0xff0000; }));
}

TEST_CASE("blending nothing does nothing, and dragging paint out leaves no empty tiles") {
    Drawing d;
    drag(d, MIXER, 0, {{100, 100}, {900, 400}});
    CHECK(d.history().state() == 0);
    CHECK(d.layer().sheet.count() == 0);
    drag(d, with(BAND, 60), 0x0000ff, {{80, 128}, {200, 128}});
    drag(d, faint(MIXER, 0.5f), 0, {{160, 128}, {1900, 128}});
    // The paint thins out past its end, in the same colour.
    const uint32_t p = d.pixel(245, 128);
    CHECK((p >> 24) > 0);
    CHECK((p >> 24) < 255);
    CHECK((p & 255) == (p >> 24));
    CHECK(((p >> 8) & 0xffff) == 0);
    for (Key k : d.layer().sheet.keys()) CHECK(!is_blank(d.layer().sheet.tile(0, k)->pixels));
    CHECK(d.layer().sheet.count() < 4);
    CHECK(d.undo());
    CHECK(d.pixel(245, 128) == 0);
    CHECK(d.layer().sheet.count() == 1);
}

TEST_CASE("a line that was blended can still be made perfect, and taken back") {
    Drawing d = two();
    const Area row{100, 150, 300, 151};
    const auto before = part(d, row);
    drag(d, MIXER, 0, {{150, 148}, {200, 153}, {260, 149}});
    const auto once = part(d, row);
    CHECK((once != before));
    CHECK(d.perfect());
    d.tick(3'000'000'000);
    CHECK((part(d, row) != before));
    d.settle();
    // First the line by hand comes back, and then what was there before it.
    CHECK(d.undo());
    CHECK((part(d, row) == once));
    CHECK(d.undo());
    CHECK((part(d, row) == before));
}

TEST_CASE("on a locked layer, blending from beside the paint into it keeps its color") {
    for (float opacity : {0.8f, 1.0f}) for (float hard : {0.0f, 1.0f}) {
        Drawing d;
        drag(d, BAND, 0x2040ff, {{200, 128}, {400, 128}});
        d.toggle_lock(d.layer().id);
        drag(d, {basic(Tool::Blend), 60, opacity, 0, hard, 1}, 0, {{60, 128}, {320, 128}});
        int other = 0;
        for (uint32_t p : part(d, {160, 90, 440, 166})) {
            if (p >> 24 != 255) continue;
            const int red = p & 255, green = (p >> 8) & 255, blue = (p >> 16) & 255;
            other += red < 253 || std::abs(green - 0x40) > 2 || std::abs(blue - 0x20) > 2;
        }
        CHECK(other == 0);
    }
}

TEST_CASE("many dabs in one go do the same as one after the other") {
    std::mt19937 dice(7);
    auto any = [&](int from, int to) { return from + int(dice() % uint32_t(to - from + 1)); };
    for (int round = 0; round < 30; round++) {
        std::vector<float> one(4 * AREA), all;
        for (float& f : one) f = float(dice() % 256);
        all = one;
        Finger a = finger_of(tip_of(float(any(1, 40)), 0.5f)), b = a;
        std::vector<Rub> rubs;
        // Up, down, level, and to and fro.
        const int step = round % 4 == 0 ? -any(1, 9) : round % 4 == 1 ? any(1, 9) : 0;
        int64_t y = step < 0 ? 250 : -20;
        for (int i = 0; i < 80; i++, y += step) {
            if (round % 4 == 3) y = any(-30, 260);
            rubs.push_back({all.data(), ALL, 0, 0, any(-30, 230), y, 0.7f, i == 0});
        }
        smear(a, rubs);
        for (Rub r : rubs) {
            r.fine = one.data();
            smear(b, {r});
        }
        CHECK((all == one));
        CHECK((a.carried == b.carried));
    }
}

TEST_CASE("a brush that has left the paint carries nothing after a while, and no numbers that are slow to work with") {
    std::vector<float> fine(4 * AREA, 200);
    Finger finger = finger_of(tip_of(30, 0));
    smear(finger, {{fine.data(), ALL, 0, 0, 90, 90, 0.8f, true}});
    std::fill(fine.begin(), fine.end(), 0.0f);
    for (int i = 0; i < 1000; i++) smear(finger, {{fine.data(), ALL, 0, 0, 90, 90, 0.8f, false}});
    int slow = 0;
    for (const auto* all : {&finger.carried, &fine})
        for (float f : *all) slow += std::fpclassify(f) == FP_SUBNORMAL;
    CHECK(slow == 0);
}

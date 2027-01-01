// Whether the brushes do what Photoshop's do. The expected numbers were measured in Photoshop 27.11 by the authors of
// PhotoCraft, are in Adobe's description of the settings, or are a choice of ours. docs/brushes.md says which.
#include <algorithm>
#include <cmath>
#include <functional>

#include "doctest.h"
#include "hands.hpp"

using namespace hands;

namespace {

constexpr uint64_t START = 1'000'000'000, MS = 1'000'000;

Brush round_tip(float size, float hard, float flow = 1, float opacity = 1) { return {basic(Tool::Marker), size, opacity, 0, hard, flow}; }

void click(Drawing& d, Brush b, Point at) {
    d.press(b, BLACK, 1, {at.x, at.y, {}, 0, START});
    d.lift();
}

// A mouse that goes along a line at an even speed, and tells its place every 8 ms.
void drag(Drawing& d, Brush b, uint32_t color, Point from, Point to, int steps, uint64_t start = START) {
    for (int i = 0; i <= steps; i++) {
        const Point p = plus(from, times(minus(to, from), double(i) / steps));
        const Touch t{p.x, p.y, {}, 0, start + uint64_t(i) * 8 * MS};
        if (i == 0) d.press(b, color, 1, t);
        else d.follow(t);
        d.tick(t.at_ns + 4 * MS);
    }
    d.lift();
}

// How strong a dab around `c` is on average between two distances from its middle, 0 to 1.
double ring_mean(const Drawing& d, Point c, double from, double to) {
    double sum = 0;
    int n = 0;
    for (int64_t y = int64_t(c.y - to) - 1; y <= int64_t(c.y + to) + 1; y++)
        for (int64_t x = int64_t(c.x - to) - 1; x <= int64_t(c.x + to) + 1; x++) {
            const double far = std::hypot(double(x) + 0.5 - c.x, double(y) + 0.5 - c.y);
            if (far < from || far >= to) continue;
            sum += alpha(d, x, y) / 255.0;
            n++;
        }
    return sum / n;
}

// Where, going down from (x, y0), half of the paint is reached, to a part of a pixel.
double half_way(const Drawing& d, int64_t x, int64_t y0) {
    for (int64_t y = y0; y < y0 + 2000; y++) {
        const double a = alpha(d, x, y), b = alpha(d, x, y + 1);
        if (a <= 127.5 && b > 127.5) return double(y) + 0.5 + (127.5 - a) / (b - a);
    }
    return -1;
}

// A layer on which the color of every pixel is told by `f`.
Drawing painted(Area where, const std::function<uint32_t(int64_t, int64_t)>& f) {
    std::vector<Layer> layers(1);
    layers[0].id = 1;
    layers[0].name = "Layer 1";
    for (int64_t ty = where.y0 >> 8; ty <= (where.y1 - 1) >> 8; ty++)
        for (int64_t tx = where.x0 >> 8; tx <= (where.x1 - 1) >> 8; tx++)
            layers[0].sheet.edit({int32_t(tx), int32_t(ty)}, [&](uint32_t* px) {
                for (int y = 0; y < SIDE; y++)
                    for (int x = 0; x < SIDE; x++) {
                        const int64_t cx = tx * SIDE + x, cy = ty * SIDE + y;
                        if (cx >= where.x0 && cx < where.x1 && cy >= where.y0 && cy < where.y1) px[y * SIDE + x] = f(cx, cy);
                    }
            });
    return Drawing(std::move(layers));
}

int level(const Drawing& d, int64_t x, int64_t y, int shift) { return int((d.pixel(x, y) >> shift) & 255); }

}  // namespace

// The tip

TEST_CASE("a dab fades out as measured, by its hardness") {
    struct Ring { double from, mean; };
    const std::pair<float, std::vector<Ring>> measured[] = {
        {0.0f, {{0.2, 0.861}, {0.5, 0.509}, {0.9, 0.129}, {1.2, 0.027}}},
        {0.5f, {{0.6, 0.97}, {0.8, 0.561}, {1.0, 0.135}, {1.2, 0.012}}},
        {1.0f, {{0.8, 1.0}, {0.9, 0.821}, {1.2, 0.0}, {1.3, 0.0}}},
    };
    for (const auto& [hard, rings] : measured) {
        Drawing d;
        click(d, round_tip(40, hard), {100, 100});
        for (Ring r : rings) {
            CAPTURE(hard);
            CAPTURE(r.from);
            CHECK(std::abs(ring_mean(d, {100, 100}, r.from * 20, (r.from + 0.1) * 20) - r.mean) < 0.05);
        }
    }
}

TEST_CASE("the ring around the pointer is where a dab is half as strong") {
    for (float hard : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
        const Brush b = round_tip(100, hard);
        Drawing d;
        click(d, b, {200.5, 200.5});
        const double radius = 200.5 - half_way(d, 200, 50);
        CAPTURE(hard);
        CHECK(std::abs(radius - double(reach(b, 0))) < 0.6);
    }
}

TEST_CASE("a tiny dab leaves as much paint wherever it is on a pixel") {
    std::vector<double> sums;
    for (Point p : {Point{50.5, 50.5}, Point{50.75, 50.5}, Point{50, 50}, Point{50.3, 50.8}}) {
        Drawing d;
        click(d, round_tip(2, 1), p);
        double sum = 0;
        for (int y = 45; y < 56; y++)
            for (int x = 45; x < 56; x++) sum += alpha(d, x, y);
        sums.push_back(sum);
    }
    const auto [least, most] = std::minmax_element(sums.begin(), sums.end());
    CHECK(*least > 0);
    CHECK(*most - *least < 0.05 * *most);
}

// Flow and opacity

TEST_CASE("a brush of one pixel fills that pixel, or shares it out by area") {
    for (float hard : {0.0f, 1.0f}) {
        CAPTURE(hard);
        Drawing one;
        click(one, round_tip(1, hard), {100.5, 100.5});
        CHECK(int(alpha(one, 100, 100)) == 255);
        CHECK(alpha(one, 99, 100) + alpha(one, 101, 100) + alpha(one, 100, 99) + alpha(one, 100, 101) == 0);
        Drawing four;
        click(four, round_tip(1, hard), {100.31, 100.19});
        const std::pair<Point, int> parts[] = {{{99, 99}, 15}, {{100, 99}, 64}, {{99, 100}, 33}, {{100, 100}, 143}};
        for (auto [p, part] : parts) CHECK(std::abs(int(alpha(four, int64_t(p.x), int64_t(p.y))) - part) <= 2);
    }
    Drawing line;
    drag(line, round_tip(1, 1), BLACK, {100.5, 100.7}, {200.5, 100.7}, 10);
    for (int x = 110; x < 190; x++) {
        CHECK(std::abs(int(alpha(line, x, 100)) - 204) <= 2);
        CHECK(std::abs(int(alpha(line, x, 101)) - 51) <= 2);
    }
}

TEST_CASE("a line of one pixel is as even when it slopes") {
    for (double slope : {0.0, 0.2, 0.5, 0.8, 1.0}) {
        Drawing d;
        drag(d, round_tip(1, 1), BLACK, {100.5, 100.5}, {200.5, 100.5 + 100 * slope}, 10);
        for (int64_t x = 105; x < 195; x++) {
            int column = 0;
            for (int64_t y = 95; y < 205; y++) column += alpha(d, x, y);
            CAPTURE(slope);
            CAPTURE(x);
            CHECK(std::abs(column - 255) <= 6);
        }
    }
}

TEST_CASE("a line at full flow is as wide as dabs a quarter of the brush apart make it") {
    for (float hard : {0.0f, 0.3f, 0.5f, 0.7f, 0.9f}) {
        Drawing dot, line;
        click(dot, round_tip(200, hard), {300, 300});
        drag(line, round_tip(200, hard), BLACK, {0, 300}, {1200, 300}, 100);
        for (int r : {70, 80, 90, 100, 110, 120}) {
            // What such dabs come to beside the middle of the line, on average along it.
            double want = 0, mean = 0;
            for (int from = 0; from < 50; from++) {
                double left = 1;
                for (int x = from - 200; x < 200; x += 50) {
                    const double far = std::hypot(double(r), double(x)) - 0.5;
                    const int64_t at = 300 + int64_t(far);
                    left *= 1 - std::lerp(double(alpha(dot, at, 300)), double(alpha(dot, at + 1, 300)), far - std::floor(far)) / 255.0;
                }
                want += (1 - left) * 255 / 50;
                mean += (alpha(line, 500 + from, 300 - r) + alpha(line, 500 + from, 299 - r)) / 100.0;
            }
            CAPTURE(hard);
            CAPTURE(r);
            CHECK(std::abs(mean - want) < 4);
        }
    }
}

TEST_CASE("a click that slips by a hair is still one dab") {
    for (float hard : {0.0f, 0.5f, 1.0f}) {
        Drawing still, slips;
        click(still, round_tip(100, hard), {200, 200});
        slips.press(round_tip(100, hard), BLACK, 1, {200, 200, {}, 0, START});
        slips.follow({200.3, 200, {}, 0, START + 8 * MS});
        slips.lift();
        CAPTURE(hard);
        for (int64_t y = 120; y < 280; y++) CHECK(std::abs(int(alpha(still, 200, y)) - int(alpha(slips, 200, y))) <= 15);
    }
}

TEST_CASE("a line begins and ends alike, wherever the last dab falls") {
    for (float hard : {0.0f, 0.3f}) for (double end : {500.0, 501.0, 505.0, 512.0, 520.0}) {
        Drawing d;
        drag(d, round_tip(100, hard), BLACK, {100, 200}, {end, 200}, 40);
        for (int out : {30, 50}) {
            CAPTURE(hard);
            CAPTURE(end);
            CAPTURE(out);
            CHECK(std::abs(int(alpha(d, 100 - out, 200)) - int(alpha(d, int64_t(end) + out, 200))) <= 40);
        }
    }
}

TEST_CASE("a weak line has no darker spot at its start") {
    for (float hard : {0.7f, 1.0f}) for (float flow : {0.1f, 0.3f}) {
        Drawing d;
        drag(d, round_tip(100, hard, flow), BLACK, {100, 200}, {600, 200}, 40);
        int most = 0;
        for (int x = 300; x < 400; x++) most = std::max(most, int(alpha(d, x, 200)));
        for (int x = 40; x < 300; x++) {
            CAPTURE(hard);
            CAPTURE(flow);
            CAPTURE(x);
            CHECK(int(alpha(d, x, 200)) <= most + 2);
        }
    }
}

TEST_CASE("flow is what one dab leaves, and builds up along a stroke") {
    Drawing d;
    click(d, round_tip(40, 1, 0.1f), {100, 100});
    CHECK(std::abs(int(alpha(d, 100, 100)) - 26) <= 1);
    // As much as four dabs leave, a quarter of the width apart: 1 - 0.9^4.
    Drawing line;
    drag(line, round_tip(40, 1, 0.1f), BLACK, {50, 100}, {450, 100}, 40);
    for (int x = 150; x < 350; x++) CHECK(std::abs(int(alpha(line, x, 100)) - 88) <= 14);
}

TEST_CASE("one stroke never goes beyond the opacity, and a second one adds to it") {
    Drawing d;
    const Brush b = round_tip(40, 1, 0.33f, 0.33f);
    uint64_t at = START;
    auto scrub = [&] {
        d.press(b, BLACK, 1, {60, 100, {}, 0, at});
        for (int i = 1; i <= 200; i++) d.follow({60.0 + (i % 20 < 10 ? i % 10 : 10 - i % 10) * 12, 100, {}, 0, at += 8 * MS});
        d.lift();
        at += 100 * MS;
    };
    scrub();
    CHECK(std::abs(int(alpha(d, 120, 100)) - 84) <= 1);
    scrub();
    CHECK(std::abs(int(alpha(d, 120, 100)) - 141) <= 2);
}

// Airbrush

TEST_CASE("an airbrush leaves as much as measured, after a click and after two seconds") {
    const Brush spray{basic(Tool::Air), 13, 1, 0, 0, 0.1f};
    auto left = [&](Brush b, int ms) {
        Drawing d;
        d.press(b, BLACK, 1, {30.5, 30.5, {}, 0, START});
        for (int t = 16; t <= ms; t += 16) d.tick(START + uint64_t(t) * MS);
        d.lift();
        return 255 - int(alpha(d, 30, 30));
    };
    CHECK(std::abs(left(spray, 0) - 205) <= 5);
    CHECK(std::abs(left(spray, 2000) - 26) <= 8);
    // Without the airbrush it stays at one dab, however long it is held.
    CHECK(std::abs(left(round_tip(13, 0, 0.1f), 0) - 229) <= 3);
    CHECK(std::abs(left(round_tip(13, 0, 0.1f), 2000) - 229) <= 3);
}

TEST_CASE("an airbrush adds no spots to a line, and goes on for a hand that trembles") {
    const Brush spray{basic(Tool::Air), 100, 1, 0, 0, 0.1f};
    Drawing line;
    line.press(spray, BLACK, 1, {100, 200, {}, 0, START});
    for (int i = 1; i <= 100; i++) {
        line.follow({100 + i * 6.0, 200, {}, 0, START + uint64_t(i) * 8 * MS});
        line.tick(START + uint64_t(i) * 8 * MS);
    }
    line.lift();
    int least = 255, most = 0;
    for (int x = 250; x < 550; x++) {
        least = std::min(least, int(alpha(line, x, 200)));
        most = std::max(most, int(alpha(line, x, 200)));
    }
    CHECK(most - least <= 4);

    Drawing dot;
    dot.press(spray, BLACK, 1, {200, 200, {}, 0, START});
    const int first = [&] { dot.tick(START + MS); return int(alpha(dot, 200, 200)); }();
    for (int i = 1; i <= 250; i++) dot.follow({200 + (i % 2) * 0.4, 200, {}, 0, START + uint64_t(i) * 8 * MS});
    dot.lift();
    CHECK(int(alpha(dot, 200, 200)) > first * 3);
}

TEST_CASE("an airbrush that is drawn slowly and unevenly leaves no blotches") {
    const Brush spray = FRESH[size_t(Tool::Air)];
    for (double speed : {140.0, 155.0, 170.0, 300.0}) {
        Drawing d;
        d.press(spray, BLACK, 1, {200, 300, {}, 0, START});
        double x = 200;
        uint64_t at = START;
        for (int i = 0; x < 1500; i++) {
            at += 8 * MS;
            x += speed * 0.008 * (1 + 0.15 * std::sin(i * 0.0114));
            d.follow({x, 300, {}, 0, at});
            d.tick(at);
        }
        d.lift();
        int least = 255, most = 0;
        for (int64_t px = 400; px < 1300; px++) {
            least = std::min(least, int(alpha(d, px, 300)));
            most = std::max(most, int(alpha(d, px, 300)));
        }
        CAPTURE(speed);
        CHECK(most <= least * 1.3);
    }
}

// The dot of a pen

TEST_CASE("a pen that is pressed down slowly leaves the dot of its hardest press") {
    for (const Brush& b : {Brush{basic(Tool::Ink), 60, 1, 0, 0}, Brush{basic(Tool::Ink), 60, 1, 0, 0.5f}, Brush{basic(Tool::Marker), 60, 1, 0, 0}, Brush{basic(Tool::Air), 60, 1, 0, 0, 0.3f}}) {
        Drawing at_once;
        at_once.press(b, BLACK, 1, {100, 100, 0.6f, 0, START});
        at_once.lift();
        for (int reports : {4, 10}) {
            Drawing slowly;
            slowly.press(b, BLACK, 1, {100, 100, 0.0f, 0, START});
            for (int i = 1; i <= reports; i++) slowly.follow({100, 100, 0.6f * float(i) / float(reports), 0, START + uint64_t(i) * 8 * MS});
            slowly.lift();
            CAPTURE(b.make->name);
            CAPTURE(reports);
            CHECK(alpha(at_once, 100, 100) > 20);
            for (int x = 40; x < 160; x++) CHECK(std::abs(int(alpha(slowly, x, 100)) - int(alpha(at_once, x, 100))) <= 8);
            CHECK(slowly.undo());
            CHECK(slowly.layer().sheet.count() == 0);
        }
    }
}

TEST_CASE("nothing that a pen has painted goes away again while it stays where it is") {
    struct Hold { float from, to, lean_from, lean_to; };
    for (Tool tool : {Tool::Ink, Tool::Pencil, Tool::Marker, Tool::Air})
        for (Hold h : {Hold{0.7f, 0.7f, 30, 40}, {0.7f, 0.7f, 40, 30}, {0.7f, 0.1f, 35, 45}, {0.7f, 0.1f, 50, 60}, {0.1f, 0.9f, 0, 0}, {0.6f, 0.62f, 42, 36}}) {
            Drawing d;
            uint64_t at = START;
            d.press(FRESH[size_t(tool)], BLACK, 1, {100.5, 100.5, h.from, h.lean_from, at});
            auto ink = [&] {
                d.tick(at);
                int sum = 0;
                for (int64_t y = 80; y < 120; y++)
                    for (int64_t x = 80; x < 120; x++) sum += alpha(d, x, y);
                return sum;
            };
            int most = ink();
            for (int i = 1; i <= 50; i++) {
                at += 8 * MS;
                const float t = float(i) / 50;
                d.follow({100.5, 100.5, std::lerp(h.from, h.to, t), std::lerp(h.lean_from, h.lean_to, t), at});
                const int now = ink();
                CAPTURE(int(tool));
                CAPTURE(h.lean_from);
                CAPTURE(i);
                CHECK(now >= most * 0.98);
                most = std::max(most, now);
            }
            d.lift();
        }
}

TEST_CASE("a light tap with a thin pen leaves a mark") {
    for (float size : {1.0f, 1.5f, 2.0f, 3.0f}) for (float hardest : {0.2f, 0.4f, 0.6f, 1.0f}) for (double zoom : {1.0, 4.0}) {
        const Brush b{basic(Tool::Ink), size, 1, 0};
        auto ink = [](const Drawing& d) {
            int sum = 0;
            for (int64_t y = 95; y < 106; y++)
                for (int64_t x = 95; x < 106; x++) sum += alpha(d, x, y);
            return sum;
        };
        Drawing once, tap;
        once.press(b, BLACK, zoom, {100.5, 100.5, hardest, 0, START});
        once.lift();
        tap.press(b, BLACK, zoom, {100.5, 100.5, 0.0f, 0, START});
        for (int i = 1; i <= 16; i++) {
            const float press = hardest * float(std::min(i, 16 - i)) / 8;
            tap.follow({100.5, 100.5, press, 0, START + uint64_t(i) * 5 * MS});
        }
        tap.lift();
        CAPTURE(size);
        CAPTURE(hardest);
        CAPTURE(zoom);
        CHECK(ink(once) > 40);
        CHECK(ink(tap) >= ink(once) * 0.85);
    }
}

TEST_CASE("a tiny mark keeps its form while the pen presses harder") {
    Drawing d;
    const Brush b{basic(Tool::Ink), 1.5f, 1, 0};
    const Point c{100, 100};
    d.press(b, BLACK, 1, {c.x + 1.4, c.y, 0.5f, 0, START});
    for (int i = 1; i <= 32; i++) {
        const double a = i * 6.2832 / 32;
        d.follow({c.x + 1.4 * std::cos(a), c.y + 1.4 * std::sin(a), 0.5f + 0.5f * float(i) / 32, 0, START + uint64_t(i) * 8 * MS});
    }
    d.lift();
    // All around, not only on one side.
    for (auto [x, y] : {Point{101, 100}, {101, 99}, {98, 99}, {98, 100}, {100, 98}, {99, 98}, {100, 101}, {99, 101}}) CHECK(alpha(d, int64_t(x), int64_t(y)) > 90);
}

TEST_CASE("a pen is still as long as it stays within 3 pixels of the window") {
    // It goes some way with little pressure, and then presses hard. How strong is what only a hard dot at the start covers?
    auto start = [](double zoom, float size, double way) {
        Drawing d;
        const Brush b{basic(Tool::Ink), size, 1, 0};
        d.press(b, BLACK, zoom, {200, 200.5, 0.2f, 0, START});
        d.follow({200 + way, 200.5, 0.2f, 0, START + 8 * MS});
        for (int i = 1; i <= 5; i++) d.follow({200 + way + i * way / 10, 200.5, 1.0f, 0, START + uint64_t(1 + i) * 8 * MS});
        d.lift();
        return int(alpha(d, int64_t(200 - double(size) / 2 + way / 3), 200));
    };
    CHECK(start(0.25, 100, 8) > 200);  // 2 pixels of the window
    CHECK(start(8, 10, 2.5) < 60);     // 20 of them
}

TEST_CASE("a pen that stops and presses harder goes on with that pressure at once") {
    Drawing d;
    const Brush b{basic(Tool::Ink), 40, 1, 0};
    d.press(b, BLACK, 1, {100, 100, 0.2f, 0, START});
    d.follow({150, 100, 0.2f, 0, START + 8 * MS});
    d.follow({200, 100, 0.2f, 0, START + 16 * MS});
    d.tick(START + 100 * MS);
    d.follow({200, 100, 1.0f, 0, START + 108 * MS});
    d.follow({280, 100, 1.0f, 0, START + 116 * MS});
    d.follow({360, 100, 1.0f, 0, START + 124 * MS});
    d.lift();
    CHECK(int(alpha(d, 215, 117)) == 255);
    CHECK(int(alpha(d, 160, 110)) == 0);
}

TEST_CASE("an airbrush that was asleep does not make up for all of it") {
    Drawing d;
    d.press({basic(Tool::Air), 40, 1, 0, 0, 0.01f}, BLACK, 1, {100.5, 100.5, {}, 0, START});
    d.tick(START + 3600 * 1000 * MS);
    d.lift();
    CHECK(int(alpha(d, 100, 100)) > 100);
    CHECK(int(alpha(d, 100, 100)) < 200);
}

TEST_CASE("a pen line is as wide at its start as after it") {
    for (float smooth : {0.0f, 0.1f, 0.5f}) for (double step : {4.0, 15.0, 40.0}) {
        Drawing d;
        const Brush b{basic(Tool::Ink), 20, 1, smooth};
        d.press(b, BLACK, 1, {100, 100, 0.0f, 0, START});
        // It lands and is pressed down, then it goes.
        for (int i = 1; i <= 5; i++) d.follow({100, 100, float(i) / 5, 0, START + uint64_t(i) * 8 * MS});
        for (int i = 1; i <= 30; i++) d.follow({100 + i * step, 100, 1.0f, 0, START + uint64_t(i + 5) * 8 * MS});
        d.lift();
        for (int64_t x = 100; x < 200; x++) {
            int wide = 0;
            for (int64_t y = 80; y < 120; y++) wide += alpha(d, x, y) > 127;
            CAPTURE(smooth);
            CAPTURE(step);
            CAPTURE(x);
            CHECK(wide >= 19);
        }
    }
}

// The line

TEST_CASE("a wide hard stroke has a straight edge, without bumps") {
    for (float size : {30.0f, 150.0f, 500.0f}) {
        Drawing d;
        drag(d, round_tip(size, 1), BLACK, {100, 400}, {1000, 400}, 60);
        double least = 1e9, most = 0;
        for (int x = 400; x < 700; x++) {
            const double y = half_way(d, x, 100);
            least = std::min(least, y);
            most = std::max(most, y);
        }
        CAPTURE(size);
        CHECK(most - least < 0.25);
        // And it is as wide as the brush.
        CHECK(std::abs(2 * (400 - (least + most) / 2) - double(size)) < 1.2);
    }
}

TEST_CASE("a soft stroke keeps most of the softness of its tip") {
    auto soft = [](const Drawing& d) {
        int n = 0;
        for (int y = 0; y < 200; y++) n += alpha(d, 300, y) > 25 && alpha(d, 300, y) < 230;
        return n;
    };
    Drawing dab, line;
    click(dab, round_tip(100, 0), {300, 200});
    drag(line, round_tip(100, 0), BLACK, {100, 200}, {500, 200}, 40);
    CHECK(soft(dab) >= 30);
    CHECK(soft(line) >= soft(dab) * 0.65);
}

TEST_CASE("a soft, weak stroke has no bands") {
    Drawing d;
    drag(d, round_tip(400, 0, 1, 0.1f), BLACK, {0, 400}, {1200, 400}, 60);
    // Along the stroke all pixels of a row should be the same, somewhere between two levels.
    double before = 0;
    int between = 0, rows = 0;
    for (int y = 100; y < 400; y++) {
        double sum = 0;
        for (int x = 400; x < 800; x++) sum += alpha(d, x, y);
        const double mean = sum / 400, part = mean - std::floor(mean);
        CHECK(mean >= before - 0.12);
        before = mean;
        if (mean > 1 && mean < 24) rows++, between += part > 0.1 && part < 0.9;
    }
    CHECK(rows > 80);
    CHECK(between > rows * 0.6);
}

TEST_CASE("soft strokes on top of each other do not add up their grain") {
    Drawing d;
    for (uint64_t i = 0; i < 12; i++) drag(d, round_tip(200, 0, 1, 0.07f), 0xc08040, {0, 200}, {800, 200}, 40, START + i * 1000 * MS);
    double sum = 0, squares = 0;
    for (int x = 200; x < 600; x++) {
        const double a = alpha(d, x, 160);
        sum += a;
        squares += a * a;
    }
    const double mean = sum / 400;
    CHECK(std::sqrt(std::max(squares / 400 - mean * mean, 0.0)) < 1.3);
}

TEST_CASE("a flat stroke stays flat") {
    Drawing d;
    drag(d, round_tip(60, 1, 1, 0.45f), 0x204080, {50, 100}, {450, 100}, 40);
    for (int x = 100; x < 400; x++) CHECK(d.pixel(x, 100) == d.pixel(100, 100));
}

// Pressure

TEST_CASE("the width of ink follows the pressure from nothing to all of it") {
    for (float p : {0.25f, 0.5f, 1.0f}) {
        Drawing d;
        draw(d, with(INK, 40), BLACK, p, {{50, 100}, {100, 100}, {150, 100}, {200, 100}});
        CAPTURE(p);
        CHECK(std::abs(double(thickness(d, 125, 50, 150)) - 40 * double(p)) <= 1);
    }
}

TEST_CASE("a mouse presses fully, however fast it goes") {
    for (double step : {1.0, 60.0}) {
        Drawing d;
        drag(d, with(INK, 40), BLACK, {0, 100}, {step * 40, 100}, 40);
        CHECK(std::abs(thickness(d, int64_t(step * 20), 50, 150) - 40) <= 1);
    }
}

// Smoothing

TEST_CASE("the tip trails the hand as far as measured, and catches up when it waits") {
    struct Lag { float smooth; double px; };
    for (Lag lag : {Lag{0.1f, 19}, Lag{0.5f, 78}}) {
        Drawing d;
        uint64_t at = START;
        for (int i = 0; i <= 40; i++, at += 10 * MS) {
            const Touch t{100 + i * 5.0, 199, 1.0f, 0, at};
            if (i == 0) d.press(smooth(INK, lag.smooth), BLACK, 1, t);
            else d.follow(t);
        }
        at -= 10 * MS;
        const double behind = 300 - d.tip()->x;
        CAPTURE(lag.smooth);
        CAPTURE(behind);
        CHECK(std::abs(behind - lag.px) <= lag.px * 0.25);
        // Twelve steps in 600 ms.
        for (int ms = 8; ms <= 600; ms += 8) d.tick(at + uint64_t(ms) * MS);
        const double part = lag.smooth < 0.3f ? 0.31 : 0.066, left = behind * std::pow(1 - part, 12);
        CHECK(std::abs(300 - d.tip()->x - left) < std::max(left * 0.2, 1.0));
        d.lift();
        CHECK(alpha(d, 303, 199) == 255);
    }
}

TEST_CASE("without smoothing the line goes through every place of the hand") {
    Drawing d;
    const std::vector<Point> places = {{50, 50}, {90, 120}, {150, 60}, {210, 130}, {220, 40}, {300, 90}};
    draw(d, with(INK, 6), BLACK, 1.0f, places);
    for (Point p : places) CHECK(alpha(d, int64_t(p.x), int64_t(p.y)) >= 250);
}

TEST_CASE("fast curves are round, though the hand tells few places") {
    Drawing d;
    std::vector<Point> circle;
    for (int i = 0; i <= 12; i++) circle.push_back({300 + 150 * std::cos(i * 0.5236), 300 + 150 * std::sin(i * 0.5236)});
    draw(d, with(INK, 6), BLACK, 1.0f, circle);
    // Half way between two places, a straight line would be 5 pixels inside.
    for (int i = 2; i < 10; i++) {
        const double a = (i + 0.5) * 0.5236;
        CHECK(alpha(d, int64_t(std::floor(300 + 149 * std::cos(a))), int64_t(std::floor(300 + 149 * std::sin(a)))) >= 200);
    }
}

TEST_CASE("a smoothed way is straight between two turns that go opposite ways, and round where it goes on turning") {
    // How far the way is off the straight lines between the places it goes through.
    auto off = [](float smooth, const std::vector<Point>& hand) {
        Trail t({.smooth = smooth}, {hand[0].x, hand[0].y, 1.0f, 0, START});
        std::vector<Link> way{t.tip()};
        std::vector<Point> tips{hand[0]};
        for (size_t i = 1; i < hand.size(); i++) {
            t.follow({hand[i].x, hand[i].y, 1.0f, 0, START + i * 8 * MS}, way);
            tips.push_back({t.tip().x, t.tip().y});
        }
        t.lift(way);
        tips.push_back({t.tip().x, t.tip().y});
        double most = 0;
        for (const Link& l : way) {
            double least = 1e9;
            for (size_t i = 1; i < tips.size(); i++) {
                const Point a = tips[i - 1], u = minus(tips[i], a), v = minus({l.x, l.y}, a);
                const double along = std::clamp((u.x * v.x + u.y * v.y) / (u.x * u.x + u.y * u.y), 0.0, 1.0);
                least = std::min(least, length(minus(v, times(u, along))));
            }
            most = std::max(most, least);
        }
        return most;
    };
    std::vector<Point> zigzag, circle;
    for (int i = 0; i < 12; i++) zigzag.push_back({i * 60.0, i % 2 * 80.0});
    for (int i = 0; i < 24; i++) circle.push_back({200 * std::cos(i * 0.5), 200 * std::sin(i * 0.5)});
    CHECK(off(0.01f, zigzag) < 0.01);
    CHECK(off(0, zigzag) > 1);
    CHECK(off(0.01f, circle) > 1);
}

TEST_CASE("a stroke is the same whenever pictures are made") {
    auto stroke = [](int ticks) {
        Drawing d;
        for (int i = 0; i <= 30; i++) {
            const Touch t{50 + i * 9.0, 100 + 40 * std::sin(i * 0.4), 0.3f + 0.02f * float(i), 0, START + uint64_t(i) * 8 * MS};
            if (i == 0) d.press({basic(Tool::Ink), 20, 0.8f, 0.2f, 0.4f, 0.5f}, 0x3060c0, 1, t);
            else d.follow(t);
            for (int k = 0; k < ticks; k++) d.tick(t.at_ns + uint64_t(k + 1) * MS);
        }
        d.lift();
        return hash_of(d);
    };
    const uint64_t once = stroke(0);
    CHECK(stroke(1) == once);
    CHECK(stroke(6) == once);
}

TEST_CASE("while the hand draws, the line is seen up to where the hand is") {
    // How far the end of the line is behind a hand that goes 6 pixels every 5 ms, in pixels.
    auto behind = [](float smooth) {
        Drawing d;
        double most = 0;
        for (int i = 0; i <= 60; i++) {
            const Touch t{100 + i * 6.0, 100, 1.0f, 0, START + uint64_t(i) * 5 * MS};
            if (i == 0) d.press({basic(Tool::Ink), 10, 1, smooth}, BLACK, 1, t);
            else d.follow(t);
            d.tick(t.at_ns);
            int64_t x = 100;
            while (alpha(d, x, 100) > 127) x++;
            const double end = double(x) - 5;
            CHECK(end < t.x + 1);
            if (i > 30) most = std::max(most, t.x - end);
            if (i > 0) CHECK(std::abs(d.reached()->x - end) < 1.5);
        }
        return most;
    };
    CHECK(behind(0) <= 1);
    CHECK(behind(0.1f) <= 1);
    CHECK(behind(0.25f) <= 1);
    // A lot of smoothing shows as a line that trails the hand.
    CHECK(behind(0.6f) > 40);
}

TEST_CASE("what was only seen for a moment leaves nothing behind") {
    for (const Brush& fresh : FRESH) {
        CAPTURE(fresh.make->name);
        // The hand swings far out between two pictures, into tiles that the line itself never gets to.
        auto stroke = [&](bool pictures) {
            Drawing d;
            stripe(d, with(FULL, 60), RED, 40, 200, 60);
            Brush b = fresh;
            b.size = 12, b.smooth = 0.4f;
            const double places[] = {30, 60, 90, 120, 700, 125, 128, 130, 120, 110, 100};
            uint64_t at = START;
            for (size_t i = 0; i < std::size(places); i++, at += 3 * MS) {
                const Touch t{places[i], 60 + double(i), 0.8f, 0, at};
                if (i == 0) d.press(b, 0x20c040, 1, t);
                else d.follow(t);
                if (pictures) d.tick(at + MS);
            }
            d.lift();
            return d;
        };
        Drawing seen = stroke(true), plain = stroke(false);
        CHECK(hash_of(seen) == hash_of(plain));
        CHECK(seen.layer().sheet.count() == plain.layer().sheet.count());
        CHECK(seen.history().kept() == plain.history().kept());
        for (Key k : seen.layer().sheet.keys()) CHECK(!is_blank(seen.layer().sheet.tile(0, k)->pixels));
    }
}

// Blending, which is Photoshop's Smudge tool

namespace {

constexpr uint32_t WHITE = 0xffffffff, DARK = 0xff000000;

Brush finger(float strength) { return {basic(Tool::Blend), 20, strength, 0, 1, 1}; }

// Black on the left and white on the right of x = 400. Further down, red and blue.
Drawing halves() {
    return painted({256, 256, 768, 600}, [](int64_t x, int64_t y) {
        if (y < 450) return x < 400 ? DARK : WHITE;
        return x < 400 ? 0xff2828c8u : 0xffc82828u;
    });
}

}  // namespace

TEST_CASE("paint is dragged as far as measured, by the strength") {
    Drawing half = halves(), quarter = halves(), weak = halves(), full = halves();
    drag(half, finger(0.5f), 0, {350, 300}, {450, 300}, 20);
    drag(quarter, finger(0.25f), 0, {350, 300}, {450, 300}, 20);
    drag(weak, finger(0.01f), 0, {350, 300}, {450, 300}, 20);
    drag(full, finger(1), 0, {350, 300}, {450, 300}, 20);
    for (int x = 350; x <= 405; x++) CHECK(level(half, x, 300, 0) <= 3);
    CHECK(std::abs(level(half, 419, 300, 0) - 128) <= 10);
    CHECK(level(half, 434, 300, 0) >= 245);
    for (int x = 400; x <= 440; x++) CHECK(level(half, x, 300, 0) + 3 >= level(half, x - 1, 300, 0));
    for (int x = 350; x <= 399; x++) CHECK(level(quarter, x, 300, 0) <= 3);
    CHECK(std::abs(level(quarter, 406, 300, 0) - 128) <= 10);
    for (int x = 403; x < 500; x++) CHECK(level(weak, x, 300, 0) == 255);
    CHECK(level(full, 450, 300, 0) == 0);
}

TEST_CASE("colors mix as measured") {
    Drawing d = halves();
    drag(d, finger(0.5f), 0, {350, 520}, {450, 520}, 20);
    struct Mix { int x, rgb[3]; };
    for (const Mix& m : {Mix{400, {200, 40, 40}}, Mix{410, {191, 40, 48}}, Mix{420, {108, 40, 133}}, Mix{430, {49, 40, 191}}, Mix{440, {42, 40, 197}},
                         Mix{455, {41, 40, 200}}})
        for (int i = 0; i < 3; i++) {
            CAPTURE(m.x);
            CAPTURE(i);
            CHECK(std::abs(level(d, m.x, 520, i * 8) - m.rgb[i]) <= 6);
        }
}

TEST_CASE("paint that is dragged out into nothing fades as measured, and keeps its color") {
    Drawing d = painted({600, 100, 700, 200}, [](int64_t, int64_t) { return 0xff0000ffu; });
    drag(d, finger(0.5f), 0, {650, 150}, {750, 150}, 20);
    for (auto [x, a] : {std::pair{702, 254}, {706, 252}, {710, 239}, {714, 200}, {718, 138}, {722, 77}, {726, 44}, {730, 17}, {735, 3}}) {
        CAPTURE(x);
        CHECK(std::abs(level(d, x, 150, 24) - a) <= 8);
        CHECK(level(d, x, 150, 0) == level(d, x, 150, 24));
    }
}

TEST_CASE("a click with the blending brush changes nothing") {
    Drawing d = halves();
    const uint64_t before = hash_of(d);
    click(d, finger(0.5f), {400, 300});
    CHECK(hash_of(d) == before);
}

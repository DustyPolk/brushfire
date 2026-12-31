// Whether wet paint mixes with what is on the canvas: docs/brush-suite.md, "Wet mix".
#include <algorithm>
#include <cmath>
#include <functional>

#include "doctest.h"
#include "hands.hpp"
#include "paint/numbers.hpp"
#include "recipes.hpp"

using namespace hands;
using namespace recipes;

namespace {

constexpr uint32_t BLUE = 0xff0000;

// Full of paint that never runs out, and it takes on nothing of what it meets.
Recipe loaded(Glaze glaze = Glaze::UniformBlending) {
    Recipe r;
    r.glaze = glaze, r.charge = 1, r.pull = 0;
    return r;
}
// Without any paint of its own.
Recipe mixer(float pull = 0.5f) {
    Recipe r = loaded();
    r.charge = 0, r.pull = pull;
    return r;
}

void draw(Drawing& d, const Recipe& r, float size, uint32_t color, Point from, Point to) {
    std::vector<Point> places;
    const int pieces = int(length(minus(to, from)) / 6) + 1;
    for (int i = 0; i <= pieces; i++) places.push_back(plus(from, times(minus(to, from), double(i) / pieces)));
    hands::draw(d, held(r, size), color, 1.0f, places);
}
// To and fro over all of a box.
void scribble(Drawing& d, const Recipe& r, float size, uint32_t color, Area a) {
    std::vector<Point> places;
    int64_t from = a.x0, to = a.x1;
    for (int64_t y = a.y0; y <= a.y1; y += int64_t(size) / 3, std::swap(from, to))
        for (int i = 0; i <= 20; i++) places.push_back({lerp(double(from), double(to), i / 20.0), double(y)});
    hands::draw(d, held(r, size), color, 1.0f, places);
}
// Paints a box all over, with sharp edges.
void fill(Drawing& d, uint32_t color, Area a) {
    const double x0 = double(a.x0), y0 = double(a.y0), x1 = double(a.x1), y1 = double(a.y1);
    d.select({{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}, Joins::New);
    for (double y = y0; y < y1 + 100; y += 100) stripe(d, with(FULL, 200), color, x0, x1, y);
    d.drop_area();
}

int part_of(uint32_t p, int shift) { return int(p >> shift & 0xff); }
int off(uint32_t a, uint32_t b) {  // how far two pixels are apart, by the channel where it is most
    int most = 0;
    for (int shift = 0; shift < 32; shift += 8) most = std::max(most, std::abs(part_of(a, shift) - part_of(b, shift)));
    return most;
}
// Over how many pixels the stroke gets from hardly anything to nearly all of it, going down from (x, y0).
int softness(const Drawing& d, int64_t x, int64_t y0, int64_t y1) {
    int n = 0;
    for (int64_t y = y0; y < y1; y++) n += alpha(d, x, y) > 12 && alpha(d, x, y) < 243;
    return n;
}

}  // namespace

TEST_CASE("wet paint that takes on nothing covers like dry paint") {
    Recipe wet = loaded(), dry;
    Glaze glaze = Glaze::Uniform;
    float size = 30;
    SUBCASE("with a round tip") { wet.hard = 0.4f, wet.flow = 0.6f; }
    SUBCASE("with a tip of one pixel") { size = 1; }
    SUBCASE("with a round tip, if it goes on beyond the opacity") {
        glaze = Glaze::Intense, wet.glaze = Glaze::IntenseBlending, wet.hard = 0.4f, wet.pressure_opacity = 0.8f;
    }
    SUBCASE("with a picture, a grain, some chance, rims and a second brush") {
        const Recipe all = everything();
        wet.tip = all.tip, wet.rotation = 1, wet.spacing = 0.15f, wet.lateral_jitter = 0.2f, wet.count = 2, wet.pressure_opacity = 0.5f;
        wet.grain = all.grain, wet.grain_moves = true, wet.taper_end = 2, wet.pressure_size = 0.5f;
        wet.wet_edges = 0.3f, wet.burnt_edges = 0.4f, wet.paper = 0.2f, wet.second = all.second;
    }
    dry = wet;
    dry.glaze = glaze;
    auto painted = [&](const Recipe& r) {
        Drawing d;
        stripe(d, faint(with(FULL, 120), 0.8f), 0x60a040, -100, 200, 60);
        Brush b = held(r, size);
        b.opacity = 0.7f;
        for (int i = 0; i <= 60; i++) {
            const Touch t{4.0 * i, 60 + 50 * std::sin(i * 0.2), float(0.5 + 0.4 * std::sin(i * 0.15)), 0, 1'000'000'000 + uint64_t(i) * 8'000'000};
            if (i == 0) d.press(b, RED, 1, t);
            else d.follow(t);
        }
        d.lift();
        return d;
    };
    const Drawing a = painted(wet), b = painted(dry);
    int most = 0, other = 0;
    for (int64_t y = -50; y < 170; y++) for (int64_t x = -50; x < 300; x++) {
        most = std::max(most, off(a.pixel(x, y), b.pixel(x, y)));
        other += off(a.pixel(x, y), b.pixel(x, y)) > 1;
    }
    CHECK(most <= 2);
    CHECK(other <= 20);
}

TEST_CASE("a wet brush runs dry, and sooner the less it holds") {
    int64_t last = 0;
    for (float charge : {0.2f, 0.4f, 0.6f, 0.8f}) {
        CAPTURE(charge);
        Recipe r = loaded();
        r.charge = charge;
        Drawing d;
        draw(d, r, 20, RED, {0, 0}, {3000, 0});
        CHECK(alpha(d, -8, 0) > 250);  // however little there is, it begins with all of it
        int64_t dry = 0;
        while (alpha(d, dry, 0) >= 128) dry++;
        CHECK(dry > last * 3 / 2);
        CHECK(dry < 1500);
        for (int64_t x = 10; x < 2900; x++) REQUIRE(alpha(d, x, 0) <= alpha(d, x - 10, 0) + 2);
        last = dry;
    }
    Drawing d;
    draw(d, loaded(), 20, RED, {0, 0}, {3000, 0});
    CHECK(alpha(d, 2990, 0) == 255);
}

TEST_CASE("wet paint takes color from what it crosses, and drags it along farther the more it pulls") {
    int last = 0;
    for (float pull : {0.25f, 0.5f, 0.75f, 1.0f}) {
        CAPTURE(pull);
        Recipe r = loaded();
        r.pull = pull;
        Drawing d;
        fill(d, BLUE, {100, 0, 160, 100});
        draw(d, r, 40, RED, {0, 50}, {600, 50});
        CHECK(d.pixel(50, 50) == 0xff0000ff);  // before it comes there it is as red as ever
        int dragged = 0;
        for (int64_t x = 180; x < 600; x++) {
            dragged += part_of(d.pixel(x, 50), 16);
            CHECK(alpha(d, x, 50) == 255);
        }
        CHECK(dragged > last + 500);
        // The color changes by and by, where the band begins and ends as well.
        for (int64_t x = 60; x < 600; x++) REQUIRE(off(d.pixel(x, 50), d.pixel(x + 1, 50)) <= 20);
        last = dragged;
    }
}

// The upper half of the brush is on paint right away, and the lower one a little later.
TEST_CASE("a stroke has no streak of the first color where the brush was set down on it") {
    Drawing d;
    fill(d, BLUE, {-60, 0, 30, 50});
    fill(d, BLUE, {30, 0, 150, 100});
    fill(d, 0x00ffff, {150, 0, 600, 100});
    draw(d, mixer(0.9f), 40, RED, {0, 50}, {550, 50});
    int most = 0;
    for (int64_t x = 200; x < 550; x++) most = std::max(most, off(d.pixel(x, 40), d.pixel(x, 60)));
    CHECK(most <= 8);
}

TEST_CASE("a stroke changes its color as fast at its sides, where the tip is torn, as in its middle") {
    Recipe r = mixer();
    r.tip = picture(64, 64, [](double, double y) { return std::abs(y) > 0.93 ? 0.005 : 1.0; });
    Drawing d;
    fill(d, BLUE, {-60, 0, 100, 100});
    fill(d, 0x00ffff, {100, 0, 600, 100});
    draw(d, r, 64, RED, {0, 50}, {550, 50});
    for (int64_t y : {21, 79}) {
        CAPTURE(y);
        int most = 0;
        for (int64_t x = 100; x < 500; x++) most = std::max(most, off(d.pixel(x, y), d.pixel(x, 50)));
        CHECK(most <= 8);
    }
}

TEST_CASE("a brush without paint mixes what is there, and leaves as much of it as there was") {
    Drawing d;
    fill(d, RED, {0, 0, 150, 300});
    fill(d, BLUE, {150, 0, 300, 300});
    const uint64_t state = d.history().state();
    scribble(d, mixer(), 50, 0x00ff00, {60, 60, 240, 240});
    CHECK(d.history().state() == state + 1);
    int mixed = 0;
    for (int64_t y = 0; y < 300; y++) for (int64_t x = 0; x < 300; x++) {
        const uint32_t p = d.pixel(x, y);
        REQUIRE(part_of(p, 24) == 255);
        REQUIRE(std::abs(part_of(p, 0) + part_of(p, 16) - 255) <= 2);
        REQUIRE(part_of(p, 8) == 0);
        mixed += part_of(p, 0) > 60 && part_of(p, 16) > 60;
    }
    CHECK(mixed > 10'000);
}

TEST_CASE("a brush without paint does nothing on an empty canvas") {
    for (float blur : {0.0f, 1.0f}) for (float jitter : {0.0f, 1.0f}) {
        Recipe r = mixer();
        r.blur = blur, r.wetness_jitter = jitter;
        Drawing d;
        draw(d, r, 50, RED, {0, 0}, {900, 300});
        hands::draw(d, held(r, 50), RED, 1.0f, {{0, 0}});
        CHECK(d.history().state() == 0);
        CHECK(d.layer().sheet.count() == 0);
    }
}

TEST_CASE("a click with a brush without paint leaves everything as it is") {
    Drawing d;
    fill(d, RED, {0, 0, 150, 300});
    const uint64_t hash = hash_of(d);
    hands::draw(d, held(mixer(), 50), BLUE, 1.0f, {{145, 100}});
    CHECK(hash_of(d) == hash);
}

TEST_CASE("a color stays what it is, however often wet paint of the same color goes over it") {
    Drawing d;
    fill(d, 0x3080c0, {0, 0, 300, 300});
    Recipe r = loaded();
    r.charge = 0.5f, r.pull = 0.8f, r.dilution = 0.5f, r.blur = 0.5f, r.wetness_jitter = 0.5f, r.hard = 0.2f, r.flow = 0.6f;
    for (int i = 0; i < 6; i++) scribble(d, r, 40, 0x3080c0, {60, 60, 240, 240});
    for (int64_t y = 0; y < 300; y++) for (int64_t x = 0; x < 300; x++) REQUIRE(off(d.pixel(x, y), 0xff3080c0) <= 1);
}

TEST_CASE("where wet paint is thin it is clear, and neither dark nor gray") {
    Drawing d;
    Recipe r = loaded();
    r.charge = 0.3f, r.pull = 0.8f, r.dilution = 0.5f, r.blur = 0.5f, r.hard = 0;
    scribble(d, r, 40, 0x4080ff, {0, 0, 200, 200});
    draw(d, r, 40, 0x4080ff, {20, -100}, {180, 400});
    int thin = 0;
    for (int64_t y = -150; y < 450; y++) for (int64_t x = -100; x < 300; x++) {
        const uint32_t p = d.pixel(x, y);
        const int a = part_of(p, 24);
        thin += a > 0 && a < 128;
        REQUIRE(std::abs(part_of(p, 0) - a) <= 2);
        REQUIRE(std::abs(part_of(p, 8) - a * 0x80 / 255.0) <= 2);
        REQUIRE(std::abs(part_of(p, 16) - a * 0x40 / 255.0) <= 2);
    }
    CHECK(thin > 5000);
}

TEST_CASE("wet paint that adds up evenly never covers more than the opacity, and the other one goes on") {
    // The most that is covered anywhere by a stroke that crosses itself many times.
    auto most = [](Glaze glaze, float opacity, float pressure) {
        Recipe r = loaded(glaze);
        r.pressure_opacity = 1, r.blur = 0.3f;
        Drawing d;
        std::vector<Point> places;
        for (int i = 0; i < 100; i++) places.push_back({100 + 60 * std::sin(i * 0.3), 100 + 60 * std::sin(i * 0.23)});
        hands::draw(d, faint(held(r, 40), opacity), RED, pressure, places);
        uint32_t out = 0;
        for (int64_t y = 0; y < 200; y++) for (int64_t x = 0; x < 200; x++) out = std::max(out, alpha(d, x, y));
        return out;
    };
    CHECK(most(Glaze::UniformBlending, 0.5f, 1) == doctest::Approx(128).epsilon(0.01));
    CHECK(most(Glaze::UniformBlending, 1, 0.5f) == doctest::Approx(128).epsilon(0.01));
    CHECK(most(Glaze::IntenseBlending, 0.5f, 1) == doctest::Approx(128).epsilon(0.01));  // the slider holds for both
    CHECK(most(Glaze::IntenseBlending, 1, 0.5f) > 250);
}

TEST_CASE("the more water is in the paint, the more of the canvas shows through") {
    uint32_t last = 256;
    for (float dilution : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
        Recipe r = loaded();
        r.dilution = dilution;
        Drawing d;
        draw(d, r, 40, RED, {0, 0}, {400, 0});
        CHECK(alpha(d, 200, 0) == doctest::Approx(255 * (1 - dilution)).epsilon(0.02));
        CHECK(alpha(d, 200, 0) < last);
        last = alpha(d, 200, 0);
    }
}

TEST_CASE("the less sticks to the canvas, the clearer the stroke, and a dot is as strong as a line") {
    uint32_t last = 0;
    for (float attack : {0.2f, 0.4f, 0.6f, 0.8f, 1.0f}) {
        CAPTURE(attack);
        Recipe r = loaded();
        r.attack = attack;
        Drawing d;
        draw(d, r, 40, RED, {0, 0}, {400, 0});
        CHECK(alpha(d, 200, 0) >= last + 15);
        last = alpha(d, 200, 0);
        hands::draw(d, held(r, 40), RED, 1.0f, {{0, 200}});
        CHECK(double(alpha(d, 0, 200)) == doctest::Approx(double(last)).epsilon(0.15));
    }
    CHECK(last == 255);
}

TEST_CASE("a dot of thin paint is as clear as a line, also if the paint runs") {
    for (float blur : {0.0f, 0.3f}) {
        CAPTURE(blur);
        Recipe r = loaded();
        r.dilution = 0.6f, r.blur = blur;
        Drawing d;
        draw(d, r, 100, RED, {0, 0}, {600, 0});
        hands::draw(d, held(r, 100), RED, 1.0f, {{0, 300}});
        CHECK(double(alpha(d, 0, 300)) == doctest::Approx(double(alpha(d, 300, 0))).epsilon(0.1));
    }
}

TEST_CASE("wet paint runs into what is around it by its blur, on all sides of a stroke and of a dot") {
    int last[] = {-1, -1, -1};
    for (float blur : {0.0f, 0.3f, 0.6f, 1.0f}) {
        CAPTURE(blur);
        Recipe r = loaded();
        r.blur = blur;
        Drawing d;
        draw(d, r, 60, RED, {0, 0}, {0, 400});
        draw(d, r, 60, RED, {200, 0}, {400, 0});
        hands::draw(d, held(r, 60), RED, 1.0f, {{200, 200}});
        const int now[] = {softness(d, 300, 0, 100), softness(d, 0, 400, 500), softness(d, 200, 200, 300)};
        for (int i = 0; i < 3; i++) {
            CHECK(now[i] >= last[i] + 3);
            last[i] = now[i];
        }
    }
    CHECK(last[0] > 20);
}

TEST_CASE("blur softens what is there also without any paint") {
    Drawing d;
    fill(d, RED, {0, 0, 150, 300});
    fill(d, BLUE, {150, 0, 300, 300});
    Recipe r = mixer(0);
    r.blur = 0.5f;
    draw(d, r, 60, RED, {150, 80}, {150, 220});
    for (int64_t x = 0; x < 299; x++) {
        REQUIRE(off(d.pixel(x, 150), d.pixel(x + 1, 150)) <= 50);
        REQUIRE(alpha(d, x, 150) == 255);
    }
}

TEST_CASE("grade makes the marks of the tip stand out, or smooths them") {
    const Picture hairs = picture(64, 64, [](double, double y) { return 0.35 + 0.3 * std::sin(y * 25); });
    auto marks = [&](float grade) {
        Recipe r = loaded();
        r.tip = hairs, r.rotation = 1, r.spacing = 0.3f, r.grade = grade;
        Drawing d;
        draw(d, r, 64, RED, {0, 0}, {300, 0});
        uint32_t most = 0, least = 255;
        for (int64_t y = -20; y < 20; y++) most = std::max(most, alpha(d, 150, y)), least = std::min(least, alpha(d, 150, y));
        return double(least) / most;
    };
    CHECK(marks(-1) > marks(-0.5f) + 0.05);
    CHECK(marks(-0.5f) > marks(0) + 0.05);
    CHECK(marks(0) > marks(0.5f) + 0.05);
    CHECK(marks(0.5f) > marks(1) + 0.05);
}

TEST_CASE("wetness jitter leaves patches that go over into each other") {
    Recipe r = loaded();
    r.dilution = 0.5f, r.wetness_jitter = 1;
    Drawing d;
    draw(d, r, 40, RED, {0, 0}, {2000, 0});
    uint32_t most = 0, least = 255;
    for (int64_t x = 0; x < 2000; x++) {
        most = std::max(most, alpha(d, x, 0)), least = std::min(least, alpha(d, x, 0));
        REQUIRE(off(d.pixel(x, 0), d.pixel(x + 1, 0)) <= 30);
    }
    CHECK(most > 220);
    CHECK(least < 40);
}

TEST_CASE("where a wet stroke has fallen off, the canvas is as it was") {
    Drawing d;
    fill(d, BLUE, {0, 0, 1200, 60});
    Recipe r = loaded();
    r.pull = 0.5f, r.fall_off = 0.9f;
    draw(d, r, 30, RED, {20, 30}, {1180, 30});
    CHECK(part_of(d.pixel(20, 30), 0) > 100);
    CHECK(d.pixel(1100, 30) == 0xffff0000);
}

// The first two stamps are a millionth of a pixel apart.
TEST_CASE("a wet stroke that gets thinner at both ends is shown at once, though the hand has hardly moved" * doctest::timeout(5)) {
    Recipe r = loaded();
    r.taper_start = 0.001f, r.taper_end = 30, r.taper_size = 0.5f;
    Drawing d;
    d.press(held(r, 100), BLUE, 1, {0, 0, 1.0f, 0, 0});
    for (int i = 1; i <= 5; i++) d.follow({0.01 * i, 0, 1.0f, 0, uint64_t(i)}), d.tick(uint64_t(i));
    d.lift();
    CHECK(alpha(d, 0, 0) > 200);
}

TEST_CASE("a wet stroke is the same with every compiler") {
    auto print = [](Glaze glaze, const std::function<void(Recipe&)>& change) {
        Recipe r = everything_wet();
        r.glaze = glaze;
        change(r);
        Drawing d;
        stripe(d, faint(with(FULL, 120), 0.8f), 0x60a040, -100, 200, 60);
        draw(d, r, 40, 0x2080e0, {-60, 20}, {240, 110});
        return hash_of(d);
    };
    CHECK(print(Glaze::UniformBlending, [](Recipe&) {}) == 18309130451720460663u);
    CHECK(print(Glaze::IntenseBlending, [](Recipe& r) { r.tip = {}, r.roundness = 1, r.grade = -0.5f, r.hard = 0.5f; }) == 10247867595830607892u);
}

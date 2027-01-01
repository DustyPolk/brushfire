// Whether a brush with any tip can blend, and rubs with that tip: docs/brush-suite.md, "Blending".
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>

#include "doctest.h"
#include "hands.hpp"
#include "paint/numbers.hpp"
#include "recipes.hpp"

using namespace hands;
using namespace recipes;

namespace {

constexpr uint32_t BLUE = 0xff0000;
constexpr uint64_t MS = 1'000'000, START = 1'000'000'000;

// Red to the left of x = 200 and blue to the right of it, both solid.
Drawing red_and_blue() {
    Drawing d;
    auto fill = [&](uint32_t color, double from, double to) {
        d.select({{from, 0}, {to, 0}, {to, 300}, {from, 300}}, Joins::New);
        for (double y : {0.0, 100.0, 200.0, 300.0}) stripe(d, with(FULL, 200), color, from, to, y);
    };
    fill(RED, 0, 200), fill(BLUE, 200, 1400);
    d.drop_area();
    return d;
}

Recipe blend(Picture tip, float opacity = 0.8f) {
    Recipe r;
    r.does = Does::Blend, r.tip = std::move(tip), r.opacity = opacity;
    return r;
}

// A straight line with a pen, from the red into the blue. It is pressed as hard as `press` says for the parts of its way.
template <class F> void drag(Drawing& d, const Recipe& r, float size, Point from, Point to, F press, bool shown = true) {
    constexpr int PIECES = 100;
    for (int i = 0; i <= PIECES; i++) {
        const double t = double(i) / PIECES;
        const Touch touch{lerp(from.x, to.x, t), lerp(from.y, to.y, t), float(press(t)), 0, START + uint64_t(i) * 8 * MS};
        if (i == 0) d.press(held(r, size), 0x00ff00, 1, touch);
        else d.follow(touch);
        if (shown) d.tick(touch.at_ns + 4 * MS);
    }
    d.lift();
}
void drag(Drawing& d, const Recipe& r, float size, Point from, Point to) { drag(d, r, size, from, to, [](double) { return 1.0; }); }

int red(const Drawing& d, int64_t x, int64_t y) { return int(d.pixel(x, y) & 0xff); }
// How much red has got into the blue.
double dragged(const Drawing& d, int64_t from = 200, int64_t to = 1400) {
    double sum = 0;
    for (int64_t y = 0; y < 300; y++) for (int64_t x = from; x < to; x++) sum += red(d, x, y) / 255.0;
    return sum;
}

const Picture DISC = picture(64, 64, [](double x, double y) { return std::hypot(x, y) < 0.9 ? 1.0 : 0.0; });
const Picture HAIRS = picture(64, 64, [](double, double y) { return std::sin(y * 25) > 0.3 ? 1.0 : 0.0; });

}  // namespace

TEST_CASE("a brush with a picture for its tip blends only where the picture is") {
    const Picture upper = picture(64, 64, [](double, double y) { return y < 0 ? 1.0 : 0.0; });
    Drawing d = red_and_blue();
    const Drawing before = red_and_blue();
    drag(d, blend(upper), 60, {150, 150}, {260, 150});
    for (int64_t y = 0; y < 300; y++) for (int64_t x = 0; x < 400; x++) {
        const bool inside = y >= 123 && y < 147 && x >= 205 && x < 215, near = y >= 118 && y < 152;
        if (inside) REQUIRE(red(d, x, y) > 50);
        if (!near) REQUIRE(d.pixel(x, y) == before.pixel(x, y));
    }
}

TEST_CASE("a brush with hairs leaves streaks when it blends") {
    Recipe r = blend(HAIRS);
    r.rotation = 1;
    Drawing d = red_and_blue();
    drag(d, r, 60, {150, 150}, {400, 150});
    int most = 0, least = 255;
    for (int64_t y = 125; y < 175; y++) most = std::max(most, red(d, 210, y)), least = std::min(least, red(d, 210, y));
    CHECK(most > 100);
    CHECK(least < 5);
}

TEST_CASE("whatever tip it has, a brush that blends adds no color and leaves as much paint as there was") {
    Recipe r = blend(BLOT);
    r.angle_jitter = 1, r.lateral_jitter = 0.4f, r.count = 2, r.size_jitter = 0.5f, r.pressure_size = 1, r.taper_end = 2;
    SUBCASE("in one color") {}
    SUBCASE("though it would vary its color if it painted") {
        r.stamp_hue = r.stamp_darkness = r.wet_edges = r.burnt_edges = 1, r.tone = Tone::Multiply;
    }
    Drawing d = red_and_blue();
    // The tip gets larger under way, and there it has something with it, too.
    drag(d, r, 80, {120, 150}, {500, 150}, [](double t) { return 0.1 + 0.9 * std::abs(std::sin(t * 9)); });
    int mixed = 0;
    for (int64_t y = 0; y < 300; y++) for (int64_t x = 0; x < 700; x++) {
        const uint32_t p = d.pixel(x, y);
        REQUIRE((p & 0xff00ff00) == 0xff000000);
        REQUIRE(std::abs(int(p & 0xff) + int(p >> 16 & 0xff) - 255) <= 2);
        mixed += red(d, x, y) > 60 && red(d, x, y) < 200;
    }
    CHECK(mixed > 1000);
}

TEST_CASE("a brush of any tip that blends does nothing where nothing is, and nothing with a click") {
    Drawing d;
    drag(d, blended(), 50, {0, 0}, {900, 400});
    CHECK(d.history().state() == 0);
    CHECK(d.layer().sheet.count() == 0);
    d = red_and_blue();
    const uint64_t hash = hash_of(d), state = d.history().state();
    hands::draw(d, held(blended(), 50), BLACK, 1.0f, {{200, 150}});
    CHECK(hash_of(d) == hash);
    CHECK(d.history().state() == state);
}

TEST_CASE("a brush drags as much paint along with any spacing") {
    auto much = [](float spacing, float opacity) {
        Recipe r = blend(DISC, opacity);
        r.angle_jitter = 1, r.spacing = spacing;
        Drawing d = red_and_blue();
        drag(d, r, 60, {120, 150}, {1300, 150});
        return dragged(d);
    };
    for (float opacity : {0.5f, 0.9f}) {
        const double usual = much(0.05f, opacity);
        CAPTURE(usual);
        for (float spacing : {0.02f, 0.1f, 0.2f}) CHECK(much(spacing, opacity) == doctest::Approx(usual).epsilon(0.02));
    }
}

TEST_CASE("a brush leaves no copies of an edge in what it drags, however wide its gaps are") {
    const Picture soft = picture(64, 64, [](double x, double y) { return std::max(1 - std::hypot(x, y), 0.0); });
    for (float spacing : {0.05f, 0.1f, 0.25f}) {
        CAPTURE(spacing);
        Recipe r = blend(soft);
        r.angle_jitter = 1, r.spacing = spacing;
        Drawing d = red_and_blue();
        drag(d, r, 160, {120, 150}, {700, 150});
        int jump = 0;
        for (int64_t x = 206; x < 600; x++) jump = std::max(jump, std::abs(red(d, x, 150) - red(d, x - 1, 150)));
        CHECK(jump < 4);
    }
}

TEST_CASE("the stronger a brush blends, the farther it drags the paint, but not for ever") {
    double last = 0;
    for (float opacity : {0.2f, 0.4f, 0.6f, 0.8f, 1.0f}) {
        Drawing d = red_and_blue();
        drag(d, blend(HAIRS, opacity), 40, {120, 150}, {1300, 150});
        CHECK(dragged(d) > last * 1.2 + 10);
        CHECK(dragged(d, 1000) < 100);
        last = dragged(d);
    }
}

TEST_CASE("less flow and less pressure blend more softly") {
    auto much = [](float flow, double press) {
        Recipe r = blend(DISC);
        r.flow = flow, r.pressure_opacity = 0.5f;
        Drawing d = red_and_blue();
        drag(d, r, 60, {120, 150}, {500, 150}, [&](double) { return press; });
        return dragged(d);
    };
    CHECK(much(0.05f, 1) < 0.8 * much(1, 1));
    CHECK(much(1, 0.3) < 0.8 * much(1, 1));
    CHECK(much(0.05f, 1) > 10);
}

TEST_CASE("the flow has a slider in every brush that blends but the plain round one") {
    CHECK(has_flow(blend(DISC)));
    Recipe soft = *basic(Tool::Air);
    soft.does = Does::Blend;
    CHECK(has_flow(soft));
    CHECK_FALSE(has_flow(*basic(Tool::Blend)));
}

TEST_CASE("blending with a tip of its own is shown up to the hand") {
    Recipe r = blend(DISC);
    r.smooth = 0.2f;
    Drawing d = red_and_blue();
    const Drawing before = red_and_blue();
    uint64_t at = START;
    d.press(held(r, 40), BLACK, 1, {150, 150, 1.0f, 0, at});
    for (int x = 150; x <= 250; x += 10) d.follow({double(x), 150, 1.0f, 0, at += 8 * MS});
    d.tick(at);
    CHECK(d.pixel(262, 150) != before.pixel(262, 150));
    d.lift();
}

TEST_CASE("a large tip that blends leaves nothing where it was only shown") {
    auto pixels = [](float angle, float grows, bool shown) {
        Recipe r = blend(SQUARE);
        r.angle = angle, r.pressure_size = grows;
        Drawing d = red_and_blue();
        drag(d, r, 300, {100, 100}, {400, 100}, [](double t) { return 0.2 + 0.8 * t; }, shown);
        return hash_of(d);
    };
    CHECK(pixels(0, 0, true) == pixels(0, 0, false));
    CHECK(pixels(45, 1, true) == pixels(45, 1, false));
}

TEST_CASE("blending with a grain is the same however often it is shown, also when it comes from where nothing is") {
    auto pixels = [](bool shown) {
        // With such a grain it counts how often the tip was at a place, whether there was paint on it or not.
        Recipe r = blend(DISC);
        r.grain = GRAIN, r.grain_cut = Cut::HardMix, r.smooth = 0.4f;
        Drawing d = red_and_blue();
        // There is nothing to the left of x = 0. It comes from there, and goes back.
        constexpr int PIECES = 60;
        for (int i = 0; i <= PIECES; i++) {
            const Touch touch{60 - 160 * std::cos(i * 2 * std::numbers::pi / PIECES), 150, 1.0f, 0, START + uint64_t(i) * 8 * MS};
            if (i == 0) d.press(held(r, 60), BLACK, 1, touch);
            else d.follow(touch);
            if (shown) d.tick(touch.at_ns);
        }
        d.lift();
        return hash_of(d);
    };
    CHECK(pixels(true) == pixels(false));
}

TEST_CASE("each setting of a brush that blends does something, or the table says why it does not") {
    auto pixels = [](const Recipe& r) {
        Drawing d = red_and_blue();
        d.press(fresh(std::make_shared<const Recipe>(r)), RED, Seen(1, 0.5, true), {150, 100, 0.5f, 45, START, 0.1f, 0.3f});
        for (int i = 1; i <= 30; i++) {
            const float pressure = 0.5f + 0.01f * float(i);
            d.follow({150 + 4.0 * i, 100 + 0.1 * i * i, pressure, 45, START + uint64_t(i) * 20 * MS, 0.1f, 0.3f});
        }
        d.lift();
        return hash_of(d);
    };
    // The one that everybody begins with blends like a finger, unless one of its settings needs more than that.
    for (const Recipe& r : {blended(), *basic(Tool::Blend)}) {
        const uint64_t was = pixels(r);
        for (const Setting& s : settings()) {
            const std::string_view key = s.key;
            if (key == "does" || key == "mouse_pressure" || key.starts_with("least_") || key.starts_with("most_")) continue;
            CAPTURE(key);
            const float value = s.get(r);
            const double place = place_of(s, value);
            Recipe other = r;
            if (s.unit == Unit::Choice) s.set(other, value < s.most ? value + 1 : 0);
            else if (s.unit == Unit::Switch) s.set(other, 1 - value);
            else s.set(other, value_at(s, place > 0.5 ? place - 0.45 : place + 0.45));
            const bool same = pixels(other) == was, idle = s.idle(r) != nullptr;
            CHECK(same == idle);
        }
    }
}

TEST_CASE("a stroke that blends is the same with every compiler") {
    Drawing d = red_and_blue();
    drag(d, blended(), 40, {150, 120}, {340, 170});
    CHECK(hash_of(d) == 14403473559485316964u);
}

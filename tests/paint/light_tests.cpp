// Pictures that are light and shade on the paint: docs/brush-suite.md, "Light and shade".
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>

#include "hands.hpp"
#include "recipes.hpp"

using namespace hands;
using namespace recipes;

namespace {

constexpr uint32_t PAINT = 0x3080c0;  // red 192, green 128, blue 48

Picture even(uint8_t v) { return std::make_shared<const Gray>(32, 32, std::vector<uint8_t>(32 * 32, v)); }
// All of it is one number, but for a frame of nothing.
Picture thing(uint8_t v) {
    return picture(64, 64, [&](double x, double y) { return std::max(std::abs(x), std::abs(y)) < 0.9 ? v / 255.0 : 0.0; });
}

// What is in the middle of a stroke on an empty canvas.
uint32_t middle(const Recipe& r) {
    Drawing d;
    hands::draw(d, held(r, 60), PAINT, 1.0f, {{-60, 0}, {0, 0}, {60, 0}});
    return d.pixel(0, 0);
}
// But for a hair: a grain without contrast is a little flatter than its picture.
bool is(uint32_t pixel, int red, int green, int blue, int alpha = 255) {
    const int want[] = {red, green, blue, alpha};
    for (int i = 0; i < 4; i++) if (std::abs(int(channel(pixel, i * 8)) - want[i]) > 5) return false;
    return true;
}

}  // namespace

TEST_CASE("a grain makes the paint lighter where it is bright and darker where it is dark, and leaves no holes") {
    for (const bool moves : {false, true}) {
        CAPTURE(moves);
        auto shown = [&](uint8_t v, float light) {
            Recipe r;
            r.grain = even(v), r.grain_moves = moves, r.grain_depth = 0, r.grain_light = light;
            return middle(r);
        };
        CHECK(is(shown(0, 0), 192, 128, 48));
        CHECK(is(shown(128, 1), 192, 128, 48));
        CHECK(is(shown(255, 1), 255, 255, 255));
        CHECK(is(shown(0, 1), 0, 0, 0));
        CHECK(is(shown(191, 1), 224, 192, 152));  // half of the way to white
        CHECK(is(shown(64, 1), 96, 64, 24));
        CHECK(is(shown(255, 0.5f), 224, 192, 152));
        CHECK(is(shown(0, 0.5f), 96, 64, 24));
    }
}

TEST_CASE("brightness, contrast and inversion count for the light of a grain") {
    Recipe r;
    r.grain = even(191), r.grain_depth = 0, r.grain_light = 1;
    r.grain_inverted = true;
    CHECK(is(middle(r), 96, 64, 24));
    r.grain_inverted = false, r.grain_brightness = -0.5f;
    CHECK(is(middle(r), 96, 64, 24));
    r.grain_brightness = 0, r.grain_contrast = 1;
    CHECK(is(middle(r), 255, 255, 255));
}

TEST_CASE("in a tip with light a quarter is black, and what is brighter goes to white, but all of it is solid") {
    auto shown = [](uint8_t v, float light) {
        Recipe r;
        r.tip = thing(v), r.tip_light = light, r.glaze = Glaze::Light;
        return middle(r);
    };
    CHECK(is(shown(64, 1), 0, 0, 0));
    CHECK(is(shown(159, 1), 192, 128, 48));
    CHECK(is(shown(255, 1), 255, 255, 255));
    CHECK(is(shown(255, 0.5f), 224, 192, 152));
    // Below a quarter is the edge.
    CHECK(is(shown(32, 1), 0, 0, 0, 128));
    // Without light its numbers say how much paint there is. A quarter of the light makes it as solid as all of it.
    CHECK(is(shown(159, 0), 192 * 159 / 255, 128 * 159 / 255, 48 * 159 / 255, 159));
    CHECK((shown(159, 0.1f) >> 24) > 180);
    CHECK((shown(159, 0.1f) >> 24) < 210);
    CHECK((shown(159, 0.25f) >> 24) == 255);
}

TEST_CASE("light and shade are the same with every compiler") {
    auto print = [](const std::function<void(Recipe&)>& change) {
        Recipe r = everything();
        change(r);
        Drawing d;
        stripe(d, faint(with(FULL, 120), 0.8f), 0x60a040, -100, 200, 60);
        hands::draw(d, held(r, 40), 0x2080e0, 0.8f, {{-60, 20}, {40, 90}, {140, 50}, {240, 110}});
        return hash_of(d);
    };
    CHECK(print([](Recipe& r) { r.tip_light = 0.7f, r.grain_light = 0.4f; }) == 5592620578180316367u);
    CHECK(print([](Recipe& r) { r.tip_light = 0.1f, r.grain_moves = false, r.grain_light = 0.8f; }) == 2675553220854076864u);
    CHECK(print([](Recipe& r) { r.tip = {}, r.roundness = 1, r.grain_light = 1; }) == 9933630753171050356u);
}

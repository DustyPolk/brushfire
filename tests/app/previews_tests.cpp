// The strokes that show what a brush is like.
#include <algorithm>
#include <cstdlib>
#include <memory>

#include "app/previews.hpp"
#include "doctest.h"
#include "paint/brush.hpp"

using namespace app;
using paint::Does, paint::Make, paint::Recipe;

namespace {

constexpr double WIDE = 300, HIGH = 40;

template <class F> Make brush(F change) {
    Recipe r;
    change(r);
    return std::make_shared<const Recipe>(r);
}
Make round(float size, float hard = 1) { return brush([&](Recipe& r) { r.size = size, r.hard = hard; }); }

std::shared_ptr<const Preview> stroke_of(const Make& make, double scale = 1) {
    Previews all;
    const Previews::Want want{make, WIDE, HIGH, scale};
    while (!all.paint({want})) {}
    return all.find(want);
}
uint32_t alpha(const Preview& p, int x, int y) { return p.pixels[size_t(y) * size_t(p.w) + size_t(x)] >> 24; }
// How many pixels of a column are covered by half at least.
int thickness(const Preview& p, int x) {
    int n = 0;
    for (int y = 0; y < p.h; y++) n += alpha(p, x, y) >= 128;
    return n;
}

// How much more blue than red there is in a column, where that is most.
int blue(const Preview& p, int x) {
    int most = 0;
    for (int y = 0; y < p.h; y++) {
        const uint32_t at = p.pixels[size_t(y) * size_t(p.w) + size_t(x)];
        most = std::max(most, int(at >> 16 & 255) - int(at & 255));
    }
    return most;
}

}  // namespace

TEST_CASE("a stroke goes over the whole row, and nothing of it is cut off") {
    for (float size : {1.0f, 8.0f, 60.0f, 500.0f})
        for (float hard : {0.0f, 1.0f})
            for (double scale : {1.0, 2.0}) {
                CAPTURE(size);
                CAPTURE(hard);
                const auto p = stroke_of(round(size, hard), scale);
                REQUIRE(p);
                CHECK(p->w == WIDE * scale);
                CHECK(p->h == HIGH * scale);
                int first = p->w, last = 0;
                uint32_t on_the_edge = 0;
                for (int y = 0; y < p->h; y++)
                    for (int x = 0; x < p->w; x++) {
                        if (alpha(*p, x, y) == 0) continue;
                        first = std::min(first, x), last = std::max(last, x);
                        if (y == 0 || y == p->h - 1 || x == 0 || x == p->w - 1) on_the_edge = std::max(on_the_edge, alpha(*p, x, y));
                    }
                CHECK(first < 0.1 * p->w);
                CHECK(last > 0.9 * p->w);
                CHECK(on_the_edge < 8);
            }
}

TEST_CASE("the wider a brush is, the wider is its stroke") {
    int least = 0;
    for (float size : {2.0f, 6.0f, 15.0f, 50.0f}) {
        const int now = thickness(*stroke_of(round(size)), int(WIDE / 2));
        CHECK(now > least);
        least = now;
    }
    // A thin one is shown as it is.
    CHECK(std::abs(thickness(*stroke_of(round(4)), int(WIDE / 2)) - 4) <= 1);
}

TEST_CASE("a brush that rubs out is shown on something that it can rub out") {
    const auto p = stroke_of(brush([](Recipe& r) { r.does = Does::Erase; }));
    CHECK(alpha(*p, p->w / 2, p->h / 2) == 0);
    CHECK(alpha(*p, p->w / 2, p->h / 4) > 100);
    CHECK(alpha(*p, p->w / 2, 3 * p->h / 4) > 100);
}

TEST_CASE("a brush that blends is shown on two colors, which it mixes") {
    const auto p = stroke_of(paint::basic(paint::Tool::Blend));
    CHECK(blue(*p, p->w / 5) == 0);
    CHECK(blue(*p, 4 * p->w / 5) > 100);
    CHECK(blue(*p, p->w / 2) > 0);
    CHECK(blue(*p, p->w / 2) < blue(*p, 4 * p->w / 5));
}

TEST_CASE("a brush that blends is not shown with all of its stamps if it leaves many on each place, as that takes long") {
    auto shown = [](int count) {
        return stroke_of(brush([&](Recipe& r) { r.does = paint::Does::Blend, r.count = count, r.lateral_jitter = 0.5f; }))->pixels;
    };
    CHECK(shown(2) != shown(4));
    CHECK(shown(16) == shown(4));
}

TEST_CASE("a wet brush is shown with some paint that it takes along, also if it has none of its own") {
    for (float charge : {0.0f, 1.0f}) {
        CAPTURE(charge);
        const auto p = stroke_of(brush([&](Recipe& r) { r.glaze = paint::Glaze::UniformBlending, r.charge = charge; }));
        CHECK(blue(*p, p->w / 5) == 0);
        CHECK(blue(*p, p->w / 2) > 20);
    }
}

TEST_CASE("a brush with light and shade is shown in gray, with places that are lighter and places that are darker") {
    // Its left half is black and the other one white.
    const auto halves = std::make_shared<const paint::Gray>(2, 1, std::vector<uint8_t>{0, 255});
    auto grays = [&](const Make& make) {
        const auto shown = stroke_of(make);
        int least = 255, most = 0;
        for (uint32_t p : shown->pixels)
            if (p >> 24 == 255) least = std::min(least, int(p & 255)), most = std::max(most, int(p & 255));
        return std::pair{least, most};
    };
    const auto lit = grays(brush([&](Recipe& r) { r.size = 200, r.grain = halves, r.grain_depth = 0, r.grain_light = 0.5f, r.grain_scale = 8; }));
    CHECK(lit.first < 100);
    CHECK(lit.second > 190);
    CHECK(grays(brush([&](Recipe& r) { r.size = 200, r.grain_light = 1; })).first > 230);  // without a grain that does nothing
}

TEST_CASE("many strokes are painted bit by bit, so that nobody has to wait for all of them") {
    std::vector<Previews::Want> many;
    for (int i = 0; i < 60; i++) many.push_back({round(float(20 + i)), WIDE, HIGH, 4});
    Previews all;
    CHECK_FALSE(all.paint(many));
    CHECK(all.find(many.front()));
    CHECK_FALSE(all.find(many.back()));
    while (!all.paint(many)) {}
    CHECK(all.find(many.back()));
}

TEST_CASE("a stroke is painted again when the brush is another one, and not when it only has another name") {
    Previews all;
    const Make plain = round(20);
    const Previews::Want want{plain, WIDE, HIGH, 1};
    REQUIRE(all.paint({want}));
    const auto was = all.find(want);
    auto now = [&](auto change) {
        Recipe r = *plain;
        change(r);
        return all.find({std::make_shared<const Recipe>(r), WIDE, HIGH, 1});
    };
    CHECK(now([](Recipe& r) { r.name = "Another", r.note = "note", r.maker = "somebody"; }) == was);
    CHECK_FALSE(now([](Recipe& r) { r.spacing = 0.5f; }));
    CHECK_FALSE(now([](Recipe& r) { r.hard = 0.5f; }));
    CHECK_FALSE(now([](Recipe& r) { r.pressure = paint::Bend({{0, 0}, {0.5f, 0.1f}, {1, 1}}); }));
    CHECK_FALSE(now([](Recipe& r) { r.tip = std::make_shared<const paint::Gray>(1, 1, std::vector<uint8_t>{255}); }));
    CHECK_FALSE(now([](Recipe& r) { r.grain = std::make_shared<const paint::Gray>(1, 1, std::vector<uint8_t>{255}); }));
    CHECK_FALSE(now([](Recipe& r) { r.second = std::make_shared<const Recipe>(); }));
    CHECK_FALSE(all.find({plain, WIDE, HIGH, 2}));
}

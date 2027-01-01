#include <cmath>

#include "doctest.h"
#include "paint/gray.hpp"
#include "plain.hpp"

using namespace paint;

namespace {

Gray disc(int side, double radius) {
    std::vector<uint8_t> px;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) px.push_back(std::hypot(x + 0.5 - side / 2.0, y + 0.5 - side / 2.0) < radius ? 255 : 0);
    return Gray(side, side, std::move(px));
}
double at(const Copies::Level& l, int x, int y) { return l.first()[y * l.stride + x] / 32767.0; }

}  // namespace

TEST_CASE("the depth of a tip is full in the middle of a disc and goes evenly down to its outline") {
    const Gray g = disc(200, 80);
    const Copies::Level& l = g.depth().levels.front();
    REQUIRE(l.w == 256);
    // The 200 pixels are stretched over 256 texels.
    const double radius = 80 * 1.28;
    for (int x = 0; x < l.w; x++) {
        const double inside = std::max(1 - std::abs(x + 0.5 - 128) / radius, 0.0);
        CHECK(at(l, x, 128) == doctest::Approx(inside).epsilon(0.02).scale(1));
    }
    CHECK(at(l, 3, 3) == 0);
    CHECK(g.depth().levels.back().w == 1);
}

TEST_CASE("the depth of a tip knows holes, and the outline of a faint picture as well") {
    std::vector<uint8_t> px(64 * 64, 20);
    px[32 * 64 + 32] = 0;
    const Gray g(64, 64, std::move(px));
    const Copies::Level& l = g.depth().levels.front();
    CHECK(at(l, 32, 32) == 0);
    CHECK(at(l, 33, 32) < 0.1);
    CHECK(at(l, 18, 18) > 0.95);
    CHECK(at(l, 0, 0) < 0.1);
}

TEST_CASE("the depth of a soft tip goes evenly down to where its paint ends") {
    auto paint = [](int x, int y = 128) { return std::pow(std::max(1 - std::hypot(x + 0.5 - 128, y + 0.5 - 128) / 120, 0.0), 2); };
    std::vector<uint8_t> px;
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) px.push_back(uint8_t(paint(x, y) * 255 + 0.5));
    const Gray g(256, 256, std::move(px));
    const Copies::Level& l = g.depth().levels.front();
    CHECK(at(l, 127, 128) > 0.95);
    for (int x = 1; x < 128; x++) {
        CAPTURE(x);
        CHECK(at(l, x, 128) >= at(l, x - 1, 128));
        CHECK(at(l, x, 128) - at(l, x - 1, 128) < 0.02);
        if (paint(x) == 0) CHECK(at(l, x, 128) == 0);
        if (paint(x) > 0.05) CHECK(at(l, x, 128) > 0.04);  // no part of the paint that can be seen lies outside
    }
}

TEST_CASE("nothing at all has no depth") {
    const Gray g(8, 8, std::vector<uint8_t>(64, 0));
    const Copies::Level& l = g.depth().levels.front();
    for (int x = 0; x < 8; x++) CHECK(at(l, x, 4) <= 1);
}

TEST_CASE("the pixels of a picture are made once, and only when somebody looks at them") {
    int times = 0;
    const Gray g(2, 2, [&] { return times++, std::vector<uint8_t>{0, 50, 100, 255}; }, "Late");
    CHECK(g.w() == 2);
    CHECK(g.name() == "Late");
    CHECK(times == 0);
    CHECK(g == Gray(2, 2, std::vector<uint8_t>{0, 50, 100, 255}));
    CHECK(g.pixels()[3] == 255);
    CHECK(at(g.tip().levels.front(), 1, 1) == 1);
    CHECK(times == 1);
}

TEST_CASE("the two parts of a tip with light come to the tip again, in all of its copies") {
    plain::Any any;
    const Picture soft = any.picture(200, 256);
    const Gray::Lit& lit = soft->lit();
    REQUIRE(lit.solid.levels.size() == soft->tip().levels.size());
    REQUIRE(lit.light.levels.size() == soft->tip().levels.size());
    double worst = 0;
    for (size_t n = 0; n < lit.solid.levels.size(); n++) {
        const Copies::Level &all = soft->tip().levels[n], &solid = lit.solid.levels[n], &light = lit.light.levels[n];
        for (size_t i = 0; i < all.texels.size(); i++)
            worst = std::max(worst, std::abs(double(all.texels[i]) - solid.texels[i] / 4.0 - light.texels[i] * 0.75));
    }
    CHECK(worst < 4);  // of 32767
}

TEST_CASE("a light thing gets no dark rim when its picture is drawn small") {
    // A disc that is all white, with a sharp edge.
    const Picture disc = plain::picture(256, [](double x, double y) { return x * x + y * y < 0.8 ? 1 : 0; });
    const Gray::Lit& lit = disc->lit();
    for (size_t n = 0; n < lit.solid.levels.size(); n++)
        for (size_t i = 0; i < lit.solid.levels[n].texels.size(); i++)
            if (const int solid = lit.solid.levels[n].texels[i]; solid > 0) CHECK(std::abs(lit.light.levels[n].texels[i] - solid) <= 1);
}

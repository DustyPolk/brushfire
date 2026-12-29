// Some strokes and numbers, byte for byte, so that every compiler gives the same pixels and a change to them is seen.
#include "doctest.h"
#include "paint/grain.hpp"
#include "paint/stroke.hpp"
#include "prints.hpp"

using namespace paint;

namespace {

constexpr uint32_t COLOR = 0x2040ff;

// Nine touches along a bend.
void draw(Sheet& sheet, Brush brush, bool pen, uint32_t color = COLOR, float tilt = 0, bool locked = false) {
    const Point places[] = {{40, 60}, {60, 50}, {85, 48}, {110, 60}, {130, 85}, {140, 115}, {150, 140}, {175, 150}, {210, 145}};
    const float presses[] = {.2f, .4f, .6f, .8f, 1, .9f, .7f, .5f, .3f};
    std::optional<Stroke> stroke;
    for (int i = 0; i < 9; i++) {
        Touch t{places[i].x, places[i].y, {}, tilt, 1'000'000'000 + uint64_t(i) * 8'000'000};
        if (pen) t.pressure = presses[i];
        if (i == 0) {
            stroke.emplace(brush, color, locked, 1.0, t, paper_grain(), sheet);
            stroke->touch_down();
        } else stroke->follow(t);
        stroke->rest(t.at_ns + 4'000'000);
        stroke->show();
    }
    stroke->lift();
    stroke->finish();
}

Brush fresh(Tool t) { return FRESH[size_t(t)]; }

}  // namespace

TEST_CASE("the reference numbers of the paper and the pencil's side") {
    CHECK(height(0, 0, 11) == 0.21180111f);
    CHECK(height(1, 0, 11) == 0.68419486f);
    CHECK(height(5, 7, 23) == 0.099251986f);
    CHECK(height(31, 31, 47) == 0.8227523f);
    const auto& grain = paper_grain();
    REQUIRE(grain.size() == size_t(AREA));
    CHECK(grain[0] == 0.4734901f);
    CHECK(grain[1] == 0.6783812f);
    CHECK(grain[255] == 0.6681488f);
    CHECK(grain[256] == 0.3881988f);
    CHECK(grain[12345] == 0.42413938f);
    CHECK(grain[65535] == 0.43167874f);
    CHECK(side_at(30) == 0);
    CHECK(side_at(40) == 0.25925925f);
    CHECK(side_at(45) == 0.5f);
    CHECK(side_at(60) == 1);
}

TEST_CASE("each of these strokes comes out bit for bit as before") {
    Sheet s;
    SUBCASE("ink, pen") { draw(s, fresh(Tool::Ink), true); CHECK(print_of(s) == Print{8674412434310857561u, 1, 232216, {39, 52, 212, 147}}); }
    SUBCASE("ink, mouse") { draw(s, fresh(Tool::Ink), false); CHECK(print_of(s) == Print{4351621479898201858u, 1, 419947, {34, 51, 216, 151}}); }
    SUBCASE("pencil, pen") { draw(s, fresh(Tool::Pencil), true); CHECK(print_of(s) == Print{16126640537111770574u, 1, 69119, {40, 52, 211, 146}}); }
    SUBCASE("pencil, mouse") { draw(s, fresh(Tool::Pencil), false); CHECK(print_of(s) == Print{4720424804601710147u, 1, 180374, {38, 54, 212, 147}}); }
    SUBCASE("pencil, pen, tilt 60") { draw(s, fresh(Tool::Pencil), true, COLOR, 60); CHECK(print_of(s) == Print{17518445907123280632u, 1, 31495, {34, 42, 219, 155}}); }
    SUBCASE("marker, pen") { draw(s, fresh(Tool::Marker), true); CHECK(print_of(s) == Print{5903821265418242546u, 1, 1072901, {18, 33, 232, 167}}); }
    SUBCASE("marker, mouse") { draw(s, fresh(Tool::Marker), false); CHECK(print_of(s) == Print{1877047942062601214u, 1, 1045931, {18, 35, 232, 167}}); }
    SUBCASE("airbrush, pen") { draw(s, fresh(Tool::Air), true); CHECK(print_of(s) == Print{8088299074460576482u, 7, 1452049, {-92, -82, 337, 274}}); }
    SUBCASE("airbrush, mouse") { draw(s, fresh(Tool::Air), false); CHECK(print_of(s) == Print{776867463353841868u, 7, 2739391, {-97, -81, 342, 281}}); }
    SUBCASE("over a marker") {
        draw(s, {Tool::Marker, 60, 1, 0}, true);
        CHECK(print_of(s) == Print{17574938484425834809u, 1, 4253954, {8, 16, 242, 182}});
        SUBCASE("eraser, pen") { draw(s, fresh(Tool::Eraser), true); CHECK(print_of(s) == Print{3103893515892044494u, 1, 2692655, {8, 16, 242, 182}}); }
        SUBCASE("eraser, mouse") { draw(s, fresh(Tool::Eraser), false); CHECK(print_of(s) == Print{2489896204629488705u, 1, 2166898, {8, 16, 242, 182}}); }
        SUBCASE("marker, then blend") {
            draw(s, {Tool::Marker, 20, 1, 0}, true, 0xff4020);
            CHECK(print_of(s) == Print{15561929026119696839u, 1, 4253954, {8, 16, 242, 182}});
            draw(s, fresh(Tool::Blend), true);
            CHECK(print_of(s) == Print{6121077124599830530u, 1, 4252980, {8, 14, 246, 184}});
        }
    }
    SUBCASE("ink on a locked layer") {
        draw(s, {Tool::Marker, 30, 0.5f, 0}, true);
        draw(s, {Tool::Ink, 20, 1, 0}, true, 0xff4020, 0, true);
        CHECK(print_of(s) == Print{11712959456511389758u, 1, 975850, {23, 31, 227, 167}});
    }
}

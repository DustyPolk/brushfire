// The strokes of the present app, byte for byte (24.1 and 24.2).
#include "doctest.h"
#include "paint/grain.hpp"
#include "paint/stroke.hpp"
#include "prints.hpp"

using namespace paint;

namespace {

constexpr uint32_t COLOR = 0x2040ff;

// The nine touches of section 24.2.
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

TEST_CASE("the reference numbers of the paper and the brushes (24.1)") {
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
    CHECK(trail_of(true, 0.25f) == Trail{15.425, 9.625, 74.5});
    CHECK(trail_of(false, 1) == Trail{120, 60, 250});
    CHECK(pressure_at(0) == 1);
    CHECK(pressure_at(1) == 0.95181805f);
    CHECK(pressure_at(2.5) == 0.6683948f);
    CHECK(pressure_at(9) == 0.28f);
}

TEST_CASE("each stroke of 24.2 is the one of the present app") {
    Sheet s;
    SUBCASE("ink, pen") { draw(s, fresh(Tool::Ink), true); CHECK(print_of(s) == Print{305924594475975007u, 1, 275616, {38, 52, 212, 147}}); }
    SUBCASE("ink, mouse") { draw(s, fresh(Tool::Ink), false); CHECK(print_of(s) == Print{15991938814096054833u, 1, 235826, {38, 53, 213, 148}}); }
    SUBCASE("pencil, pen") { draw(s, fresh(Tool::Pencil), true); CHECK(print_of(s) == Print{10424526758396890500u, 1, 132715, {39, 47, 211, 148}}); }
    SUBCASE("pencil, mouse") { draw(s, fresh(Tool::Pencil), false); CHECK(print_of(s) == Print{17670596857097325713u, 1, 51636, {39, 50, 211, 147}}); }
    SUBCASE("pencil, pen, tilt 60") { draw(s, fresh(Tool::Pencil), true, COLOR, 60); CHECK(print_of(s) == Print{5839247281335296257u, 1, 100876, {36, 36, 217, 157}}); }
    SUBCASE("marker, pen") { draw(s, fresh(Tool::Marker), true); CHECK(print_of(s) == Print{8151073492149353948u, 1, 1159263, {20, 30, 230, 167}}); }
    SUBCASE("marker, mouse") { draw(s, fresh(Tool::Marker), false); CHECK(print_of(s) == Print{7145627749770697544u, 1, 1117281, {20, 31, 230, 165}}); }
    SUBCASE("airbrush, pen") { draw(s, fresh(Tool::Air), true); CHECK(print_of(s) == Print{7602064288752157116u, 5, 1001636, {-25, -22, 275, 218}}); }
    SUBCASE("airbrush, mouse") { draw(s, fresh(Tool::Air), false); CHECK(print_of(s) == Print{10052437658768965185u, 5, 1172333, {-31, -21, 276, 217}}); }
    SUBCASE("over a marker") {
        draw(s, {Tool::Marker, 60, 1, 0}, true);
        CHECK(print_of(s) == Print{5681413291339566951u, 1, 4051582, {10, 20, 240, 176}});
        SUBCASE("eraser, pen") { draw(s, fresh(Tool::Eraser), true); CHECK(print_of(s) == Print{11669662993198249463u, 1, 2162892, {10, 20, 240, 176}}); }
        SUBCASE("eraser, mouse") { draw(s, fresh(Tool::Eraser), false); CHECK(print_of(s) == Print{6551803777604082565u, 1, 1573968, {10, 20, 240, 176}}); }
        SUBCASE("marker, then blend") {
            draw(s, {Tool::Marker, 20, 1, 0}, true, 0xff4020);
            CHECK(print_of(s) == Print{1818370081350698560u, 1, 4051582, {10, 20, 240, 176}});
            draw(s, fresh(Tool::Blend), true);
            CHECK(print_of(s) == Print{7346380975925391611u, 1, 4051582, {10, 20, 240, 176}});
        }
    }
    SUBCASE("ink on a locked layer") {
        draw(s, {Tool::Marker, 30, 0.5f, 0}, true);
        draw(s, {Tool::Ink, 20, 1, 0}, true, 0xff4020, 0, true);
        CHECK(print_of(s) == Print{16570469162937565615u, 1, 937687, {25, 35, 225, 162}});
    }
}

// How values of settings are written, and how typed ones are understood.
#include "app/values.hpp"
#include "doctest.h"

using namespace app;
using paint::setting;

TEST_CASE("values are written with their units, and only with as many digits as they need") {
    CHECK(written(*setting("spacing"), 0.35f) == "35%");
    CHECK(written(*setting("spacing"), 0.025f) == "2.5%");
    CHECK(written(*setting("spacing"), 3) == "300%");
    CHECK(written(*setting("pressure_size"), -0.1f) == "−10%");
    CHECK(written(*setting("pressure_size"), -0.0001f) == "0%");
    CHECK(written(*setting("angle"), -90) == "−90°");
    CHECK(written(*setting("size"), 30) == "30 px");
    CHECK(written(*setting("grain_scale"), 1.5f) == "1.5×");
    CHECK(written(*setting("grain_scale"), 0.05f) == "0.05×");
    CHECK(written(*setting("taper_start"), 12) == "12×");
    CHECK(written(*setting("count"), 3) == "3");
}

TEST_CASE("what is typed is understood with and without a unit, a comma or a sign") {
    const paint::Setting& part = *setting("fall_off");
    CHECK(understood(part, "35") == 0.35f);
    CHECK(understood(part, "35 %") == 0.35f);
    CHECK(understood(part, " 35,5% ") == 0.355f);
    CHECK(understood(part, "35.5") == 0.355f);
    CHECK(understood(part, ".5") == 0.005f);
    const paint::Setting& sway = *setting("pressure_size");
    CHECK(understood(sway, "-10") == -0.1f);
    CHECK(understood(sway, "−10%") == -0.1f);
    CHECK(understood(sway, "+10") == 0.1f);
    CHECK(understood(*setting("angle"), "-45°") == -45);
    CHECK(understood(*setting("size"), "30px") == 30);
    CHECK(understood(*setting("grain_scale"), "1,5x") == 1.5f);
}

TEST_CASE("what is no number means nothing, and what is too much goes to the limit") {
    const paint::Setting& part = *setting("fall_off");
    for (const char* text : {"", " ", "%", "-", ".", "abc", "3a", "1.2.3", "1 2", "--3", "1e3"}) CHECK_FALSE(understood(part, text));
    CHECK(understood(part, "250") == 1);
    CHECK(understood(part, "-5") == 0);
    CHECK(understood(*setting("spacing"), "0") == 0.01f);
    CHECK(understood(*setting("size"), "99999999999999999999999999999999999999999999") == 500);
}

TEST_CASE("whatever a slider stops at can be typed again as it is written") {
    for (const paint::Setting& s : paint::settings())
        for (int i = 0; i <= 200; i++) {
            const float value = snapped(s, double(paint::value_at(s, i / 200.0)));
            const auto again = understood(s, written(s, value));
            REQUIRE(again);
            CHECK(*again == value);
        }
}

TEST_CASE("the wheel goes from one end of any setting to the other, and back") {
    for (const paint::Setting& s : paint::settings()) {
        float value = s.least;
        int steps = 0;
        for (; value < s.most && steps < 1000; steps++) {
            const float next = moved(s, value, 1);
            REQUIRE(next > value);
            value = next;
        }
        CHECK(value == s.most);
        for (; value > s.least && steps > -1000; steps--) {
            const float next = moved(s, value, -1);
            REQUIRE(next < value);
            value = next;
        }
        CHECK(value == s.least);
    }
}

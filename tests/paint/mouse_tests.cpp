// The pressure that is made up for a mouse, which has none.
#include <cmath>
#include <vector>

#include "doctest.h"
#include "hands.hpp"
#include "paint/drawing.hpp"

using namespace paint;
using hands::thickness;

namespace {

// As wide as it is pressed.
Brush brush(float mouse_pressure) {
    Recipe r;
    r.pressure_size = 1, r.mouse_pressure = mouse_pressure;
    Brush b = fresh(std::make_shared<const Recipe>(r));
    b.size = 40;
    return b;
}

constexpr double FAR = 1500;

// Goes to the right at so many pixels per millisecond, with a report every 4 ms.
void go(Drawing& d, const Brush& b, double speed, std::optional<float> pressure = {}, bool pictures = false, double zoom = 1) {
    uint64_t at = 1'000'000'000;
    d.press(b, hands::BLACK, zoom, {0, 0, pressure, 0, at});
    for (double x = 0; x < FAR;) {
        x = std::min(x + speed * 4, FAR), at += 4'000'000;
        d.follow({x, 0, pressure, 0, at});
        if (pictures) d.tick(at + 1'000'000);
    }
    d.lift();
}
int wide(double speed, float mouse_pressure, int64_t x = 1200, double zoom = 1) {
    Drawing d;
    go(d, brush(mouse_pressure), speed, {}, false, zoom);
    return thickness(d, x, -30, 30);
}

}  // namespace

TEST_CASE("slow strokes of a mouse press hard and fast ones lightly, if the brush wants that") {
    CHECK(wide(0.2, 1) >= 36);
    CHECK(wide(2.5, 1) <= 24);
    CHECK(wide(2.5, 1) >= 16);
    CHECK(wide(10, 1) <= 16);
    CHECK(wide(2.5, 0.5f) > wide(2.5, 1));
    CHECK(wide(2.5, 0) == 40);
}

TEST_CASE("the speed of a mouse counts as it is on the screen") {
    CHECK(std::abs(wide(2, 1, 1200, 2) - wide(4, 1)) <= 1);
}

TEST_CASE("a mouse sets off lightly, but a dot of it is as big as the brush") {
    CHECK(wide(0.2, 1, 2) <= 24);
    Drawing d;
    d.press(brush(1), hands::BLACK, 1, {0, 0, {}, 0, 1'000'000'000});
    for (int i = 1; i < 30; i++) d.follow({i % 3 - 1.0, 0, {}, 0, 1'000'000'000 + uint64_t(i) * 8'000'000});
    d.lift();
    CHECK(thickness(d, 0, -30, 30) >= 40);
}

TEST_CASE("a pen presses as it does, whatever is made up for a mouse") {
    Drawing with, without;
    go(with, brush(1), 1, 0.7f);
    go(without, brush(0), 1, 0.7f);
    CHECK(print_of(with.layer().sheet) == print_of(without.layer().sheet));
}

TEST_CASE("a stroke of a mouse is the same whether it was seen while it was drawn or not") {
    for (double speed : {0.3, 2.0, 9.0}) {
        Drawing seen, unseen;
        go(seen, brush(1), speed, {}, true);
        go(unseen, brush(1), speed);
        CHECK(print_of(seen.layer().sheet) == print_of(unseen.layer().sheet));
    }
}

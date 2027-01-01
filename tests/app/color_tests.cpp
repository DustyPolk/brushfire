// The two colors: the one that is painted with, and the second one that brushes can vary toward.
#include <algorithm>

#include "app/acting.hpp"
#include "app/studio.hpp"

using namespace app;
using paint::Recipe;

namespace {

constexpr uint32_t RED = 0xff0000, BLUE = 0x0000ff;

// What is on the canvas in the middle of a stroke across it, 0xRRGGBB. The canvas is left as it was.
uint32_t stroke_color(App& a) {
    drag(a, 300, 400, 500, 400);
    const uint32_t out = swapped(a.drawing.layer().sheet.pixel(400, 400) & 0xffffff);
    a.drawing.undo();
    return out;
}

// A brush that paints with the second color as far as it is pressed.
std::string add_two_colored(App& a) {
    Recipe r;
    r.name = "Two colored";
    r.pressure_second = 1;
    return a.library.add(r, a.library.sets().front().id);
}

}  // namespace

TEST_CASE("the second color begins as white, and X swaps it with the one that is painted with") {
    App a = small();
    CHECK(a.second.rgb() == 0xffffff);
    a.choose(RED);
    CHECK(stroke_color(a) == RED);
    plain(a, 'x');
    CHECK(stroke_color(a) == 0xffffff);
    CHECK(a.second.rgb() == RED);
    plain(a, 'x');
    CHECK(stroke_color(a) == RED);
}

TEST_CASE("a click on the pair of colors swaps them, and the rest of the panel changes the first one") {
    App a = small();
    a.choose(RED);
    click_on(a, Panel::Colors, {What::Swap});
    CHECK(a.color.rgb() == 0xffffff);
    CHECK(a.second.rgb() == RED);
    click_on(a, Panel::Colors, {What::Swatch, 0});
    CHECK(a.color.rgb() == SWATCHES[0]);
    CHECK(a.second.rgb() == RED);
}

TEST_CASE("a brush that varies toward the second color shows both, and follows a swap") {
    App a = small();
    a.choose(BLUE);
    plain(a, 'x');
    a.choose(RED);
    a.take(add_two_colored(a));
    CHECK(stroke_color(a) == BLUE);
    plain(a, 'x');
    CHECK(stroke_color(a) == RED);
    // Half as hard is half of the way.
    Hand h = hand(300, 300, 0);
    h.pressure = 0.5f;
    a.press(Button::Left, h);
    a.release(Button::Left, h);
    const uint32_t mixed = swapped(a.drawing.layer().sheet.pixel(300, 300) & 0xffffff);
    CHECK((mixed >> 16) > 60);
    CHECK((mixed & 255) > 60);
}

TEST_CASE("the second color is not among the recent ones, and fill takes the first") {
    App a = small();
    a.choose(RED);
    a.take(add_two_colored(a));
    stroke_color(a);
    CHECK(a.recent == std::vector<uint32_t>{RED});
    take(a, paint::Tool::Ink);
    click_on(a, Panel::Brushes, Spot::draws(Draws::Rectangle));
    drag(a, 300, 300, 500, 500);
    a.drawing.settle();
    click_on(a, Panel::Brushes, Spot::draws(Draws::Fill));
    click(a, 400, 400);
    CHECK(swapped(a.drawing.layer().sheet.pixel(400, 400) & 0xffffff) == RED);
}

TEST_CASE("the pad of the studio paints with both colors") {
    App a = small();
    a.choose(BLUE);
    plain(a, 'x');
    a.choose(RED);
    a.take(add_two_colored(a));
    a.change_brush(a.in_hand);
    REQUIRE(a.studio);
    Pad& pad = a.studio->pad;
    for (uint64_t now = 1; pad.is_busy(); now++) a.tick(now * 1'000'000);
    bool blue = false;
    const auto all = pad.drawing.bounds();
    REQUIRE(all);
    for (int64_t y = all->y0; y < all->y1; y += 2)
        for (int64_t x = all->x0; x < all->x1; x += 2) blue = blue || pad.drawing.layer().sheet.pixel(x, y) == 0xffff0000;
    CHECK(blue);
}

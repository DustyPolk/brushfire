// Erasing and blending with the brush in the hand, which stays what it is in the library.
#include "app/acting.hpp"
#include "app/studio.hpp"

using namespace app;
using paint::Does;
using paint::Tool;

namespace {

void shift(App& a, uint32_t key) {
    a.key(key, {.shift = true}, false);
    a.key_up(key, {});
}

void stroke(App& a) { drag(a, 300, 400, 500, 400); }

// With some paint on the canvas, and the ink in the hand.
App painted() {
    App a = small();
    take(a, Tool::Marker);
    stroke(a);
    take(a, Tool::Ink);
    set(a, Tool::Ink).size = 20;
    return a;
}

uint32_t pixel(const App& a, int64_t x, int64_t y) { return a.drawing.layer().sheet.pixel(x, y); }

// Red to the left of x 400 and blue to the right of it.
App two_colors() {
    App a = small();
    set(a, Tool::Marker).opacity = 1;
    take(a, Tool::Marker);
    a.choose(0xff0000);
    drag(a, 300, 400, 380, 400);
    a.choose(0x0000ff);
    drag(a, 420, 400, 500, 400);
    take(a, Tool::Ink);
    set(a, Tool::Ink).size = 40;
    return a;
}

}  // namespace

TEST_CASE("Shift+E makes the brush in the hand rub out, and paint again") {
    App a = painted();
    REQUIRE(paints_at(a, 400, 400));
    shift(a, 'e');
    stroke(a);
    CHECK_FALSE(paints_at(a, 400, 400));
    CHECK(paints_at(a, 400, 415));  // the ink is half as wide as the marker
    CHECK(a.in_hand == id_of(Tool::Ink));
    a.drawing.undo();
    CHECK(paints_at(a, 400, 400));
    shift(a, 'e');
    drag(a, 300, 600, 500, 600);
    CHECK(paints_at(a, 400, 600));
}

TEST_CASE("U makes the brush in the hand blend, and one of the two is on at a time") {
    App a = two_colors();
    const uint32_t blue = pixel(a, 440, 400);
    plain(a, 'u');
    drag(a, 340, 400, 460, 400);
    CHECK(pixel(a, 440, 400) != blue);
    CHECK(paints_at(a, 440, 400));
    CHECK(a.recent == std::vector<uint32_t>{0x0000ff, 0xff0000});
    a.drawing.undo();
    CHECK(pixel(a, 440, 400) == blue);
    shift(a, 'e');
    drag(a, 340, 400, 460, 400);
    CHECK_FALSE(paints_at(a, 440, 400));
}

TEST_CASE("the icons in the title of the Brush panel do the same as the keys") {
    App a = painted();
    click_on(a, Panel::Brushes, Spot::borrow(Does::Erase));
    CHECK(a.wielded().make->does == Does::Erase);
    click_on(a, Panel::Brushes, Spot::borrow(Does::Blend));
    CHECK(a.wielded().make->does == Does::Blend);
    click_on(a, Panel::Brushes, Spot::borrow(Does::Blend));
    CHECK(a.wielded().make->does == Does::Paint);
}

TEST_CASE("the library and the pinned brushes are as they were after rubbing out with a brush") {
    App a = painted();
    const paint::Brush before = a.brush();
    const std::vector<std::string> pins = a.library.pins();
    shift(a, 'e');
    stroke(a);
    CHECK(a.brush() == before);
    CHECK_FALSE(a.library.find(a.in_hand)->is_changed());
    CHECK(a.library.pins() == pins);
    CHECK(a.library.count() == paint::shipped_brushes().size());
}

TEST_CASE("taking another brush ends it, but taking the same one again does not") {
    App a = painted();
    shift(a, 'e');
    plain(a, '1');
    CHECK(a.wielded().make->does == Does::Erase);
    plain(a, '2');
    CHECK(a.wielded().make->does == Does::Paint);
    plain(a, '1');
    CHECK(a.wielded().make->does == Does::Paint);
    plain(a, 'u');
    plain(a, 'e');
    CHECK(a.brush().make->does == Does::Erase);
    plain(a, 'e');
    CHECK(a.in_hand == id_of(Tool::Ink));
    CHECK(a.wielded().make->does == Does::Paint);
}

TEST_CASE("choosing a color ends it, as whoever does that wants to paint") {
    App a = painted();
    uint64_t swatch = 8;
    for (const Does does : {Does::Erase, Does::Blend}) {
        click_on(a, Panel::Brushes, Spot::borrow(does));
        click_on(a, Panel::Colors, {What::Swatch, swatch++});
        stroke(a);
        CHECK(pixel(a, 400, 400) == (0xff000000 | swapped(a.color.rgb())));
        CHECK(a.in_hand == id_of(Tool::Ink));
    }
}

TEST_CASE("the studio gets the brush as it is, and that ends it") {
    App a = painted();
    shift(a, 'e');
    with_ctrl(a, 'b');
    REQUIRE(a.studio);
    CHECK(a.studio->recipe().does == Does::Paint);
    CHECK_FALSE(a.studio->is_changed());
    plain(a, KEY_ESCAPE);
    REQUIRE_FALSE(a.studio);
    CHECK(a.wielded().make->does == Does::Paint);
}

TEST_CASE("a brush that rubs out or blends by itself has nothing to borrow for that, and says so") {
    App a = small();
    take(a, Tool::Eraser);
    shift(a, 'e');
    CHECK(says(a, "erases already"));
    CHECK(a.wielded() == a.brush());
    click_on(a, Panel::Brushes, Spot::borrow(Does::Erase));
    CHECK(a.wielded() == a.brush());
    plain(a, 'u');
    CHECK(a.wielded().make->does == Does::Blend);
    take(a, Tool::Blend);
    plain(a, 'u');
    CHECK(says(a, "blends already"));
    CHECK(a.wielded() == a.brush());
}

TEST_CASE("shapes, the straight line, fill and perfect shapes rub out as well") {
    App a = small();
    set(a, Tool::Marker).opacity = 1;
    take(a, Tool::Marker);
    for (double y = 280; y <= 520; y += 30) drag(a, 250, y, 550, y);
    take(a, Tool::Ink);
    set(a, Tool::Ink).size = 12;
    shift(a, 'e');
    SUBCASE("a shape") {
        click_on(a, Panel::Brushes, Spot::draws(Draws::Line));
        drag(a, 300, 400, 500, 400);
        a.drawing.settle();
        CHECK_FALSE(paints_at(a, 400, 400));
    }
    SUBCASE("a straight line with Shift") {
        click(a, 300, 400);
        a.key(KEY_SHIFT, {.shift = true}, false);
        click(a, 500, 400);
        CHECK_FALSE(paints_at(a, 400, 400));
    }
    SUBCASE("fill clears") {
        plain(a, 'g');
        click(a, 400, 400);
        CHECK_FALSE(paints_at(a, 400, 400));
    }
    SUBCASE("a line that is made perfect") {
        drag(a, 300, 400, 500, 400);
        plain(a, 's');
        a.drawing.settle();
        CHECK_FALSE(paints_at(a, 400, 400));
        CHECK(paints_at(a, 400, 420));
    }
}

TEST_CASE("fill still fills with the color while the brush blends") {
    App a = small();
    click_on(a, Panel::Brushes, Spot::draws(Draws::Rectangle));
    drag(a, 300, 300, 500, 500);
    a.drawing.settle();
    plain(a, 'g');
    plain(a, 'u');
    CHECK(a.draws == Draws::Free);
    plain(a, 'g');
    click(a, 400, 400);
    CHECK(paints_at(a, 400, 400));
}

TEST_CASE("X, U and Shift+E are letters while a name is typed, and do nothing in the studio") {
    App a = small();
    a.open_library();
    click_on(a, Panel::Library, {What::Search});
    REQUIRE(a.is_writing());
    plain(a, 'x');
    plain(a, 'u');
    shift(a, 'e');
    CHECK(a.second.rgb() == 0xffffff);
    CHECK_FALSE(a.borrowed);
    plain(a, KEY_ESCAPE);
    plain(a, 'u');
    CHECK(a.borrowed);
    plain(a, 'x');
    CHECK(a.color.rgb() == 0xffffff);
    with_ctrl(a, 'b');
    REQUIRE(a.studio);
    plain(a, 'x');
    plain(a, 'u');
    shift(a, 'e');
    plain(a, KEY_ESCAPE);
    CHECK(a.color.rgb() == 0xffffff);
    CHECK_FALSE(a.borrowed);
}

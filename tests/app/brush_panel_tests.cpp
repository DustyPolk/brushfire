// The Brush panel, which has the brushes that are always at hand.
#include "app/acting.hpp"
#include "app/faces.hpp"
#include "paint/sources.hpp"

using namespace app;
using paint::Recipe;

namespace {

std::string add_brush(App& a, const std::string& name) {
    Recipe r;
    r.name = name;
    return a.library.add(r, a.library.sets().front().id);
}
const std::string& name_in_hand(const App& a) { return a.brush().make->name; }
bool meet(Frame a, Frame b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }

// That the panels are in the window, and none is in the way of another one.
void check_tidy(const App& a) {
    for (Panel p : MOVABLE) {
        const Frame f = *a.frame(p);
        CHECK(f.x >= 0);
        CHECK(f.y >= BAR_H);
        CHECK(f.y + f.h <= a.h);
        for (Panel q : MOVABLE)
            if (q != p) CHECK(!meet(f, *a.frame(q)));
    }
}

}  // namespace

TEST_CASE("a brush whose tip is a picture has no hardness, which cannot be changed then") {
    App a = small();
    Recipe r;
    r.tip = paint::source_of("tip-chisel");
    a.take(a.library.add(r, a.library.sets().front().id));
    const auto [x, y] = middle_of(a, Panel::Brushes, {What::Hard});
    const float was = a.brush().hard;
    drag(a, x, y, x - 500, y);
    a.wheel(0, -3, hand(x, y, 0));
    CHECK(a.brush().hard == was);
    a.key('[', {.shift = true}, false);
    CHECK(a.brush().hard == was);
    CHECK(says(a, "is a picture"));
    CHECK_FALSE(BrushesFace::of(a).hardens);
    take(a, paint::Tool::Ink);
    CHECK(BrushesFace::of(a).hardens);
}

TEST_CASE("the Brush panel has a row for each pinned brush, and one more for a brush in the hand that is not pinned") {
    App a = small();
    REQUIRE(a.library.pins().size() == 6);
    const double high = a.frame(Panel::Brushes)->h;
    const std::string mine = add_brush(a, "Mine");
    a.take(mine);
    CHECK(a.brush_rows().size() == 7);
    CHECK(a.brush_rows().back() == mine);
    CHECK(a.frame(Panel::Brushes)->h == high + TOOL_H);
    click_on(a, Panel::Brushes, {What::Row, 6});
    CHECK(name_in_hand(a) == "Mine");
    click_on(a, Panel::Brushes, {What::Row, 1});
    CHECK(name_in_hand(a) == "Pencil");
    CHECK(a.brush_rows().size() == 6);
    CHECK(a.frame(Panel::Brushes)->h == high);

    a.library.pin(mine, true);
    CHECK(a.brush_rows().size() == 7);
    click_on(a, Panel::Brushes, {What::Row, 6});
    CHECK(name_in_hand(a) == "Mine");
    plain(a, '1');
    plain(a, '7');
    CHECK(name_in_hand(a) == "Mine");
    for (paint::Tool t : {paint::Tool::Ink, paint::Tool::Pencil, paint::Tool::Marker}) a.library.pin(id_of(t), false);
    CHECK(a.brush_rows().size() == 4);
    // The sliders and the draw modes are where the rows end.
    const auto [x, y] = middle_of(a, Panel::Brushes, {What::Hard});
    CHECK(y < a.frame(Panel::Brushes)->y + a.frame(Panel::Brushes)->h - DRAWS_H);
    drag(a, x, y, x - 500, y);
    CHECK(a.brush().hard == 0);
    click_on(a, Panel::Brushes, Spot::draws(Draws::Ellipse));
    CHECK(a.draws == Draws::Ellipse);
}

TEST_CASE("the panels below the Brush panel make room for more rows, and do not jump about after that") {
    for (const auto& [w, h] : {std::pair{1280.0, 800.0}, std::pair{1280.0, 720.0}, std::pair{1000.0, 620.0}, std::pair{900.0, 600.0}}) {
        CAPTURE(h);
        App a(w, h, 1);
        while (a.drawing.layers().size() < 4) a.drawing.add_layer();
        a.take(add_brush(a, "Mine"));
        a.tick(1);
        check_tidy(a);
        // In a window of the usual size all of them stay in one column.
        if (h == 800) CHECK(a.frame(Panel::Layers)->x == a.frame(Panel::Brushes)->x);
        CHECK_FALSE(a.rows().empty());
        const Frame colors = *a.frame(Panel::Colors), layers = *a.frame(Panel::Layers);
        plain(a, '1');
        a.tick(2);
        CHECK(*a.frame(Panel::Colors) == colors);
        CHECK(*a.frame(Panel::Layers) == layers);
        // Nine pinned brushes, and one that is not.
        for (const char* name : {"A", "B", "C"}) a.library.pin(add_brush(a, name), true);
        a.take(add_brush(a, "D"));
        a.tick(3);
        CHECK(a.brush_rows().size() == 10);
        check_tidy(a);
        a.resize(w - 1, h, 1);
        check_tidy(a);
    }
}

TEST_CASE("a seventh pinned brush takes the room of a layer, and moves no panel to another column") {
    App a = small();
    while (a.drawing.layers().size() < 4) a.drawing.add_layer();
    const double x = a.frame(Panel::Layers)->x;
    CHECK(x == a.frame(Panel::Brushes)->x);
    a.library.pin(add_brush(a, "Mine"), true);
    a.tick(1);
    CHECK(a.brush_rows().size() == 7);
    CHECK(a.frame(Panel::Layers)->x == x);
    check_tidy(a);
}

TEST_CASE("the library stays where it is while brushes are pinned, and no other panel gets under it") {
    for (const auto& [w, h] : {std::pair{1280.0, 800.0}, std::pair{1280.0, 680.0}, std::pair{1000.0, 620.0}, std::pair{900.0, 600.0}}) {
        CAPTURE(h);
        App a(w, h, 1);
        while (a.drawing.layers().size() < 4) a.drawing.add_layer();
        a.open_library();
        const Frame library = *a.frame(Panel::Library), layers = *a.frame(Panel::Layers);
        uint64_t now = 0;
        auto check = [&] {
            a.tick(++now);
            CHECK(*a.frame(Panel::Library) == library);
            CHECK(a.frame(Panel::Layers)->x == layers.x);
            for (Panel p : MOVABLE) {
                const Frame f = *a.frame(p);
                CHECK(f.y + TITLE_H <= a.h);
                for (Panel q : {Panel::Library, Panel::Brushes, Panel::Colors, Panel::Layers})
                    if (q != p) CHECK(!meet(f, *a.frame(q)));
            }
        };
        std::vector<std::string> more;
        for (const char* name : {"A", "B", "C", "D"}) more.push_back(add_brush(a, name));
        for (size_t i = 0; i < 3; i++) {
            a.library.pin(more[i], true);
            check();
        }
        a.take(more[3]);
        check();
        CHECK(a.brush_rows().size() == 10);
        // Once it is closed, all of them get into the window again.
        a.close_library();
        check_tidy(a);

        // They also go up again below fewer brushes.
        a.open_library();
        plain(a, '1');
        for (size_t i = 0; i < 3; i++) a.library.pin(more[i], false);
        a.tick(++now);
        CHECK(a.frame(Panel::Brushes)->h == brushes_h(6));
        CHECK(a.frame(Panel::Colors)->y <= a.frame(Panel::Brushes)->y + brushes_h(6) + GAP);
        a.close_library();
        check_tidy(a);
        CHECK(*a.frame(Panel::Layers) == layers);

        // No room is left over for a brush that was only tried out.
        a.open_library();
        a.take(more[3]);
        check();
        plain(a, '1');
        check();
        a.close_library();
        CHECK(*a.frame(Panel::Layers) == layers);
    }
}

TEST_CASE("what the user has put below the Brush panel makes room as well") {
    App a = small();
    while (a.drawing.layers().size() < 4) a.drawing.add_layer();
    // All three go to the left, one after the other.
    for (Panel p : MOVABLE) {
        const Frame f = *a.frame(p);
        drag(a, f.x + 60, f.y + 10, f.x - 540, f.y + 10);
    }
    check_tidy(a);
    const Frame brushes = *a.frame(Panel::Brushes);
    // Also if it is taken in the library, and that is closed before the next picture.
    a.open_library();
    a.take(add_brush(a, "Mine"));
    a.close_library();
    a.tick(1);
    check_tidy(a);
    CHECK(a.frame(Panel::Brushes)->y == brushes.y);
    // A panel that is elsewhere stays there.
    const Frame l = *a.frame(Panel::Layers);
    drag(a, l.x + 60, l.y + 10, l.x + 360, l.y - 200);
    const Frame beside = *a.frame(Panel::Layers);
    a.library.pin(add_brush(a, "A"), true);
    a.tick(2);
    check_tidy(a);
    CHECK(*a.frame(Panel::Layers) == beside);
}

TEST_CASE("the strokes of the brushes are painted one after the other, and the app is busy until all are there") {
    App a(1280, 800, 4);
    a.tick(1);
    for (int i = 0; i < 100 && a.is_busy(); i++) a.tick(uint64_t(2 + i));
    CHECK_FALSE(a.is_busy());
    CHECK_FALSE(a.is_behind());
    // One that is changed is painted again.
    Recipe r = *a.brush().make;
    r.spacing = 1;
    a.library.change(a.in_hand, r);
    const Previews::Want want{a.brush().make, SAMPLE_W, TOOL_H, a.scale};
    CHECK_FALSE(a.previews.find(want));
    a.tick(200);
    CHECK(a.previews.find(want));
}

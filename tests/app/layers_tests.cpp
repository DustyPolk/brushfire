// What the hand and the keys do to the layers.
#include "app/acting.hpp"

using namespace app;
using paint::Tool;

namespace {

Spot layer(uint64_t id) { return {What::Layer, id}; }

// The number of a layer, counted from the lowest one.
uint64_t id_of(const App& a, size_t i) { return a.drawing.layers()[i].id; }

// The names of the layers, from the lowest one up.
std::string all_names(const App& a) {
    std::string out;
    for (const auto& l : a.drawing.layers()) out += l.name + ";";
    return out;
}

// An app with some layers, and a line on each of them that is lower than the one before.
App stacked(int n) {
    App a(1280, 830, 1);  // there is room for three rows
    for (int i = 0; i < n; i++) {
        if (i > 0) click_on(a, Panel::Layers, {What::NewLayer});
        drag(a, 200, 100 + i * 50, 400, 100 + i * 50);
    }
    return a;
}

void pressed(App& a, double x, double y, uint64_t ms) {
    a.press(Button::Left, hand(x, y, ms));
    a.release(Button::Left, hand(x, y, ms + 40));
}

// Presses a row twice, so that the layer gets another name.
void press_twice(App& a, uint64_t id) {
    const auto [x, y] = middle_of(a, Panel::Layers, layer(id));
    pressed(a, x, y, 5000);
    pressed(a, x, y, 5150);
}

}  // namespace

TEST_CASE("whoever clicks on a layer paints on it") {
    App a = stacked(3);
    CHECK(a.drawing.at() == 2);
    CHECK(all_names(a) == "Layer 1;Layer 2;Layer 3;");
    click_on(a, Panel::Layers, layer(id_of(a, 0)));
    CHECK(a.drawing.at() == 0);
    drag(a, 200, 500, 400, 500);
    CHECK((a.drawing.layers()[0].sheet.pixel(300, 500) >> 24) == 255);
    CHECK(a.drawing.layers()[2].sheet.pixel(300, 500) == 0);
    click_on(a, Panel::Layers, {What::NewLayer});
    CHECK(all_names(a) == "Layer 1;Layer 4;Layer 2;Layer 3;");
    CHECK(a.drawing.at() == 1);
}

TEST_CASE("a hidden layer is not painted on, and the app says why") {
    App a = stacked(2);
    const uint64_t was = state(a);
    click_on(a, Panel::Layers, {What::Eye, id_of(a, 1)});
    CHECK(!a.drawing.layers()[1].shown);
    CHECK(a.is_unsaved());
    drag(a, 200, 500, 400, 500);
    CHECK(state(a) == was);
    CHECK(says(a, "“Layer 2” is hidden"));
    a.say("");
    click_on(a, Panel::Layers, {What::Eye, id_of(a, 1)});
    drag(a, 200, 500, 400, 500);
    CHECK(state(a) == was + 1);
    CHECK(a.note.empty());
    a.drawing.fade_layer(0);
    drag(a, 200, 550, 400, 550);
    CHECK(state(a) == was + 2);
    CHECK(says(a, "at 0% opacity"));
}

TEST_CASE("hiding a layer has to be saved, until it is shown again") {
    App a = stacked(2);
    a.has_saved("/tmp/x.brushfire");
    click_on(a, Panel::Layers, {What::Eye, id_of(a, 0)});
    CHECK(a.is_unsaved());
    click_on(a, Panel::Layers, {What::Eye, id_of(a, 0)});
    CHECK(!a.is_unsaved());
    // Painting on another layer than before is nothing to save.
    click_on(a, Panel::Layers, layer(id_of(a, 0)));
    CHECK(!a.is_unsaved());
}

TEST_CASE("a deleted layer comes back") {
    App a = stacked(3);
    click_on(a, Panel::Layers, {What::Delete, id_of(a, 1)});
    CHECK(all_names(a) == "Layer 1;Layer 3;");
    CHECK(says(a, "Deleted “Layer 2”"));
    with_ctrl(a, 'z');
    CHECK(all_names(a) == "Layer 1;Layer 2;Layer 3;");
    CHECK((a.drawing.pixel(300, 150) >> 24) == 255);
    click_on(a, Panel::Layers, {What::Delete, id_of(a, 0)});
    click_on(a, Panel::Layers, {What::Delete, id_of(a, 0)});
    // The last one has nothing to delete it by.
    CHECK(a.drawing.layers().size() == 1);
    for (const Part& p : a.parts(Panel::Layers)) CHECK(p.spot.what != What::Delete);
}

TEST_CASE("a layer goes where its row is dragged to, in one step") {
    App a = stacked(4);
    // High enough for a row for each.
    a.resize(1280, 900, 1);
    const uint64_t was = state(a);
    const auto [x, y] = middle_of(a, Panel::Layers, layer(id_of(a, 0)));
    const double top = middle_of(a, Panel::Layers, layer(id_of(a, 3))).y;
    CHECK(top == y - 3 * ROW_H);
    drag(a, x, y, x + 300, top - 2);
    CHECK(all_names(a) == "Layer 2;Layer 3;Layer 4;Layer 1;");
    CHECK(a.drawing.at() == 3);
    CHECK(state(a) == was + 1);
    with_ctrl(a, 'z');
    CHECK(all_names(a) == "Layer 1;Layer 2;Layer 3;Layer 4;");
    drag(a, x, top, x, y + 500);
    CHECK(all_names(a) == "Layer 4;Layer 1;Layer 2;Layer 3;");
    // A click may slip a little, even from one row onto the next.
    const double edge = y - ROW_H / 2;
    drag(a, x, edge + 2, x, edge - 2);
    CHECK(all_names(a) == "Layer 4;Layer 1;Layer 2;Layer 3;");
    CHECK(a.drawing.at() == 0);
}

TEST_CASE("undoing in the middle of a drag takes the layer out of the hand") {
    App a = stacked(3);
    const auto [x, y] = middle_of(a, Panel::Layers, layer(id_of(a, 0)));
    a.press(Button::Left, hand(x, y, 0));
    a.follow(hand(x, y - 2 * ROW_H, 20));
    CHECK(all_names(a) == "Layer 2;Layer 3;Layer 1;");
    CHECK(a.cursor() == Cursor::Move);
    with_ctrl(a, 'z');
    a.follow(hand(x, y - 2 * ROW_H + 1, 40));
    a.release(Button::Left, hand(x, y - 2 * ROW_H, 60));
    CHECK(all_names(a) == "Layer 1;Layer 2;Layer 3;");
    const auto s = middle_of(a, Panel::Layers, {What::Fade});
    a.press(Button::Left, hand(s.x, s.y, 100));
    CHECK(a.drawing.layer().opacity == 0.5f);
    with_ctrl(a, 'z');
    a.follow(hand(s.x + 10, s.y, 120));
    a.release(Button::Left, hand(s.x + 10, s.y, 140));
    CHECK(a.drawing.layer().opacity == 1);
}

TEST_CASE("the slider sets the opacity of the layer, in one step") {
    App a = stacked(2);
    const uint64_t was = state(a);
    const auto [x, y] = middle_of(a, Panel::Layers, {What::Fade});
    drag(a, x + 60, y, x, y);
    CHECK(a.drawing.layer().opacity == 0.5f);
    CHECK(state(a) == was + 1);
    a.wheel(0, 1, hand(x, y, 0));
    a.wheel(0, 1, hand(x, y, 0));
    CHECK(a.drawing.layer().opacity == 0.6f);
    CHECK(a.brush().opacity == 1);
    CHECK((a.drawing.pixel(300, 150) >> 24) == 153);
    with_ctrl(a, 'z');
    CHECK(a.drawing.layer().opacity == 0.5f);
    with_ctrl(a, 'z');
    CHECK(a.drawing.layer().opacity == 1);
    CHECK(state(a) == was);
}

TEST_CASE("merging puts a layer on the one below it") {
    App a = stacked(3);
    click_on(a, Panel::Layers, {What::Merge});
    CHECK(all_names(a) == "Layer 1;Layer 2;");
    CHECK(a.drawing.at() == 1);
    CHECK(alpha_at(a, 300, 150) == 255);
    CHECK(alpha_at(a, 300, 200) == 255);
    click_on(a, Panel::Layers, {What::Eye, id_of(a, 0)});
    click_on(a, Panel::Layers, {What::Merge});
    CHECK(a.drawing.layers().size() == 2);
}

TEST_CASE("all layers can be reached, however many there are") {
    App a = stacked(30);
    const Frame f = *a.frame(Panel::Layers);
    CHECK(f.y + f.h <= a.h);
    const auto rows = a.rows();
    CHECK(rows.size() == 3);
    CHECK(rows[0] == id_of(a, 29));
    const auto [x, y] = middle_of(a, Panel::Layers, layer(rows[1]));
    for (int i = 0; i < 100; i++) a.wheel(0, -0.5, hand(x, y, 0));
    CHECK(a.rows()[2] == id_of(a, 0));
    a.wheel(0, 2, hand(x, y, 0));
    CHECK(a.rows()[2] == id_of(a, 2));
    // Whatever is painted on comes into sight.
    with_ctrl(a, 'z');
    CHECK(a.rows()[0] == id_of(a, 29));
    click_on(a, Panel::Layers, {What::Delete, id_of(a, 29)});
    CHECK(a.rows().size() == 3);
    CHECK(a.rows()[0] == id_of(a, 28));
}

TEST_CASE("the rows go by while a layer is carried past the end of them") {
    App a = stacked(10);
    const auto [x, y] = middle_of(a, Panel::Layers, layer(id_of(a, 9)));
    a.press(Button::Left, hand(x, y, 0));
    a.follow(hand(x, y + 20 * ROW_H, 20));
    CHECK(all_names(a).starts_with("Layer 1;Layer 2;Layer 3;Layer 4;Layer 5;Layer 6;Layer 7;Layer 10;"));
    CHECK(a.is_busy());
    uint64_t now = 2'000'000'000;
    int turns = 0;
    for (; a.is_busy() && turns < 1000; turns++) a.tick(now += 7'000'000);
    // Seven rows, and not all at once.
    CHECK(turns > 100);
    CHECK(turns < 140);
    CHECK(all_names(a).starts_with("Layer 10;Layer 1;"));
    a.release(Button::Left, hand(x, y + 20 * ROW_H, 900));
    CHECK(!a.is_busy());
    with_ctrl(a, 'z');
    CHECK(all_names(a).ends_with("Layer 9;Layer 10;"));
}

TEST_CASE("pressing a row twice gives the layer another name") {
    App a = stacked(2);
    const uint64_t id = id_of(a, 0);
    press_twice(a, id);
    CHECK(a.naming == id);
    // Letters are only letters now.
    plain(a, 'b');
    a.write("b");
    plain(a, '3');
    a.write("3");
    CHECK(a.frame(Panel::Brushes));
    CHECK(a.brush().make == paint::basic(Tool::Ink));
    plain(a, KEY_ENTER);
    CHECK(!a.naming);
    CHECK(all_names(a) == "b3;Layer 2;");
    with_ctrl(a, 'z');
    CHECK(all_names(a) == "Layer 1;Layer 2;");
    // Two presses that are far apart in time are two clicks.
    const auto [x, y] = middle_of(a, Panel::Layers, layer(id));
    pressed(a, x, y, 9000);
    pressed(a, x, y, 9500);
    CHECK(!a.naming);
}

TEST_CASE("a name that is being typed can be kept in many ways, or given up") {
    App a = stacked(2);
    const uint64_t id = id_of(a, 1);
    press_twice(a, id);
    a.write("no");
    plain(a, KEY_ESCAPE);
    CHECK(all_names(a) == "Layer 1;Layer 2;");
    // A layer cannot be without a name.
    press_twice(a, id);
    plain(a, KEY_BACKSPACE);
    a.write("  ");
    plain(a, KEY_ENTER);
    CHECK(all_names(a) == "Layer 1;Layer 2;");
    press_twice(a, id);
    a.write("lines");
    drag(a, 200, 500, 400, 500);
    CHECK(all_names(a) == "Layer 1;lines;");
    CHECK(!a.naming);
    press_twice(a, id);
    a.write("ink");
    plain(a, KEY_TAB);
    CHECK(all_names(a) == "Layer 1;ink;");
    a.has_saved("/tmp/x.brushfire");
    press_twice(a, id);
    a.write("last");
    a.leave_for(Next::Quit);
    CHECK(all_names(a) == "Layer 1;last;");
    CHECK((a.question == Question{false, Next::Quit}));
}

TEST_CASE("a color is taken up the way all layers show it") {
    App a = small();
    a.choose(0xff0000);
    take(a, Tool::Marker);
    set(a, Tool::Marker).opacity = 1;
    drag(a, 300, 300, 500, 300);
    click_on(a, Panel::Layers, {What::NewLayer});
    a.choose(0x0000ff);
    drag(a, 300, 300, 400, 300);
    a.drawing.fade_layer(0.5f);
    click_on(a, Panel::Colors, {What::Dropper});
    click(a, 350, 300);
    CHECK(a.color.rgb() == 0x800080);
    click_on(a, Panel::Colors, {What::Dropper});
    click(a, 450, 300);
    CHECK(a.color.rgb() == 0xff0000);
}

TEST_CASE("undoing what is on a hidden layer does not go by unnoticed") {
    App a = stacked(2);
    click_on(a, Panel::Layers, {What::Eye, id_of(a, 1)});
    click_on(a, Panel::Layers, layer(id_of(a, 0)));
    with_ctrl(a, 'z');
    CHECK(a.drawing.at() == 1);
    CHECK(says(a, "“Layer 2” is hidden"));
    a.say("");
    with_ctrl(a, 'z');
    CHECK(a.drawing.layers().size() == 1);
    CHECK(a.note.empty());
}

TEST_CASE("a line of text is written and changed letter by letter") {
    Line l = Line::of("Über");
    CHECK(l.marked);
    l.write("né");
    l.write("e");
    CHECK(l.text == "née");
    CHECK(l.caret == 4);
    CHECK(!l.marked);
    l.key(KEY_LEFT, {});
    l.key(KEY_LEFT, {});
    CHECK(l.caret == 1);
    l.write("線");
    CHECK(l.text == "n線ée");
    l.key(KEY_BACKSPACE, {});
    l.key(KEY_DELETE, {});
    CHECK(l.text == "ne");
    CHECK(l.caret == 1);
    l.key(KEY_END, {});
    l.key(KEY_RIGHT, {});
    l.key(KEY_DELETE, {});
    l.write("\n\tw");
    CHECK(l.text == "new");
    l.key(KEY_HOME, {});
    l.key(KEY_BACKSPACE, {});
    CHECK(l.text == "new");
    CHECK(l.caret == 0);
    l.key('a', {});
    CHECK(!l.marked);
    l.key('a', {.ctrl = true});
    CHECK(l.marked);
    l.key(KEY_LEFT, {});
    CHECK(!l.marked);
    CHECK(l.caret == 0);
    l.key('a', {.ctrl = true});
    l.key(KEY_BACKSPACE, {});
    CHECK(l.text.empty());
    CHECK(l.caret == 0);
    for (int i = 0; i < 200; i++) l.write("é");
    CHECK(l.text.size() == 2 * 80);
}

TEST_CASE("with Ctrl, a line of text is changed word by word") {
    constexpr Mods CTRL{.ctrl = true};
    Line l = Line::of("soft  über brush");
    l.key(KEY_HOME, {});
    l.key(KEY_RIGHT, CTRL);
    CHECK(l.caret == 4);
    l.key(KEY_RIGHT, CTRL);
    l.key(KEY_BACKSPACE, CTRL);
    CHECK(l.text == "soft   brush");
    l.key(KEY_BACKSPACE, CTRL);
    CHECK(l.text == " brush");
    l.key(KEY_BACKSPACE, CTRL);
    l.key(KEY_DELETE, CTRL);
    CHECK(l.text.empty());
}

TEST_CASE("a line that is marked stays if nothing is written that can be in it") {
    Line l = Line::of("soft");
    l.write("");
    l.write("\n");
    CHECK(l == Line::of("soft"));
}

TEST_CASE("K and the button lock the layer, and the app says why nothing can be erased there") {
    App a = stacked(2);
    plain(a, 'k');
    CHECK(a.drawing.layers()[1].locked);
    CHECK(!a.drawing.layers()[0].locked);
    CHECK(says(a, "“Layer 2”: alpha lock is on"));
    const uint64_t was = state(a);
    drag(a, 300, 100, 300, 200);
    CHECK(a.drawing.layer().sheet.pixel(300, 130) == 0);
    CHECK(state(a) == was + 1);
    take(a, Tool::Eraser);
    drag(a, 300, 100, 300, 200);
    CHECK(state(a) == was + 1);
    CHECK(says(a, "nothing on it can be erased"));
    click_on(a, Panel::Layers, {What::Lock});
    CHECK(!a.drawing.layers()[1].locked);
    drag(a, 300, 100, 300, 200);
    CHECK(state(a) == was + 2);
    // Without this, painting would do nothing without a word.
    click_on(a, Panel::Layers, {What::NewLayer});
    click_on(a, Panel::Layers, {What::Lock});
    take(a, Tool::Ink);
    drag(a, 300, 100, 300, 200);
    CHECK(is_clean(a));
    CHECK(says(a, "nothing on it to paint over"));
}

TEST_CASE("the button makes the layer multiply, and the dropper finds what is seen") {
    App a = stacked(1);
    a.drawing.add_reference("", {{300, 100}, 90, 90}, 1, 1, {0, 255, 0, 255}, {});
    a.drawing.set_reference_above(0, false);
    click_on(a, Panel::Layers, {What::NewLayer});
    a.choose(0xff8080);
    take(a, Tool::Marker);
    set(a, Tool::Marker).opacity = 1;
    drag(a, 200, 130, 400, 130);
    click_on(a, Panel::Layers, {What::Multiply});
    CHECK(a.drawing.layer().mix == paint::Mix::Multiply);
    // On black it is black. On nothing it is itself, whatever image is behind it.
    plain(a, 'i');
    click(a, 300, 140);
    CHECK(a.color.rgb() == 0xff8080);
    plain(a, 'i');
    drag(a, 300, 140, 300, 113);
    CHECK(a.color.rgb() == 0xff8080);
    a.drawing.choose(id_of(a, 0));
    a.choose(0);
    drag(a, 200, 130, 400, 130);
    plain(a, 'i');
    click(a, 300, 140);
    CHECK(a.color.rgb() == 0);
    a.drawing.choose(id_of(a, 1));
    click_on(a, Panel::Layers, {What::Multiply});
    CHECK(a.drawing.layer().mix == paint::Mix::Normal);
}

TEST_CASE("J and the button clip the layer to the one below, and the app says what that means") {
    App a = stacked(2);
    click_on(a, Panel::Layers, {What::NewLayer});
    drag(a, 200, 150, 600, 150);
    CHECK((a.drawing.pixel(500, 150) >> 24) == 255);
    plain(a, 'j');
    CHECK(a.drawing.is_clipped(2));
    CHECK(says(a, "only shows where there is paint on “Layer 2”"));
    CHECK(a.drawing.pixel(500, 150) == 0);
    CHECK((a.drawing.pixel(300, 150) >> 24) == 255);
    click_on(a, Panel::Layers, {What::Clip});
    CHECK(!a.drawing.is_clipped(2));
    CHECK(says(a, "no longer clipped"));
    with_ctrl(a, 'z');
    CHECK(a.drawing.is_clipped(2));
    // The lowest layer has none below it.
    a.drawing.choose(id_of(a, 0));
    const uint64_t was = state(a);
    plain(a, 'j');
    CHECK(says(a, "is the lowest layer"));
    CHECK(state(a) == was);
}

TEST_CASE("the app says why paint on a clipped layer does not show") {
    App a = small();
    click_on(a, Panel::Layers, {What::NewLayer});
    plain(a, 'j');
    drag(a, 200, 300, 400, 300);
    // It is there once something is below it.
    CHECK(says(a, "nothing on “Layer 1” yet"));
    CHECK(paints_at(a, 300, 300));
    a.drawing.choose(id_of(a, 0));
    drag(a, 200, 300, 400, 300);
    a.drawing.toggle_layer(id_of(a, 0));
    a.drawing.choose(id_of(a, 1));
    const uint64_t was = state(a);
    drag(a, 200, 300, 400, 300);
    CHECK(says(a, "“Layer 2” is clipped to “Layer 1”, which cannot be seen"));
    CHECK(state(a) == was);
}

TEST_CASE("in a window that is just high enough, two layers are in sight") {
    App a = small();
    for (int i = 0; i < 4; i++) a.drawing.add_layer();
    const Frame f = *a.frame(Panel::Layers);
    CHECK(a.rows().size() == 2);
    CHECK(f.x == a.w - PANEL_W - GAP);
    CHECK(f.y + f.h <= a.h);
}

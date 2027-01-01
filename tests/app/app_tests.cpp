// What the hand and the keys do to the app. What the pen and the mouse do by way of SDL is in the tests of the shell.
#include <cmath>

#include "app/acting.hpp"

using namespace app;
using paint::Area;
using paint::Tool;

TEST_CASE("the left button paints on the canvas, and not through a panel") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    CHECK(a.drawing.layer().sheet.pixel(300, 300) == 0xff000000);
    CHECK(a.is_unsaved());
    const uint64_t before = state(a);
    const Frame f = *a.frame(Panel::Colors);
    drag(a, f.x + 100, f.y + 270, f.x + 150, f.y + 270);
    drag(a, 600, 20, 650, 20);
    drag(a, Button::Right, 200, 500, 400, 500);
    CHECK(state(a) == before);
}

TEST_CASE("a click with a brush of one pixel fills the pixel that the mouse is on") {
    App a = small();
    take(a, Tool::Marker);
    set(a, Tool::Marker).size = set(a, Tool::Marker).opacity = 1;
    drag(a, 200, 300, 200, 300);
    CHECK(alpha_at(a, 200, 300) == 255);
    CHECK(alpha_at(a, 199, 300) + alpha_at(a, 200, 299) + alpha_at(a, 199, 299) == 0);
}

TEST_CASE("a stroke that goes over a panel goes on beneath it") {
    App a = small();
    take(a, Tool::Marker);
    drag(a, 900, 300, 1200, 300);
    CHECK(alpha_at(a, 1150, 300) > 100);
    CHECK(a.color.rgb() == 0);
}

TEST_CASE("space and the middle button move the canvas along with the hand") {
    App a = small();
    drag(a, Button::Middle, 300, 300, 350, 280);
    CHECK(a.camera.to_canvas(350, 280) == paint::Point{300, 300});
    a.key(KEY_SPACE, {}, false);
    CHECK(a.cursor() == Cursor::Move);
    drag(a, 300, 300, 250, 320);
    a.key_up(KEY_SPACE, {});
    CHECK(std::abs(a.camera.x) < 0.0001);
    CHECK(std::abs(a.camera.y) < 0.0001);
    CHECK(is_clean(a));
    CHECK(a.cursor() == Cursor::Cross);
}

TEST_CASE("only the button that took hold of something lets go of it") {
    App a = small();
    a.press(Button::Middle, hand(300, 300, 0));
    click(a, 300, 300);
    a.follow(hand(400, 300, 60));
    CHECK(a.camera.to_canvas(400, 300) == paint::Point{300, 300});
    // The left button is still down when the middle one is let go, and has nothing to end.
    a.press(Button::Left, hand(400, 300, 70));
    a.release(Button::Middle, hand(400, 300, 80));
    CHECK(!a.is_holding());
    a.release(Button::Left, hand(400, 300, 90));
    CHECK(is_clean(a));
}

TEST_CASE("a space key that is let go outside the window does not stay down") {
    App a = small();
    a.key(KEY_SPACE, {}, false);
    a.lose_keys();
    drag(a, 300, 300, 350, 300);
    CHECK(!is_clean(a));
}

TEST_CASE("the wheel zooms where the pointer is, and rests at full size") {
    App a = small();
    const auto p = a.camera.to_canvas(400, 300);
    a.wheel(0, 3, hand(400, 300, 0));
    CHECK(a.camera.zoom > 1.7);
    const auto n = a.camera.to_canvas(400, 300);
    CHECK(std::abs(n.x - p.x) < 0.0001);
    CHECK(std::abs(n.y - p.y) < 0.0001);
    for (int i = 0; i < 20 && a.camera.zoom > 1; i++) a.wheel(0, -0.45, hand(400, 300, 0));
    CHECK(a.camera.zoom == 1);
    a.wheel(0, -1, hand(400, 300, 0));
    CHECK(a.camera.zoom < 0.9);
}

TEST_CASE("each tool keeps its own size") {
    App a = small();
    const auto [x, y] = middle_of(a, Panel::Bar, {What::Size});
    drag(a, x, y, x + 500, y);
    CHECK(a.brush().size == 500);
    plain(a, '2');
    CHECK(a.brush().make == paint::basic(Tool::Pencil));
    CHECK(a.brush().size == 5);
    drag(a, x, y, x - 500, y);
    CHECK(a.brush().size == 1);
    plain(a, '1');
    CHECK(a.brush().size == 500);
    click_on(a, Panel::Bar, {What::Opacity});
    CHECK(a.brush().opacity == 0.5f);
    CHECK(is_clean(a));
}

TEST_CASE("each tool keeps its own smoothing") {
    App a = small();
    const auto [x, y] = middle_of(a, Panel::Bar, {What::Smooth});
    CHECK(a.brush().smooth == 0.1f);
    drag(a, x, y, x + 500, y);
    CHECK(a.brush().smooth == 1);
    plain(a, '6');
    CHECK(a.brush().smooth == 0);
    plain(a, '2');
    CHECK(a.brush().smooth == 0.1f);
    a.key(']', {.alt = true}, false);
    a.key(']', {.alt = true}, true);
    CHECK(a.brush().smooth == 0.2f);
    CHECK(a.brush().size == 5);
    a.wheel(0, 1, hand(x, y, 0));
    CHECK(a.brush().smooth == 0.25f);
    for (int i = 0; i < 9; i++) a.key('[', {.alt = true}, true);
    CHECK(a.brush().smooth == 0);
    plain(a, '1');
    CHECK(a.brush().smooth == 1);
}

TEST_CASE("the sliders on the panel set the hardness and the flow of each tool") {
    App a = small();
    const auto [hx, hy] = middle_of(a, Panel::Brushes, {What::Hard});
    const auto [fx, fy] = middle_of(a, Panel::Brushes, {What::Flow});
    CHECK(hx < fx);
    CHECK(hy == fy);
    set(a, Tool::Pencil) = paint::FRESH[size_t(Tool::Pencil)];
    drag(a, hx, hy, hx - 500, hy);
    drag(a, fx, fy, fx - 500, fy);
    CHECK(a.brush().hard == 0);
    CHECK(a.brush().flow == 0.01f);
    a.wheel(0, 2, hand(hx, hy, 0));
    a.wheel(0, 3, hand(fx, fy, 0));
    CHECK(a.brush().hard == 0.1f);
    CHECK(a.brush().flow == 0.16f);
    a.wheel(0, -9, hand(fx, fy, 0));
    CHECK(a.brush().flow == 0.01f);
    CHECK(set(a, Tool::Pencil) == paint::FRESH[size_t(Tool::Pencil)]);
    plain(a, '2');
    drag(a, hx, hy, hx + 500, hy);
    click(a, fx, fy);
    CHECK(a.brush().hard == 1);
    CHECK(a.brush().flow == 0.5f);
    plain(a, '1');
    CHECK(a.brush().hard == 0.1f);
    CHECK(a.brush().flow == 0.01f);
    CHECK(is_clean(a));
}

TEST_CASE("the size and the opacity stay within the limits of the brush, whatever changes them") {
    App a = small();
    paint::Recipe r;
    r.least_size = 5, r.most_size = 60, r.least_opacity = 0.2f, r.most_opacity = 0.7f;
    a.take(a.library.add(r, ""));
    const auto [sx, sy] = middle_of(a, Panel::Bar, {What::Size});
    const auto [ox, oy] = middle_of(a, Panel::Bar, {What::Opacity});
    for (const int way : {1, -1}) {
        const float size = way > 0 ? 60 : 5, opacity = way > 0 ? 0.7f : 0.2f;
        drag(a, sx, sy, sx + way * 500, sy);
        drag(a, ox, oy, ox + way * 500, oy);
        CHECK(a.brush().size == size);
        CHECK(a.brush().opacity == opacity);
        a.wheel(0, way, hand(sx, sy, 0));
        a.wheel(0, way, hand(ox, oy, 0));
        a.key(way > 0 ? ']' : '[', {}, true);
        CHECK(a.brush().size == size);
        CHECK(a.brush().opacity == opacity);
    }
}

TEST_CASE("the flow of the blending brush does not move") {
    App a = small();
    plain(a, '6');
    const float flow = a.brush().flow;
    const auto [x, y] = middle_of(a, Panel::Brushes, {What::Flow});
    drag(a, x, y, x - 500, y);
    a.wheel(0, -4, hand(x, y, 0));
    CHECK(a.brush().flow == flow);
    const auto [hx, hy] = middle_of(a, Panel::Brushes, {What::Hard});
    drag(a, hx, hy, hx + 500, hy);
    CHECK(a.brush().hard == 1);
}

TEST_CASE("shift and the brackets change the hardness by quarters") {
    App a = small();
    set(a, Tool::Ink).hard = 1;
    set(a, Tool::Pencil).hard = 0.3f;
    a.key('[', {.shift = true}, false);
    CHECK(a.brush().hard == 0.75f);
    // On some keyboards the key writes a brace without Shift.
    a.key('{', {.shift = true}, true);
    CHECK(a.brush().hard == 0.5f);
    a.key('}', {.shift = true}, false);
    CHECK(a.brush().hard == 0.75f);
    for (int i = 0; i < 5; i++) a.key(']', {.shift = true}, true);
    CHECK(a.brush().hard == 1);
    for (int i = 0; i < 5; i++) a.key('[', {.shift = true}, true);
    CHECK(a.brush().hard == 0);
    CHECK(a.brush().size == paint::FRESH[0].size);
    CHECK(a.brush().smooth == paint::FRESH[0].smooth);
    plain(a, '2');
    CHECK(a.brush().hard == 0.3f);
}

TEST_CASE("a line is seen between the pointer and a line that trails it") {
    App a = small();
    set(a, Tool::Ink).smooth = 1;
    a.press(Button::Left, hand(200, 300, 0));
    CHECK(!a.tether());
    for (uint64_t i = 1; i <= 40; i++) a.follow(hand(200 + double(i) * 5, 300, i * 8));
    const auto t = a.tether();
    REQUIRE(t);
    CHECK(t->from == paint::Point{400, 300});
    CHECK(t->to.x > 200);
    CHECK(t->to.x < 380);
    CHECK(std::abs(t->to.y - 300) < 0.01);
    CHECK(t->shows == 1);
    a.release(Button::Left, hand(400, 300, 330));
    CHECK(!a.tether());
    // Without smoothing the line is close enough.
    set(a, Tool::Ink).smooth = 0;
    a.press(Button::Left, hand(200, 400, 400));
    a.follow(hand(400, 400, 408));
    CHECK(!a.tether());
}

TEST_CASE("a line that trails the pointer is seen as well if the brush itself steadies the hand") {
    for (float paint::Recipe::*steadies : {&paint::Recipe::stabilization, &paint::Recipe::motion_filtering}) {
        App a = small();
        paint::Recipe r;
        r.size = 8, r.*steadies = 1;
        a.take(a.library.add(r, ""));
        a.press(Button::Left, hand(200, 300, 0));
        for (uint64_t i = 1; i <= 20; i++) a.follow(hand(200 + double(i) * 10, 300, i * 8));
        const auto t = a.tether();
        REQUIRE(t);
        CHECK(t->to.x < 380);
        a.release(Button::Left, hand(400, 300, 170));
    }
}

TEST_CASE("the bracket keys always change the size") {
    App a = small();
    plain(a, '1');
    std::vector<float> sizes{a.brush().size};
    for (int i = 0; i < 60; i++) {
        a.key(']', {}, true);
        CHECK((a.brush().size > sizes.back() || a.brush().size == 500));
        sizes.push_back(a.brush().size);
    }
    CHECK(a.brush().size == 500);
    for (int i = 0; i < 80; i++) a.key('[', {}, true);
    CHECK(a.brush().size == 1);
    // The slider shows the size it was dragged to.
    for (float size : sizes) CHECK(std::abs(size_at(*a.brush().make, place_of_size(*a.brush().make, size)) - size) <= 0.01f);
}

TEST_CASE("the eraser takes turns with the last brush") {
    App a = small();
    plain(a, '3');
    plain(a, 'e');
    CHECK(a.brush().make == paint::basic(Tool::Eraser));
    plain(a, 'e');
    CHECK(a.brush().make == paint::basic(Tool::Marker));
    click_on(a, Panel::Colors, {What::Eraser});
    CHECK(a.brush().make == paint::basic(Tool::Eraser));
    // Whoever chooses a color wants to paint.
    click_on(a, Panel::Colors, {What::Swatch, 8});
    CHECK(a.brush().make == paint::basic(Tool::Marker));
    CHECK(a.color.rgb() == SWATCHES[8]);
}

TEST_CASE("colors come from the wheel") {
    App a = small();
    const Frame f = *a.frame(Panel::Colors);
    // The right corner of the triangle is the pure hue, and red is on the right of the ring.
    click(a, f.x + WHEEL.x + WHEEL.corner - 1, f.y + WHEEL.y);
    drag(a, f.x + WHEEL.x, f.y + WHEEL.y + 80, f.x + WHEEL.x + 300, f.y + WHEEL.y);
    const uint32_t rgb = a.color.rgb();
    CHECK((rgb >> 16) >= 0xf8);
    CHECK((rgb >> 8 & 255) <= 8);
    CHECK((rgb & 255) <= 8);
    // Dragging from the triangle to far outside of it stays on its edge.
    drag(a, f.x + WHEEL.x, f.y + WHEEL.y, f.x - 400, f.y - 300);
    CHECK(a.color.rgb() == 0xffffff);
}

TEST_CASE("alt and the dropper take up the color that is seen") {
    App a = small();
    a.choose(0xff0000);
    take(a, Tool::Marker);
    set(a, Tool::Marker).opacity = 0.5f;
    drag(a, 300, 300, 500, 300);
    a.choose(0x00ff00);
    a.key(KEY_ALT, {.alt = true}, false);
    click(a, 400, 300);
    a.key_up(KEY_ALT, {});
    // Half of red on white paper.
    CHECK((a.color.rgb() >> 16) == 255);
    CHECK(int(a.color.rgb() & 255) - 128 <= 1);
    // Where nothing is painted there is the white of the paper.
    click_on(a, Panel::Colors, {What::Dropper});
    CHECK(a.picking);
    click(a, 400, 600);
    CHECK(!a.picking);
    CHECK(a.color.rgb() == 0xffffff);
    CHECK(state(a) == 1);
}

TEST_CASE("colors that were painted with are at hand again") {
    App a = small();
    for (size_t i = 0; i < 10; i++) {
        a.choose(SWATCHES[i]);
        click(a, 300 + double(i) * 10, 300);
    }
    CHECK(a.recent.size() == RECENTS);
    CHECK(a.recent[0] == SWATCHES[9]);
    // One that is there already does not move.
    a.choose(SWATCHES[5]);
    click(a, 300, 400);
    CHECK(a.recent[0] == SWATCHES[9]);
    CHECK(a.recent.size() == RECENTS);
    click_on(a, Panel::Colors, {What::Recent, 3});
    CHECK(a.color.rgb() == SWATCHES[6]);
}

TEST_CASE("a button counts when it is let go where it was pressed") {
    App a = small();
    click(a, 300, 300);
    const auto [x, y] = middle_of(a, Panel::Bar, {What::Undo});
    drag(a, x, y, x, y + 200);
    CHECK(!is_clean(a));
    click(a, x, y);
    CHECK(is_clean(a));
    click_on(a, Panel::Bar, {What::Redo});
    CHECK(!is_clean(a));
    with_ctrl(a, 'z');
    CHECK(is_clean(a));
    a.key('z', {.ctrl = true, .shift = true}, false);
    CHECK(!is_clean(a));
}

TEST_CASE("panels can be moved, closed and opened, and stay in the window") {
    App a = small();
    const Frame f = *a.frame(Panel::Brushes);
    drag(a, f.x + 50, f.y + 10, 250, 310);
    CHECK((a.frame(Panel::Brushes) == Frame{200, 300, f.w, f.h}));
    drag(a, 250, 310, -500, 5000);
    const Frame g = *a.frame(Panel::Brushes);
    CHECK(g.x == 0);
    CHECK(g.y < 800 - 20);
    click_on(a, Panel::Colors, Spot::close(Panel::Colors));
    CHECK(!a.frame(Panel::Colors));
    click_on(a, Panel::Bar, {What::Color});
    CHECK(a.frame(Panel::Colors));
    plain(a, KEY_TAB);
    for (Panel p : MOVABLE) CHECK(!a.frame(p));
    plain(a, KEY_TAB);
    for (Panel p : MOVABLE) CHECK(a.frame(p));
}

TEST_CASE("a panel that is closed with its key while it is dragged stays closed") {
    App a = small();
    const Frame f = *a.frame(Panel::Brushes);
    a.press(Button::Left, hand(f.x + 50, f.y + 10, 0));
    a.follow(hand(f.x + 60, f.y + 20, 10));
    plain(a, 'b');
    a.follow(hand(f.x + 70, f.y + 30, 20));
    CHECK(!a.frame(Panel::Brushes));
}

TEST_CASE("panels stay at their side when the window changes its size") {
    App a = small();
    a.resize(3440, 1440, 1.25);
    const Frame f = *a.frame(Panel::Colors);
    CHECK(std::abs(f.x + f.w - (2752 - GAP)) < 0.01);
    a.resize(500, 400, 1.25);
    const Frame g = *a.frame(Panel::Colors);
    CHECK(g.x >= 0);
    CHECK(g.x + g.w <= 400);
}

TEST_CASE("panels do not cover each other where the window has room for them") {
    // Whether two boxes have a place in common.
    auto meet = [](Frame a, Frame b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; };
    App a = small();
    const std::pair<double, double> sizes[] = {{1280, 800}, {1280, 720}, {1000, 500}, {3440, 1440}, {700, 1200}};
    for (auto [w, h] : sizes) {
        a.resize(w, h, 1);
        while (a.drawing.layers().size() < 4) a.drawing.add_layer();
        for (Panel p : MOVABLE) {
            const Frame f = *a.frame(p);
            CHECK(f.x >= 0);
            CHECK(f.x + f.w <= w);
            CHECK(f.y >= BAR_H);
            CHECK(f.y + f.h <= h);
            for (Panel q : MOVABLE)
                if (q != p) CHECK(!meet(f, *a.frame(q)));
        }
    }
}

TEST_CASE("nothing on the toolbar overlaps, however narrow the window is") {
    for (double w = 320; w < 1600; w += 7) {
        const auto parts = bar_parts(w);
        for (size_t i = 0; i < parts.size(); i++) {
            const Frame p = parts[i].at;
            CHECK(p.x >= 0);
            for (size_t j = 0; j < i; j++) {
                const Frame q = parts[j].at;
                CHECK((p.x >= q.x + q.w || q.x >= p.x + p.w));
            }
        }
    }
    CHECK(bar_parts(320).size() == 5);
    CHECK(bar_parts(480).size() == 6);
    CHECK(bar_parts(1280).size() == 14);
}

TEST_CASE("a new drawing is only begun after asking about the old one") {
    App a = small();
    // Nothing would be lost yet.
    with_ctrl(a, 'n');
    CHECK(!a.question);
    click(a, 300, 300);
    click_on(a, Panel::Bar, {What::New});
    CHECK((a.question == Question{false, Next::New}));
    // Meanwhile nothing else works.
    drag(a, 200, 500, 300, 500);
    with_ctrl(a, 'z');
    CHECK(state(a) == 1);
    CHECK(!is_clean(a));
    click_on(a, Panel::Question, {What::Answer, 2});
    CHECK(!a.question);
    CHECK(!is_clean(a));
    with_ctrl(a, 'n');
    click_on(a, Panel::Question, {What::Answer, 1});
    CHECK(is_clean(a));
    CHECK(!a.is_unsaved());
}

TEST_CASE("saving first goes on only when it is saved") {
    App a = small();
    click(a, 300, 300);
    with_ctrl(a, 'q');
    plain(a, KEY_ENTER);
    CHECK(a.wish == Wish::Save);
    a.wish = Wish::Nothing;
    // The picker was closed without a name.
    a.has_not_saved();
    CHECK(a.wish == Wish::Nothing);
    CHECK(a.is_unsaved());
    with_ctrl(a, 's');
    a.has_saved("/tmp/x.brushfire");
    // A save that was not for quitting does not quit.
    CHECK(a.name() == "x.brushfire");
    CHECK(!a.is_unsaved());
    CHECK(a.wish == Wish::Save);
    a.wish = Wish::Nothing;
    click(a, 340, 300);
    with_ctrl(a, 'q');
    click_on(a, Panel::Question, {What::Answer, 0});
    CHECK(a.wish == Wish::Save);
    a.has_saved("/tmp/x.brushfire");
    CHECK(a.wish == Wish::Quit);
}

TEST_CASE("while a file is picked in another window, this one waits") {
    App a = small();
    click(a, 300, 300);
    a.go_away(true);
    drag(a, 200, 500, 400, 500);
    click_on(a, Panel::Bar, {What::Undo});
    with_ctrl(a, 'z');
    with_ctrl(a, 'n');
    CHECK(state(a) == 1);
    CHECK(!a.question);
    CHECK(a.wish == Wish::Nothing);
    CHECK(!a.note.empty());
    plain(a, KEY_ESCAPE);
    CHECK(a.wish == Wish::StopPicking);
    a.wish = Wish::Nothing;
    a.go_away(false);
    CHECK(a.note.empty());
    drag(a, 200, 500, 400, 500);
    CHECK(state(a) == 2);
}

TEST_CASE("closing the window while a file is picked still asks about the drawing") {
    App a = small();
    click(a, 300, 300);
    a.go_away(true);
    a.leave_for(Next::Quit);
    CHECK((a.question == Question{false, Next::Quit}));
    click_on(a, Panel::Question, {What::Answer, 2});
    CHECK(!a.question);
    CHECK(a.away);
    CHECK(a.wish == Wish::Nothing);
    a.leave_for(Next::Quit);
    click_on(a, Panel::Question, {What::Answer, 1});
    CHECK(a.wish == Wish::Quit);
}

TEST_CASE("not leaving after all also counts for the save that goes on") {
    App a = small();
    click(a, 300, 300);
    with_ctrl(a, 'q');
    plain(a, KEY_ENTER);
    a.go_away(true);
    a.leave_for(Next::Quit);
    plain(a, KEY_ESCAPE);
    a.wish = Wish::Nothing;
    a.go_away(false);
    a.has_saved("/tmp/x.brushfire");
    CHECK(a.wish == Wish::Nothing);
    CHECK(!a.is_unsaved());
}

TEST_CASE("going back to what was saved leaves nothing to save") {
    App a = small();
    click(a, 300, 300);
    a.has_saved("/tmp/x.brushfire");
    click(a, 340, 300);
    CHECK(a.is_unsaved());
    with_ctrl(a, 'z');
    CHECK(!a.is_unsaved());
    with_ctrl(a, 'z');
    CHECK(a.is_unsaved());
}

TEST_CASE("closing the window in the middle of a stroke asks about that stroke") {
    App a = small();
    a.press(Button::Left, hand(300, 300, 0));
    a.follow(hand(350, 300, 8));
    a.leave_for(Next::Quit);
    CHECK((a.question == Question{false, Next::Quit}));
    CHECK(!a.drawing.is_drawing());
}

TEST_CASE("the zoom button shows full size, and then all of the drawing") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    a.camera = {.x = 90'000, .y = 90'000, .zoom = 0.5};
    click_on(a, Panel::Bar, {What::Zoom});
    CHECK(a.camera.zoom == 1);
    click_on(a, Panel::Bar, {What::Zoom});
    const auto p = a.camera.to_canvas(640, 424);
    CHECK(std::abs(p.x - 300) < 8);
    CHECK(std::abs(p.y - 300) < 8);
}

TEST_CASE("messages go away by themselves") {
    App a = small();
    a.say("hello");
    a.tick(9'000'000'000);
    a.tick(11'200'000'000);
    CHECK(a.note == "hello");
    // Another one begins from the start again.
    a.say("there");
    a.tick(12'000'000'000);
    a.tick(14'200'000'000);
    CHECK(a.note == "there");
    a.tick(14'300'000'000);
    CHECK(a.note.empty());
    // It takes longer to read a long one.
    std::string text;
    for (int i = 0; i < 20; i++) text += "word ";
    a.say(text);
    a.tick(20'000'000'000);
    a.tick(26'900'000'000);
    CHECK(a.note == text);
    a.tick(27'000'000'000);
    CHECK(a.note.empty());
}

// Shapes

namespace {

// Draws about a circle around a place, and leaves the button down.
void swing(App& a, double x, double y, double r) {
    a.press(Button::Left, hand(x + r, y, 0));
    for (uint64_t i = 1; i <= 60; i++) {
        const double t = double(i) / 60 * 6.2, off = r + 4 * std::sin(t * 3);
        a.follow(hand(x + off * std::cos(t), y + off * std::sin(t), i * 8));
    }
}

using Size = std::pair<int64_t, int64_t>;
// The size of what is painted, as far as it is at least half as strong as paint can be.
Size size_of(const App& a) {
    const Area b = a.drawing.bounds().value_or(Area{});
    Area seen{b.x1, b.y1, b.x0, b.y0};
    for (int64_t y = b.y0; y < b.y1; y++)
        for (int64_t x = b.x0; x < b.x1; x++) {
            if ((a.drawing.pixel(x, y) >> 24) < 128) continue;
            seen = {std::min(seen.x0, x), std::min(seen.y0, y), std::max(seen.x1, x + 1), std::max(seen.y1, y + 1)};
        }
    return {seen.x1 - seen.x0, seen.y1 - seen.y0};
}

constexpr paint::Grip edge(double x, double y) { return {.kind = paint::GripKind::Edge, .x = x, .y = y}; }

}  // namespace

TEST_CASE("s makes a circle perfect, also before the hand lets go") {
    for (bool early : {false, true}) {
        App a = small();
        set(a, Tool::Ink).smooth = 0;  // which would make it smaller
        swing(a, 400, 400, 120);
        if (!early) a.release(Button::Left, hand(519, 390, 500));
        plain(a, 's');
        if (early) {
            // What the hand does until it lets go does not count any more.
            a.follow(hand(700, 700, 600));
            a.release(Button::Left, hand(700, 700, 610));
        }
        a.tick(0);
        const auto [w, h] = size_of(a);
        CHECK(std::abs(w - h) <= 1);
        CHECK(w > 235);
        CHECK(w < 260);
        CHECK(a.handles().size() == 10);
        CHECK(a.is_unsaved());
        with_ctrl(a, 'z');
        CHECK(a.handles().empty());
        CHECK(state(a) == 1);
    }
}

TEST_CASE("s says so if there is nothing to make perfect") {
    App a = small();
    plain(a, 's');
    CHECK(!a.note.empty());
    CHECK(!a.drawing.has_shape());
}

TEST_CASE("shapes are drawn from corner to corner, and pulled by their handles") {
    App a = small();
    set(a, Tool::Ink).size = 10;
    plain(a, 'r');
    drag(a, 200, 200, 400, 300);
    CHECK((size_of(a) == Size{210, 110}));
    const auto [x, y] = handle(a, edge(1, 0));
    a.follow(hand(x + 3, y, 100));
    CHECK(a.cursor() == Cursor::Move);
    CHECK(!a.ring());
    drag(a, x, y, x + 50, y + 30);
    CHECK((size_of(a) == Size{260, 110}));
    const auto c = handle(a, edge(1, 1));
    drag(a, c.x, c.y, c.x + 250, c.y + 100);
    CHECK((size_of(a) == Size{510, 210}));
    const auto m = handle(a, {.kind = paint::GripKind::Whole});
    drag(a, m.x, m.y, m.x - 100, m.y + 40);
    CHECK((size_of(a) == Size{510, 210}));
    CHECK((a.drawing.pixel(100, 300) >> 24) == 255);
    CHECK(a.drawing.pixel(200, 205) == 0);
    // Each pull can be taken back by itself.
    for (int i = 0; i < 3; i++) with_ctrl(a, 'z');
    a.tick(0);
    CHECK((size_of(a) == Size{210, 110}));
    with_ctrl(a, 'z');
    CHECK(!a.drawing.bounds());
}

TEST_CASE("shift makes a square, and also when it is pressed on the way") {
    App a = small();
    set(a, Tool::Ink).size = 10;
    plain(a, 'r');
    a.press(Button::Left, hand(200, 200, 0));
    a.follow(hand(300, 240, 10));
    a.key(KEY_SHIFT, {.shift = true}, false);
    a.tick(0);
    CHECK((size_of(a) == Size{110, 110}));
    a.key_up(KEY_SHIFT, {});
    a.tick(0);
    CHECK((size_of(a) == Size{110, 50}));
    a.release(Button::Left, hand(300, 240, 20));
}

TEST_CASE("painting goes on right inside a shape, which is done then") {
    App a = small();
    plain(a, 'o');
    drag(a, 200, 200, 500, 500);
    CHECK(a.drawing.has_shape());
    plain(a, 'o');
    drag(a, 300, 350, 400, 350);
    CHECK(!a.drawing.has_shape());
    CHECK(state(a) == 2);
    CHECK((a.drawing.pixel(350, 350) >> 24) == 255);
}

TEST_CASE("a click is no shape, and leaves no color behind") {
    App a = small();
    plain(a, 't');
    click(a, 300, 300);
    CHECK(!a.drawing.has_shape());
    CHECK(!a.is_unsaved());
    CHECK(a.recent.empty());
}

TEST_CASE("enter and escape are done with a shape, and escape then with drawing them") {
    App a = small();
    plain(a, 'n');
    for (uint32_t key : {KEY_ENTER, KEY_ESCAPE}) {
        drag(a, 200, 300, 400, 320);
        CHECK(a.drawing.has_shape());
        plain(a, key);
        CHECK(!a.drawing.has_shape());
        CHECK(a.draws == Draws::Line);
    }
    plain(a, KEY_ESCAPE);
    CHECK(a.draws == Draws::Free);
}

TEST_CASE("a line that is taken back and drawn again is another plank") {
    App a = small();
    a.take("wood-plank");
    plain(a, 'n');
    auto drawn = [&](uint64_t ms) {
        a.press(Button::Left, hand(200, 300, ms));
        a.follow(hand(700, 320, ms + 10));
        a.release(Button::Left, hand(700, 320, ms + 20));
        a.tick(0);
        return a.drawing.layer().sheet.tile(0, {1, 1})->pixels;
    };
    const auto first = drawn(0);
    with_ctrl(a, 'z');
    CHECK(drawn(1000) != first);
}

TEST_CASE("the app goes on until a large shape is painted, though nothing happens any more") {
    App a = small();
    a.take("pooling-watercolor");
    a.library.sliders("pooling-watercolor")->size = 200;
    plain(a, 'n');
    drag(a, 200, 200, 900, 600);
    int pictures = 0;
    for (; a.is_busy() && pictures < 100; pictures++) a.tick(2'000'000'000 + uint64_t(pictures) * 16'000'000);
    CHECK(pictures > 1);
    CHECK(pictures < 100);
    CHECK(!a.drawing.is_behind());
    CHECK(paints_at(a, 550, 400));
}

TEST_CASE("a shape that is saved halfway is not begun a second time") {
    App a = small();
    plain(a, 'r');
    a.press(Button::Left, hand(200, 200, 0));
    a.follow(hand(300, 300, 10));
    a.drawing.settle();
    a.follow(hand(500, 500, 20));
    a.release(Button::Left, hand(500, 500, 30));
    CHECK(!a.drawing.has_shape());
    CHECK(state(a) == 1);
}

TEST_CASE("a shape on a hidden layer is not drawn, and the panel keeps its handles from the hand") {
    App a = small();
    plain(a, 'r');
    a.drawing.toggle_layer(0);
    drag(a, 200, 200, 400, 300);
    CHECK(!a.drawing.has_shape());
    CHECK(!a.note.empty());
    a.drawing.toggle_layer(0);
    // Its right side is under the panels.
    drag(a, 700, 300, 1160, 400);
    const auto [x, y] = handle(a, edge(1, 0));
    a.follow(hand(x, y, 200));
    CHECK(a.hover);
    CHECK(!a.grip());
}

TEST_CASE("a line goes where the pen is, also in a view that is turned and mirrored") {
    App a = small();
    a.camera.zoom_to(640, 400, 2);
    plain(a, 'h');
    plain(a, '.');
    plain(a, '.');
    CHECK(a.camera.flipped);
    CHECK(std::abs(a.camera.turn - 0.523598) < 0.0001);
    const auto p = a.camera.to_canvas(300, 300), q = a.camera.to_canvas(500, 380);
    drag(a, 300, 300, 500, 380);
    CHECK(a.drawing.pixel(int64_t(std::floor((p.x + q.x) / 2)), int64_t(std::floor((p.y + q.y) / 2))) == 0xff000000);
    // The dropper finds it there as well.
    a.choose(0xff0000);
    plain(a, 'i');
    click(a, 400, 340);
    CHECK(a.color.rgb() == 0);
}

TEST_CASE("shift turns the canvas instead of moving it, and stops where it is upright") {
    App a = small();
    a.key(KEY_SHIFT, {.shift = true}, false);
    // From the right of the middle to below it is a quarter turn.
    drag(a, Button::Middle, 940, 400, 645, 700);
    CHECK(std::abs(a.camera.turn - 1.570796) < 0.00001);
    const auto p = a.camera.to_canvas(640, 400);
    CHECK(std::abs(p.x - 640) < 0.001);
    CHECK(std::abs(p.y - 400) < 0.001);
    CHECK(!a.is_holding());
    drag(a, Button::Middle, 640, 700, 940, 410);
    CHECK(a.camera.turn == 0);
    CHECK(a.camera.is_upright());
    a.key_up(KEY_SHIFT, {});
}

TEST_CASE("the view does not turn under a hand that paints") {
    App a = small();
    a.press(Button::Left, hand(300, 300, 0));
    plain(a, 'h');
    plain(a, ',');
    CHECK(a.camera.is_upright());
    a.release(Button::Left, hand(300, 300, 50));
    plain(a, 'h');
    CHECK(a.camera.flipped);
    plain(a, 'h');
    CHECK(a.camera.is_upright());
}

TEST_CASE("the zoom button and F set the view upright, and files never hold a turn") {
    App a = small();
    a.camera.zoom_to(0, 0, 0.5);
    plain(a, 'h');
    plain(a, ',');
    const auto p = a.camera.to_canvas(640, 400);
    const paint::Camera kept = a.upright();
    const auto k = kept.to_canvas(640, 400);
    CHECK(kept.is_upright());
    CHECK(std::abs(k.x - p.x) < 0.001);
    CHECK(std::abs(k.y - p.y) < 0.001);
    click_on(a, Panel::Bar, {What::Zoom});
    CHECK((a.camera == kept));
    click_on(a, Panel::Bar, {What::Zoom});
    CHECK(a.camera.zoom == 1);
    drag(a, 200, 300, 400, 300);
    plain(a, 'h');
    plain(a, 'f');
    CHECK(a.camera.is_upright());
}

TEST_CASE("a shape is as wide and as high as the hand drew it, however the canvas is turned") {
    for (bool flip : {false, true}) {
        App a = small();
        if (flip) plain(a, 'h');
        for (int i = 0; i < 3; i++) plain(a, '.');
        plain(a, 'r');
        drag(a, 300, 300, 500, 420);
        const auto box = a.handle_box();
        REQUIRE(box);
        const auto& b = *box;
        const double x0 = std::min(b[0].x, b[2].x), x1 = std::max(b[0].x, b[2].x);
        // The handles are a little outside of the line, to the same distance on each side.
        CHECK(std::abs(b[0].y - b[1].y) < 0.001);
        CHECK(std::abs(x0 + x1 - 800) < 0.001);
        CHECK(std::abs((x1 - x0) - std::abs(b[2].y - b[0].y) - 80) < 0.001);
    }
}

TEST_CASE("exporting asks what should be in the picture") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    with_ctrl(a, 'e');
    CHECK((a.question == Question{true}));
    CHECK(a.wish == Wish::Nothing);
    click_on(a, Panel::Question, {What::Answer, 2});
    CHECK(!a.question);
    CHECK(a.wish == Wish::Nothing);
    click_on(a, Panel::Bar, {What::Export});
    click_on(a, Panel::Question, {What::Bare});
    CHECK((a.question == Question{true}));
    CHECK(a.bare);
    plain(a, KEY_ENTER);
    CHECK(!a.question);
    CHECK(a.wish == Wish::Export);
    CHECK(!a.part);
    CHECK(!a.cutting);
    a.wish = Wish::Nothing;
    // The tick is still there the next time.
    with_ctrl(a, 'e');
    CHECK(a.bare);
    plain(a, KEY_ESCAPE);
    CHECK(a.wish == Wish::Nothing);
}

TEST_CASE("asking again what to export lets go of the box that is being drawn") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    with_ctrl(a, 'e');
    click_on(a, Panel::Question, {What::Answer, 1});
    REQUIRE(a.cutting);
    a.press(Button::Left, hand(150, 250, 0));
    a.follow(hand(300, 350, 10));
    with_ctrl(a, 'e');
    a.release(Button::Left, hand(450, 350, 20));
    CHECK(a.question);
    CHECK(a.wish == Wish::Nothing);
    CHECK(!a.part);
}

TEST_CASE("a part of the canvas is chosen with a box, however the canvas is seen") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    const uint64_t was = state(a);
    const paint::Camera before = a.camera;
    for (bool turned : {false, true}) {
        a.camera = before;
        if (turned) {
            plain(a, 'h');
            for (int i = 0; i < 6; i++) plain(a, '.');
        }
        with_ctrl(a, 'e');
        click_on(a, Panel::Question, {What::Answer, 1});
        CHECK(a.cutting);
        CHECK(a.wish == Wish::Nothing);
        CHECK(!a.ring());
        // Neither a click nor a place without anything on it will do.
        click(a, 300, 300);
        CHECK(a.cutting);
        CHECK(a.wish == Wish::Nothing);
        const auto e = a.camera.to_window(500, 700);
        drag(a, e.x, e.y, e.x + 40, e.y + 40);
        CHECK(a.cutting);
        CHECK(a.wish == Wish::Nothing);
        CHECK(says(a, "Nothing is drawn there"));
        const auto p = a.camera.to_window(180, 280), q = a.camera.to_window(301, 330);
        a.press(Button::Left, hand(q.x, q.y, 0));
        a.follow(hand(p.x, p.y, 9));
        CHECK(a.cut_box());
        a.release(Button::Left, hand(p.x, p.y, 9));
        CHECK((a.part == Area{180, 280, 301, 330}));
        CHECK(a.wish == Wish::Export);
        CHECK(!a.cutting);
        CHECK(!a.cut_box());
        a.wish = Wish::Nothing;
    }
    // Everything is all of it again.
    with_ctrl(a, 'e');
    plain(a, KEY_ENTER);
    CHECK(!a.part);
    CHECK(state(a) == was);
}

TEST_CASE("Esc stops choosing a part, and the hand paints again") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    with_ctrl(a, 'e');
    click_on(a, Panel::Question, {What::Answer, 1});
    a.press(Button::Left, hand(150, 250, 0));
    a.follow(hand(300, 350, 9));
    plain(a, KEY_ESCAPE);
    a.release(Button::Left, hand(300, 350, 20));
    CHECK(!a.cutting);
    CHECK(a.wish == Wish::Nothing);
    CHECK(state(a) == 1);
    drag(a, 200, 500, 400, 500);
    CHECK(state(a) == 2);
}

TEST_CASE("6 blends, which needs paint on the layer and no color") {
    App a = small();
    plain(a, '6');
    CHECK(a.brush().make == paint::basic(Tool::Blend));
    drag(a, 200, 300, 400, 300);
    CHECK(says(a, "nothing on “Layer 1” to blend"));
    CHECK(state(a) == 0);
    plain(a, '3');
    a.choose(0xff0000);
    drag(a, 200, 300, 400, 300);
    const size_t recent = a.recent.size();
    a.color = {0.5, 1, 1};
    plain(a, '6');
    drag(a, 300, 300, 500, 300);
    CHECK(state(a) == 2);
    CHECK(a.recent.size() == recent);
    CHECK(paints_at(a, 425, 300));
    // The eraser goes back to it, but whoever takes a color wants to paint.
    plain(a, 'e');
    plain(a, 'e');
    CHECK(a.brush().make == paint::basic(Tool::Blend));
    a.choose(0x00ff00);
    CHECK(a.brush().make == paint::basic(Tool::Marker));
    plain(a, 'e');
    plain(a, 'e');
    CHECK(a.brush().make == paint::basic(Tool::Marker));
}

TEST_CASE("G fills with the color, and says so when it cannot") {
    App a = small();
    plain(a, 'g');
    CHECK(a.draws == Draws::Fill);
    a.follow(hand(300, 300, 0));
    CHECK(!a.ring());
    click(a, 300, 300);
    CHECK(says(a, "not closed off"));
    CHECK(state(a) == 0);
    CHECK(a.recent.empty());
    // A box around the place, drawn as a shape.
    plain(a, 'r');
    drag(a, 200, 200, 500, 400);
    plain(a, 'g');
    a.choose(0x0080ff);
    click(a, 300, 300);
    CHECK(a.drawing.pixel(300, 252) == 0xffff8000);
    CHECK(a.recent[0] == 0x0080ff);
    const uint64_t was = state(a);
    // The blending brush has no color, but whoever fills wants the one that is chosen.
    plain(a, '6');
    CHECK(a.draws == Draws::Free);
    a.color = {0, 1, 1};
    plain(a, 'g');
    click(a, 300, 300);
    CHECK(state(a) == was + 1);
    CHECK(a.drawing.pixel(300, 252) == 0xff0000ff);
    // The eraser clears.
    plain(a, 'e');
    CHECK(a.draws == Draws::Free);
    plain(a, 'g');
    click(a, 300, 300);
    CHECK(a.drawing.pixel(300, 252) == 0);
    click(a, 300, 300);
    CHECK(says(a, "to clear"));
    plain(a, 'g');
    CHECK(a.draws == Draws::Free);
}

// Pieces of a layer

namespace {

// Draws a line around a box with the left button.
void rope_around(App& a, double x0, double y0, double x1, double y1) {
    const paint::Point places[] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0 + 5}};
    a.press(Button::Left, hand(x0, y0, 0));
    for (uint64_t i = 1; i < 5; i++)
        for (uint64_t k = 1; k <= 10; k++) {
            const double t = double(k) / 10;
            const paint::Point p = places[i - 1], q = places[i];
            a.follow(hand(p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, i * 100 + k * 8));
        }
    CHECK(a.rope().size() > 30);
    a.release(Button::Left, hand(x0, y0 + 5, 900));
    CHECK(a.rope().empty());
}

}  // namespace

TEST_CASE("M takes up what the hand draws a line around, and a drag inside moves it") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    drag(a, 200, 500, 400, 500);
    const uint64_t was = state(a);
    a.has_saved("/tmp/x.brushfire");
    plain(a, 'm');
    CHECK(a.draws == Draws::Select);
    rope_around(a, 150, 250, 450, 350);
    CHECK(!a.handles().empty());
    CHECK(!a.is_unsaved());
    CHECK(!a.ring());
    CHECK(a.cursor() == Cursor::Cross);
    a.follow(hand(300, 300, 1000));
    CHECK(a.cursor() == Cursor::Move);
    drag(a, 300, 300, 340, 380);
    CHECK(!paints_at(a, 300, 300));
    CHECK(paints_at(a, 340, 380));
    CHECK(paints_at(a, 300, 500));
    CHECK(a.is_unsaved());
    drag(a, 340, 380, 350, 400);
    with_ctrl(a, 'z');
    a.tick(0);
    CHECK(paints_at(a, 340, 380));
    CHECK(!paints_at(a, 350, 400));
    plain(a, KEY_ENTER);
    CHECK(a.handles().empty());
    CHECK(state(a) == was + 1);
    CHECK(a.draws == Draws::Select);
    with_ctrl(a, 'z');
    CHECK(paints_at(a, 300, 300));
    CHECK(!a.is_unsaved());
}

TEST_CASE("a piece is set down by a click beside it, by escape and by taking a brush") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    const uint64_t was = state(a);
    with_ctrl(a, 'a');
    CHECK(a.drawing.has_handles());
    CHECK(a.draws == Draws::Select);
    click(a, 700, 600);
    CHECK(!a.drawing.has_handles());
    CHECK(a.note == "");
    CHECK(state(a) == was);
    with_ctrl(a, 'a');
    plain(a, KEY_ESCAPE);
    CHECK(!a.drawing.has_handles());
    CHECK(a.draws == Draws::Select);
    plain(a, KEY_ESCAPE);
    CHECK(a.draws == Draws::Free);
    with_ctrl(a, 'a');
    drag(a, 300, 300, 300, 400);
    // Whoever takes a brush wants to paint, and what was moved stays where it is.
    plain(a, '1');
    CHECK(a.draws == Draws::Free);
    CHECK(!a.drawing.has_handles());
    drag(a, 300, 600, 500, 600);
    CHECK(paints_at(a, 300, 400));
    CHECK(paints_at(a, 400, 600));
    CHECK(state(a) == was + 2);
}

TEST_CASE("delete takes a piece away, and undoing brings it back") {
    App a = small();
    drag(a, 200, 300, 400, 300);
    with_ctrl(a, 'a');
    plain(a, KEY_DELETE);
    CHECK(!paints_at(a, 300, 300));
    CHECK(a.handles().empty());
    with_ctrl(a, 'z');
    CHECK(paints_at(a, 300, 300));
    // Without a piece, the key does nothing.
    plain(a, KEY_DELETE);
    CHECK(paints_at(a, 300, 300));
}

TEST_CASE("it says why nothing can be taken up, and what is around there can be selected all the same") {
    App a = small();
    with_ctrl(a, 'a');
    CHECK(says(a, "nothing on"));
    CHECK(a.draws == Draws::Free);
    drag(a, 200, 300, 400, 300);
    plain(a, 'm');
    rope_around(a, 600, 300, 700, 400);
    CHECK(says(a, "Paint only goes in there"));
    CHECK(a.handles().empty());
    CHECK(a.drawing.area());
    plain(a, 'k');
    with_ctrl(a, 'a');
    CHECK(says(a, "alpha locked"));
    CHECK(a.handles().empty());
    rope_around(a, 150, 250, 450, 350);
    CHECK(a.handles().empty());
    CHECK(a.drawing.area());
}

// Areas that paint keeps to

TEST_CASE("after M and a line around it, paint only goes in there, until Ctrl+D") {
    App a = small();
    plain(a, 'm');
    rope_around(a, 300, 200, 500, 600);
    plain(a, '3');
    CHECK(a.draws == Draws::Free);
    CHECK(a.drawing.area());
    drag(a, 200, 300, 700, 300);
    CHECK(paints_at(a, 400, 300));
    CHECK(!paints_at(a, 250, 300));
    CHECK(!paints_at(a, 600, 300));
    CHECK(a.note.find("beside") == std::string::npos);
    // Also on another layer, and with the eraser.
    a.drawing.add_layer();
    drag(a, 200, 400, 700, 400);
    CHECK(paints_at(a, 400, 400));
    CHECK(!paints_at(a, 600, 400));
    const uint64_t was = state(a);
    drag(a, 600, 500, 700, 500);
    CHECK(says(a, "beside the selected area"));
    CHECK(state(a) == was);
    with_ctrl(a, 'd');
    CHECK(!a.drawing.area());
    drag(a, 600, 500, 700, 500);
    CHECK(paints_at(a, 650, 500));
    // Within it the eraser leaves what is beside it.
    plain(a, 'm');
    rope_around(a, 630, 450, 660, 550);
    take(a, Tool::Eraser);
    drag(a, 600, 500, 700, 500);
    CHECK(!paints_at(a, 645, 500));
    CHECK(paints_at(a, 610, 500));
    CHECK(paints_at(a, 690, 500));
}

TEST_CASE("the paint in an area goes back where it was when a brush is taken, and the area stays") {
    App a = small();
    drag(a, 200, 300, 600, 300);
    const uint64_t was = state(a);
    plain(a, 'm');
    rope_around(a, 300, 250, 400, 350);
    CHECK(!a.handles().empty());
    plain(a, '1');
    CHECK(a.handles().empty());
    CHECK(a.drawing.area());
    CHECK(state(a) == was);
    // It is taken up again by whoever wants to move it.
    plain(a, 'm');
    CHECK(!a.handles().empty());
    drag(a, 350, 300, 350, 500);
    plain(a, '1');
    CHECK(!a.drawing.area());
    CHECK(!paints_at(a, 350, 300));
    CHECK(paints_at(a, 350, 500));
    CHECK(paints_at(a, 250, 300));
}

TEST_CASE("the button for areas takes up what is in there, as M does") {
    App a = small();
    drag(a, 200, 300, 600, 300);
    click_on(a, Panel::Brushes, {What::Draws, uint64_t(Draws::Select)});
    CHECK(a.draws == Draws::Select);
    rope_around(a, 300, 250, 400, 350);
    click_on(a, Panel::Brushes, {What::Draws, uint64_t(Draws::Free)});
    CHECK(a.handles().empty());
    CHECK(a.drawing.area());
    click_on(a, Panel::Brushes, {What::Draws, uint64_t(Draws::Select)});
    CHECK(!a.handles().empty());
}

TEST_CASE("shift adds to an area and alt takes away from it, and so do the buttons") {
    App a = small();
    auto in = [&](double x, double y) {
        const paint::Point p = a.camera.to_canvas(x, y);
        return a.drawing.area() && a.drawing.area()->has(int64_t(std::floor(p.x)), int64_t(std::floor(p.y)));
    };
    plain(a, 'm');
    rope_around(a, 200, 200, 300, 300);
    CHECK(in(250, 250));
    a.key(KEY_SHIFT, {.shift = true}, false);
    rope_around(a, 400, 200, 500, 300);
    a.key_up(KEY_SHIFT, {});
    CHECK(in(250, 250));
    CHECK(in(450, 250));
    a.key(KEY_ALT, {.alt = true}, false);
    rope_around(a, 190, 190, 260, 310);
    a.key_up(KEY_ALT, {});
    CHECK(!in(250, 250));
    CHECK(in(280, 250));
    CHECK(in(450, 250));
    click_on(a, Panel::Area, {What::Add});
    CHECK(a.joins == paint::Joins::Add);
    rope_around(a, 600, 200, 700, 300);
    click_on(a, Panel::Area, {What::Take});
    rope_around(a, 390, 190, 510, 310);
    CHECK(in(280, 250));
    CHECK(!in(450, 250));
    CHECK(in(650, 250));
    // The same button once more, and the next one is a new area.
    click_on(a, Panel::Area, {What::Take});
    CHECK(a.joins == paint::Joins::New);
    rope_around(a, 600, 400, 700, 500);
    CHECK(!in(650, 250));
    CHECK(in(650, 450));
    click_on(a, Panel::Area, {What::Invert});
    CHECK(in(650, 250));
    CHECK(!in(650, 450));
    with_ctrl(a, 'i');
    CHECK(!in(650, 250));
    click_on(a, Panel::Area, {What::Drop});
    CHECK(!a.drawing.area());
    a.key(KEY_ALT, {.alt = true}, false);
    rope_around(a, 200, 200, 300, 300);
    a.key_up(KEY_ALT, {});
    CHECK(says(a, "no selected area"));
    CHECK(!a.drawing.area());
    drag(a, 200, 200, 300, 200);
    CHECK(says(a, "no room"));
    rope_around(a, 200, 200, 300, 300);
    a.key(KEY_ALT, {.alt = true}, false);
    rope_around(a, 190, 190, 310, 310);
    a.key_up(KEY_ALT, {});
    CHECK(says(a, "Nothing is left"));
    CHECK(!a.drawing.area());
}

TEST_CASE("an area can be a rectangle or an ellipse, which stand upright on a turned canvas") {
    App a = small();
    auto in = [&](double x, double y) {
        const paint::Point p = a.camera.to_canvas(x, y);
        return a.drawing.area()->has(int64_t(std::floor(p.x)), int64_t(std::floor(p.y)));
    };
    a.camera.turn_to(640, 400, 0.6);
    plain(a, 'm');
    auto next = [&] {
        a.key('m', {.shift = true}, false);
        a.key_up('m', {});
    };
    next();
    CHECK(a.outline == Outline::Rectangle);
    drag(a, 300, 200, 500, 400);
    REQUIRE(a.drawing.area());
    CHECK(in(303, 203));
    CHECK(in(497, 203));
    CHECK(in(303, 397));
    CHECK(!in(297, 300));
    CHECK(!in(400, 403));
    next();
    CHECK(a.outline == Outline::Ellipse);
    drag(a, 500, 400, 300, 200);
    CHECK(in(400, 300));
    CHECK(in(400, 203));
    CHECK(in(497, 300));
    CHECK(!in(310, 210));
    CHECK(!in(490, 390));
    next();
    CHECK(a.outline == Outline::Freehand);
}

TEST_CASE("a click beside an area, escape and undoing let go of it, and the dropper goes first") {
    App a = small();
    plain(a, 'm');
    CHECK(a.frame(Panel::Area));
    rope_around(a, 300, 200, 500, 400);
    CHECK(a.drawing.area());
    click(a, 700, 600);
    CHECK(!a.drawing.area());
    rope_around(a, 300, 200, 500, 400);
    plain(a, '1');
    CHECK(!a.frame(Panel::Area));
    plain(a, 'i');
    CHECK(a.picking);
    plain(a, KEY_ESCAPE);
    CHECK(!a.picking);
    CHECK(a.drawing.area());
    plain(a, KEY_ESCAPE);
    CHECK(!a.drawing.area());
    CHECK(a.draws == Draws::Free);
    // The paint in it goes back with it, and the hand still selects.
    drag(a, 200, 300, 600, 300);
    plain(a, 'm');
    rope_around(a, 300, 200, 500, 400);
    CHECK(!a.handles().empty());
    plain(a, KEY_ESCAPE);
    CHECK(a.handles().empty());
    CHECK(!a.drawing.area());
    CHECK(a.draws == Draws::Select);
    plain(a, KEY_ESCAPE);
    CHECK(a.draws == Draws::Free);
}

TEST_CASE("delete empties an area on the marked layer, also with a brush in the hand") {
    App a = small();
    drag(a, 200, 300, 600, 300);
    plain(a, 'm');
    rope_around(a, 300, 200, 400, 400);
    plain(a, '1');
    plain(a, KEY_DELETE);
    CHECK(!paints_at(a, 350, 300));
    CHECK(paints_at(a, 250, 300));
    CHECK(paints_at(a, 500, 300));
    CHECK(a.drawing.area());
    plain(a, KEY_DELETE);
    CHECK(says(a, "nothing of “Layer 1” in the selected area"));
    with_ctrl(a, 'z');
    CHECK(paints_at(a, 350, 300));
}

TEST_CASE("another layer that is marked while areas are selected gives what it has in there") {
    App a = small();
    drag(a, 200, 300, 600, 300);
    a.drawing.add_layer();
    plain(a, 'm');
    rope_around(a, 300, 200, 400, 400);
    CHECK(a.handles().empty());
    click_on(a, Panel::Layers, {What::Layer, a.drawing.layers()[0].id});
    CHECK(a.drawing.at() == 0);
    CHECK(!a.handles().empty());
    drag(a, 350, 300, 350, 500);
    CHECK(paints_at(a, 350, 500));
    CHECK(!paints_at(a, 350, 300));
}

// Not in the old app.

TEST_CASE("a wheel that is pushed to its side changes nothing on a slider") {
    App a = small();
    const auto [x, y] = middle_of(a, Panel::Bar, {What::Size});
    a.wheel(1, 0, hand(x, y, 0));
    CHECK(a.brush().size == paint::FRESH[0].size);
    a.wheel(1, 0, hand(300, 300, 0));
    CHECK(a.camera.x == 60);
}

TEST_CASE("another drawing is shown without the line that the hand was drawing around the old one") {
    App a = small();
    click(a, 300, 300);
    a.has_saved("/tmp/x.brushfire");
    plain(a, 'm');
    a.press(Button::Left, hand(200, 200, 0));
    a.follow(hand(400, 200, 10));
    CHECK(a.rope().size() == 2);
    with_ctrl(a, 'n');
    CHECK(a.rope().empty());
    CHECK(!a.is_holding());
}

namespace {

void shift_click(App& a, double x, double y) {
    a.key(KEY_SHIFT, {.shift = true}, false);
    click(a, x, y);
    a.key_up(KEY_SHIFT, {});
}

}  // namespace

TEST_CASE("shift and a click draw a straight line from where the last stroke ended") {
    App a = small();
    drag(a, 200, 200, 300, 300);
    const uint64_t was = state(a);
    shift_click(a, 500, 300);
    CHECK(alpha_at(a, 400, 300) == 255);
    CHECK(!paints_at(a, 350, 250));
    CHECK(state(a) == was + 1);
    // The next one goes on from there.
    shift_click(a, 500, 500);
    CHECK(alpha_at(a, 500, 400) == 255);
    with_ctrl(a, 'z');
    CHECK(!paints_at(a, 500, 400));
    CHECK(alpha_at(a, 400, 300) == 255);
    with_ctrl(a, 'z');
    CHECK(!paints_at(a, 400, 300));
    CHECK(alpha_at(a, 250, 250) == 255);
    // What was undone does not move the place that the next line comes from.
    shift_click(a, 300, 500);
    CHECK(alpha_at(a, 400, 500) == 255);
}

TEST_CASE("a straight line gets to the hand and is as wide everywhere, whatever the brush does otherwise") {
    App a = small();
    paint::Recipe r;
    r.size = 20, r.stabilization = r.motion_filtering = r.pressure_smoothing = 1;
    r.pressure_size = r.mouse_pressure = 1;
    a.take(a.library.add(r, ""));
    click(a, 200, 300);
    a.key(KEY_SHIFT, {.shift = true}, false);
    a.press(Button::Left, hand(600, 300, 100));
    a.tick(1'160'000'000);
    for (int x : {210, 400, 595}) for (int y : {292, 307}) CHECK(alpha_at(a, x, y) == 255);
}

TEST_CASE("the straight line does not trail the hand, and the stroke goes on with the button") {
    App a = small();
    set(a, Tool::Ink).smooth = 1;
    click(a, 200, 300);
    a.key(KEY_SHIFT, {.shift = true}, false);
    a.press(Button::Left, hand(600, 300, 100));
    a.key_up(KEY_SHIFT, {});
    a.tick(1'200'000'000);
    CHECK(alpha_at(a, 400, 300) == 255);
    CHECK(!a.tether());
    a.follow(hand(800, 300, 300));
    a.release(Button::Left, hand(800, 300, 400));
    CHECK(alpha_at(a, 590, 300) == 255);
    CHECK(alpha_at(a, 700, 300) == 255);
    CHECK(a.brush().smooth == 1);
    with_ctrl(a, 'z');
    CHECK(!paints_at(a, 400, 300));
    CHECK(!paints_at(a, 700, 300));
    CHECK(paints_at(a, 200, 300));
}

TEST_CASE("a straight line does not bend toward where the hand goes next") {
    App a = small();
    set(a, Tool::Ink).size = 4;
    click(a, 200, 300);
    a.key(KEY_SHIFT, {.shift = true}, false);
    a.press(Button::Left, hand(600, 300, 100));
    for (uint64_t i = 1; i <= 10; i++) a.follow(hand(600, 300 + double(i) * 30, 100 + i * 8));
    a.release(Button::Left, hand(600, 600, 200));
    a.tick(0);
    for (int x = 210; x < 590; x++) {
        CHECK((a.drawing.pixel(x, 299) >> 24) > 200);
        CHECK((a.drawing.pixel(x, 303) >> 24) < 60);
    }
}

TEST_CASE("the straight line comes from where the last stroke stopped painting") {
    App a = small();
    a.press(Button::Left, hand(200, 300, 0));
    a.follow(hand(300, 300, 50));
    with_ctrl(a, 'z');
    a.follow(hand(500, 100, 100));
    a.release(Button::Left, hand(500, 100, 110));
    shift_click(a, 300, 500);
    CHECK(paints_at(a, 300, 400));
    CHECK(!paints_at(a, 400, 300));
}

TEST_CASE("undoing while the button is held takes all of the straight line away") {
    App a = small();
    click(a, 200, 300);
    a.key(KEY_SHIFT, {.shift = true}, false);
    a.press(Button::Left, hand(600, 300, 100));
    a.tick(1'200'000'000);
    with_ctrl(a, 'z');
    CHECK(!paints_at(a, 400, 300));
    CHECK(paints_at(a, 200, 300));
    a.release(Button::Left, hand(600, 300, 300));
    CHECK(!paints_at(a, 400, 300));
}

TEST_CASE("without a stroke before it, shift and a click only click") {
    App a = small();
    shift_click(a, 500, 300);
    CHECK(paints_at(a, 500, 300));
    CHECK(a.drawing.bounds()->x0 > 480);
    // A new drawing has no last place, whatever was painted in the one before.
    a.has_saved("/tmp/x.brushfire");
    with_ctrl(a, 'n');
    shift_click(a, 200, 300);
    CHECK(paints_at(a, 200, 300));
    CHECK(!paints_at(a, 350, 300));
}

TEST_CASE("shift still makes squares after a stroke, and draws no line to them") {
    App a = small();
    click(a, 250, 250);
    plain(a, 'r');
    a.key(KEY_SHIFT, {.shift = true}, false);
    drag(a, 200, 200, 300, 240);
    a.key_up(KEY_SHIFT, {});
    CHECK((size_of(a) == Size{108, 108}));
    CHECK(!paints_at(a, 225, 225));
}

// The library panel, where the user keeps, finds and sorts brushes.
#include <algorithm>
#include <functional>
#include <random>

#include "app/acting.hpp"
#include "app/studio.hpp"

using namespace app;
using paint::Library, paint::Point, paint::Recipe;

namespace {

using Ids = std::vector<std::string>;
constexpr Panel LIBRARY = Panel::Library;

// Eight sets of six brushes: "A1" to "A6" in "Set A", with the ids "a1" to "a6", and so on. The first six are pinned.
std::vector<Library::Shipped> many_brushes() {
    std::vector<Library::Shipped> out;
    for (char set = 'A'; set <= 'H'; set++)
        for (char i = '1'; i <= '6'; i++) {
            Recipe r;
            r.name = std::string{set, i};
            r.size = float(5 * (i - '0'));
            r.hard = float(set - 'A') / 8;
            out.push_back({{char(set + 'a' - 'A'), i}, std::string("Set ") + set, std::make_shared<const Recipe>(r)});
        }
    return out;
}

// Somebody with a mouse, and the library open in front of them.
struct Somebody {
    App app;
    uint64_t ms = 0;

    explicit Somebody(double w = 1280, double h = 800, double scale = 1) : app(w, h, scale) {
        app.show_library(Library(many_brushes()));
        app.open_library();
    }
    Point at(Spot s) const { return middle_of(app, LIBRARY, s); }
    void press(Point p) { app.press(Button::Left, hand(p.x, p.y, ms)); }
    void let_go(Point p) { app.release(Button::Left, hand(p.x, p.y, ms)); }
    void go(Point p) { app.follow(hand(p.x, p.y, ms)); }
    void click(Point p) {
        ms += 1000;
        press(p);
        ms += 50;
        let_go(p);
    }
    void click(Spot s) { click(at(s)); }
    void click(Act a) { click(button(a)); }
    void twice(Spot s) {
        const Point p = at(s);
        click(p);
        ms += 100;
        press(p);
        ms += 50;
        let_go(p);
    }
    // Takes hold of something and goes to a place with it, without letting go.
    void drag(Spot s, Point to) {
        const Point from = at(s);
        ms += 1000;
        press(from);
        for (int i = 1; i <= 5; i++) {
            ms += 10;
            go({from.x + (to.x - from.x) * i / 5, from.y + (to.y - from.y) * i / 5});
        }
    }
    void drop(Spot s, Point to) {
        drag(s, to);
        let_go(to);
    }
    void wait(uint64_t some) {
        for (const uint64_t end = ms + some; ms < end; ms += 10) app.tick(1'000'000'000 + ms * 1'000'000);
    }
    void type(const std::string& text) { app.write(text); }

    static Spot button(Act a) { return {What::Act, uint64_t(a)}; }
    // The rows of a set and of a brush. That of the brush has to be on the panel.
    Spot group(size_t set) const { return {What::Group, FIXED_GROUPS + set}; }
    Spot row(const std::string& id) const {
        const Ids all = app.shown_brushes();
        return {What::Entry, uint64_t(std::find(all.begin(), all.end(), id) - all.begin())};
    }
    // Just above the row of a brush, or of a set.
    Point above(Spot s) const {
        const Point p = at(s);
        return {p.x, p.y - (s.what == What::Entry ? ENTRY_H : GROUP_H) / 2 + 2};
    }
    Point below(Spot s) const {
        const Point p = at(s);
        return {p.x, p.y + (s.what == What::Entry ? ENTRY_H : GROUP_H) / 2 - 2};
    }

    bool is_open() const { return app.frame(LIBRARY).has_value(); }
    LibraryFace face() const { return LibraryFace::of(app); }
    std::string name_in_hand() const { return app.brush().make->name; }
    const Ids& brushes(size_t set) const { return app.library.sets()[set].brushes; }
    std::string set_names() const {
        std::string out;
        for (const paint::Set& s : app.library.sets()) out += s.name.back();
        return out;
    }
};

constexpr Spot PINNED{What::Group, 0}, RECENT{What::Group, 1}, SEARCH{What::Search};

// And closes it again.
void check_studio_opens(App& a) {
    CHECK(a.studio);
    plain(a, KEY_ESCAPE);
    CHECK_FALSE(a.studio);
}

}  // namespace

TEST_CASE("the library opens and closes with its icon, with Shift+B, with its cross, with Escape and with Tab") {
    Somebody s;
    App& a = s.app;
    auto shift_b = [&] { a.key('b', {.shift = true}, false), a.key_up('b', {}); };
    a.close_library();
    click_on(a, Panel::Brushes, {What::Library});
    CHECK(s.is_open());
    click_on(a, Panel::Brushes, {What::Library});
    CHECK_FALSE(s.is_open());
    shift_b();
    CHECK(s.is_open());
    CHECK(a.frame(Panel::Brushes));
    shift_b();
    CHECK_FALSE(s.is_open());
    shift_b();
    s.click(Spot::close(LIBRARY));
    CHECK_FALSE(s.is_open());
    shift_b();
    plain(a, KEY_ESCAPE);
    CHECK_FALSE(s.is_open());
    shift_b();
    plain(a, KEY_TAB);
    CHECK_FALSE(s.is_open());
    CHECK_FALSE(a.frame(Panel::Brushes));
    // It does not come back with the others, because it covers the canvas.
    plain(a, KEY_TAB);
    CHECK_FALSE(s.is_open());
    CHECK(a.frame(Panel::Brushes));
}

TEST_CASE("Escape first ends what is there on the canvas, unless the pointer is on the library") {
    Somebody s;
    App& a = s.app;
    const Point canvas{100, 700};
    a.draws = Draws::Ellipse;
    s.go(canvas);
    plain(a, KEY_ESCAPE);
    CHECK(a.draws == Draws::Free);
    CHECK(s.is_open());
    plain(a, KEY_ESCAPE);
    CHECK_FALSE(s.is_open());
    a.open_library();
    a.draws = Draws::Ellipse;
    s.go(s.at(PINNED));
    plain(a, KEY_ESCAPE);
    CHECK_FALSE(s.is_open());
    CHECK(a.draws == Draws::Ellipse);
}

TEST_CASE("a click takes a brush and leaves the library open, and a double click opens the studio") {
    Somebody s;
    s.click(s.group(2));
    CHECK(s.app.shown_brushes() == Ids{"c1", "c2", "c3", "c4", "c5", "c6"});
    s.click(s.row("c3"));
    CHECK(s.name_in_hand() == "C3");
    CHECK(s.is_open());
    CHECK(s.app.note.empty());
    // It is on the Brush panel as well, although it is not pinned.
    CHECK(s.app.brush_rows().back() == "c3");
    s.twice(s.row("c5"));
    CHECK(s.name_in_hand() == "C5");
    check_studio_opens(s.app);
    s.app.say("");
    s.click(Act::Change);
    check_studio_opens(s.app);
    s.app.say("");
    with_ctrl(s.app, 'b');
    check_studio_opens(s.app);
    s.app.say("");
    s.click(Act::NewBrush);
    check_studio_opens(s.app);
    CHECK(s.app.library.count() == 48);
}

TEST_CASE("nothing on the library paints on the canvas or zooms it") {
    Somebody s;
    const Frame f = *s.app.frame(LIBRARY);
    const double zoom = s.app.camera.zoom;
    for (double y = f.y + 40; y < f.y + f.h; y += 23) {
        drag(s.app, f.x + 4, y, f.x + f.w - 4, y);
        s.app.wheel(0, 1, hand(f.x + f.w / 2, y, 0));
        s.app.key(KEY_ESCAPE, {}, false);
        s.app.open_library();
    }
    CHECK(is_clean(s.app));
    CHECK(s.app.camera.zoom == zoom);
}

TEST_CASE("the wheel and the bars go through the lists") {
    Somebody s;
    for (int i = 0; i < 20; i++) s.app.library.copy("a1");
    for (int i = 0; i < 20; i++) s.app.library.add_set("More");
    s.click(PINNED);
    s.click(s.group(0));
    const Ids all = s.app.shown_brushes();
    REQUIRE(all.size() == 26);
    auto first = [&] { return s.app.stock().first; };
    auto first_group = [&] { return s.app.stock().first_group; };
    const Point rows = s.at(s.row("a1")), groups = s.at(PINNED);
    s.app.wheel(0, -3, hand(rows.x, rows.y, s.ms));
    CHECK(first() == 3);
    CHECK(first_group() == 0);
    s.app.wheel(0, 100, hand(rows.x, rows.y, s.ms));
    CHECK(first() == 0);
    s.app.wheel(0, -100, hand(rows.x, rows.y, s.ms));
    CHECK(first() == all.size() - s.app.stock().rows);
    s.app.wheel(0, -1, hand(groups.x, groups.y, s.ms));
    CHECK(first_group() == 2);
    CHECK(first() == all.size() - s.app.stock().rows);
    s.app.wheel(0, -100, hand(groups.x, groups.y, s.ms));
    CHECK(first_group() == 30 - s.app.stock().groups_in_sight());

    const Frame f = *s.app.frame(LIBRARY);
    const double top = f.y + LISTS_Y, low = f.y + s.app.stock().foot() - 1;
    using First = std::function<size_t()>;
    for (const auto& [bar, at_first] : {std::pair{Spot{What::EntryBar}, First(first)}, std::pair{Spot{What::GroupBar}, First(first_group)}}) {
        s.drop(bar, {s.at(bar).x, low});
        CHECK(at_first() > 0);
        s.drop(bar, {s.at(bar).x, top});
        CHECK(at_first() == 0);
    }
    // Another set begins at its top.
    s.app.wheel(0, -100, hand(rows.x, rows.y, s.ms));
    s.click(s.group(1));
    CHECK(first() == 0);
}

TEST_CASE("the search looks through all sets, and what is typed there is no command") {
    Somebody s;
    App& a = s.app;
    s.click(s.group(1));
    s.click(SEARCH);
    CHECK(a.is_writing());
    const double size = a.brush().size;
    // As a keyboard does it: the key, and the letter that it writes.
    for (char c : std::string("e3")) {
        a.key(uint32_t(c), {}, false);
        s.type(std::string(1, c));
        a.key_up(uint32_t(c), {});
    }
    a.key('[', {}, false);
    CHECK(a.brush().size == size);
    CHECK(s.name_in_hand() == "A1");
    CHECK(a.shown_brushes() == Ids{"e3"});
    // The names of the sets tell the brushes apart now.
    CHECK(s.face().brushes.at(0).set == "Set E");
    CHECK(s.face().named_brush == std::nullopt);
    a.key(KEY_ENTER, {}, false);
    CHECK(s.name_in_hand() == "E3");
    CHECK_FALSE(a.is_writing());
    CHECK(a.shown_brushes() == Ids{"e3"});
    CHECK(s.is_open());
    // The cross ends it, and shows the set again that was open.
    s.click(Act::EndSearch);
    CHECK(a.shown_brushes().size() == 6);
    CHECK(a.open_set() == &a.library.sets()[1]);

    s.click(SEARCH);
    s.type("set b");
    CHECK(a.shown_brushes() == s.brushes(1));
    s.type(" nothing");
    CHECK(a.shown_brushes().empty());
    CHECK(s.face().instead.find("set b nothing") != std::string::npos);
    // Enter has nothing to take, and Escape leaves the field before it closes the library.
    a.key(KEY_ENTER, {}, false);
    CHECK(s.name_in_hand() == "E3");
    s.click(SEARCH);
    a.key(KEY_ESCAPE, {}, false);
    CHECK_FALSE(a.is_writing());
    CHECK(s.is_open());
    CHECK(a.shown_brushes().size() == 6);
    a.key(KEY_ESCAPE, {}, false);
    CHECK_FALSE(s.is_open());
}

TEST_CASE("keys with Ctrl are for the line that is typed, and not for the drawing or the brush") {
    Somebody s;
    App& a = s.app;
    drag(a, 100, 300, 200, 300);
    const uint64_t drawn = state(a);
    s.click(SEARCH);
    s.type("set sotf");
    a.key(KEY_BACKSPACE, {.ctrl = true}, false);
    s.type("b");
    for (const char key : std::string("zyxcsdnqb0-")) with_ctrl(a, uint8_t(key));
    CHECK(a.browse.search.text == "set b");
    CHECK(a.is_writing());
    CHECK_FALSE(a.studio);
    CHECK(state(a) == drawn);
    CHECK(a.wish == Wish::Nothing);
    CHECK(a.camera == paint::Camera{});
    // All of it is marked, and the next letter takes its place.
    with_ctrl(a, 'a');
    s.type("c1");
    CHECK(a.shown_brushes() == Ids{"c1"});
}

TEST_CASE("whoever clicks on a brush that was found takes it, and finds it in its set after the search") {
    Somebody s;
    s.click(SEARCH);
    s.type("6");
    CHECK(s.app.shown_brushes().size() == 8);
    s.click(s.row("f6"));
    CHECK(s.name_in_hand() == "F6");
    CHECK_FALSE(s.app.is_writing());
    CHECK(s.app.shown_brushes().size() == 8);
    s.app.close_library();
    s.app.open_library();
    CHECK(s.app.open_set() == &s.app.library.sets()[5]);
    CHECK(s.app.marked_brush() == s.app.library.find("f6"));
}

TEST_CASE("a brush is pinned with the button and taken off again, and nine is all there is room for") {
    Somebody s;
    App& a = s.app;
    s.click(s.group(1));
    for (const char* id : {"b1", "b2", "b3"}) {
        s.click(s.row(id));
        s.click(Act::Pin);
        CHECK(a.library.is_pinned(id));
        CHECK(s.face().is_pinned);
    }
    CHECK(a.library.pins().size() == 9);
    CHECK(s.face().brushes.at(2).pin == 9);
    plain(a, '8');
    CHECK(s.name_in_hand() == "B2");
    s.click(s.row("b4"));
    s.click(Act::Pin);
    CHECK_FALSE(a.library.is_pinned("b4"));
    CHECK(says(a, "Nine"));
    s.click(s.row("b1"));
    s.click(Act::Pin);
    CHECK_FALSE(a.library.is_pinned("b1"));
    s.click(PINNED);
    CHECK(a.shown_brushes() == Ids{"a1", "a2", "a3", "a4", "a5", "a6", "b2", "b3"});
}

TEST_CASE("a brush is dragged onto Pinned, and the pinned ones are sorted by dragging") {
    Somebody s;
    App& a = s.app;
    s.click(s.group(3));
    s.drop(s.row("d2"), s.at(PINNED));
    CHECK(a.library.pins().back() == "d2");
    CHECK(a.library.set_of("d2") == &a.library.sets()[3]);
    s.click(PINNED);
    s.drop(s.row("d2"), s.above(s.row("a1")));
    CHECK(a.library.pins() == Ids{"d2", "a1", "a2", "a3", "a4", "a5", "a6"});
    plain(a, '1');
    CHECK(s.name_in_hand() == "D2");
    s.drop(s.row("d2"), s.below(s.row("a2")));
    CHECK(a.library.pins() == Ids{"a1", "a2", "d2", "a3", "a4", "a5", "a6"});
    // From here a brush can go to another set as well, and stays pinned.
    s.drop(s.row("d2"), s.at(s.group(0)));
    CHECK(a.library.set_of("d2") == &a.library.sets()[0]);
    CHECK(a.library.is_pinned("d2"));
}

TEST_CASE("a brush is dragged to another place in its set") {
    Somebody s;
    s.drop(s.row("a1"), s.below(s.row("a3")));
    CHECK(s.brushes(0) == Ids{"a2", "a3", "a1", "a4", "a5", "a6"});
    s.drop(s.row("a5"), s.above(s.row("a3")));
    CHECK(s.brushes(0) == Ids{"a2", "a5", "a3", "a1", "a4", "a6"});
    s.drop(s.row("a2"), s.below(s.row("a6")));
    CHECK(s.brushes(0) == Ids{"a5", "a3", "a1", "a4", "a6", "a2"});
    s.drop(s.row("a2"), s.above(s.row("a5")));
    CHECK(s.brushes(0) == Ids{"a2", "a5", "a3", "a1", "a4", "a6"});
    // On its own place nothing happens.
    s.drop(s.row("a3"), s.above(s.row("a3")));
    s.drop(s.row("a3"), s.below(s.row("a3")));
    CHECK(s.brushes(0) == Ids{"a2", "a5", "a3", "a1", "a4", "a6"});
}

TEST_CASE("a brush is dragged onto another set") {
    Somebody s;
    App& a = s.app;
    s.drag(s.row("a4"), s.at(s.group(4)));
    const LibraryFace f = s.face();
    CHECK(f.goal == Goal{Goal::OnGroup, FIXED_GROUPS + 4});
    CHECK(f.hint.find("“Set E”") != std::string::npos);
    CHECK(a.dragged() == "A4");
    CHECK(a.cursor() == Cursor::Move);
    s.let_go(s.at(s.group(4)));
    CHECK(a.library.set_of("a4") == &a.library.sets()[4]);
    CHECK(s.brushes(4).back() == "a4");
    CHECK(s.brushes(0).size() == 5);
    CHECK(says(a, "Moved “A4” to “Set E”"));
    CHECK(a.dragged().empty());
    CHECK(a.open_set() == &a.library.sets()[0]);
    // Its own set does not take it, nor does the list of those that were used last.
    for (Spot spot : {s.group(0), RECENT}) {
        s.drag(s.row("a1"), s.at(spot));
        CHECK_FALSE(s.face().goal);
        s.let_go(s.at(spot));
        CHECK(s.brushes(0) == Ids{"a1", "a2", "a3", "a5", "a6"});
    }
    // Out of a search it goes to a set as well, but there is no order that it could be put into.
    s.click(SEARCH);
    s.type("c");
    s.drag(s.row("c2"), s.above(s.row("c5")));
    CHECK_FALSE(s.face().goal);
    s.go(s.at(s.group(0)));
    s.let_go(s.at(s.group(0)));
    CHECK(s.brushes(0).back() == "c2");
}

TEST_CASE("a set is dragged to another place among the sets") {
    Somebody s;
    s.drag(s.group(0), s.below(s.group(2)));
    CHECK(s.face().goal == Goal{Goal::BeforeGroup, FIXED_GROUPS + 3});
    CHECK(s.app.dragged() == "Set A");
    s.let_go(s.below(s.group(2)));
    CHECK(s.set_names() == "BCADEFGH");
    s.drop(s.group(7), s.above(s.group(0)));
    CHECK(s.set_names() == "HBCADEFG");
    // Nothing goes above the pinned brushes and the last ones.
    s.drop(s.group(3), s.above(PINNED));
    CHECK(s.set_names() == "AHBCDEFG");
    s.drop(s.group(0), s.below(s.group(7)));
    CHECK(s.set_names() == "HBCDEFGA");
    // The set that was dragged is open.
    CHECK(s.app.open_set()->name == "Set A");
    CHECK(s.app.shown_brushes().size() == 6);
}

TEST_CASE("the rows go by while something is held at the end of a list") {
    Somebody s;
    App& a = s.app;
    for (int i = 0; i < 20; i++) a.library.copy("a6");
    for (int i = 0; i < 20; i++) a.library.add_set("More");
    const size_t rows = a.shown_brushes().size();
    const Frame f = *a.frame(LIBRARY);
    const double foot = f.y + a.stock().foot() - 3, top = f.y + LISTS_Y + 3;
    s.drag(s.row("a1"), {f.x + 300, foot});
    CHECK(a.is_busy());
    s.wait(5000);
    CHECK(a.stock().first == rows - a.stock().rows);
    CHECK_FALSE(a.is_behind());
    s.let_go({f.x + 300, foot});
    CHECK(s.brushes(0).back() == "a1");
    s.drag(s.row("a1"), {f.x + 300, top});
    s.wait(5000);
    CHECK(a.stock().first == 0);
    s.let_go({f.x + 300, top});
    CHECK(s.brushes(0).front() == "a1");
    CHECK_FALSE(a.is_busy());

    s.drag(s.group(0), {f.x + 60, foot});
    s.wait(5000);
    s.let_go({f.x + 60, foot});
    CHECK(a.library.sets().back().name == "Set A");
}

TEST_CASE("what is let go beside the lists stays where it was, and so does what is dragged when Escape is pressed") {
    Somebody s;
    App& a = s.app;
    const std::vector<paint::Set> before = a.library.sets();
    const Frame f = *a.frame(LIBRARY);
    for (Point p : {Point{100, 700}, Point{f.x + 300, f.y - 4}, Point{f.x + 60, f.y + 400}, Point{f.x + 60, f.y + 40}, Point{1200, 100}}) {
        s.drag(s.row("a2"), p);
        CHECK_FALSE(s.face().goal);
        s.let_go(p);
        CHECK(a.library.sets() == before);
        CHECK(a.library.pins().size() == 6);
    }
    s.drag(s.row("a2"), s.at(s.group(3)));
    plain(a, KEY_ESCAPE);
    CHECK(s.is_open());
    CHECK(a.dragged().empty());
    s.let_go(s.at(s.group(3)));
    CHECK(a.library.set_of("a2") == &a.library.sets()[0]);
    // The library may even be closed meanwhile.
    s.drag(s.row("a2"), s.at(s.group(3)));
    a.close_library();
    s.let_go(s.at(s.group(3)));
    CHECK(a.library.set_of("a2") == &a.library.sets()[0]);
    CHECK(is_clean(a));
}

TEST_CASE("a hand that slips a little on a click drags nothing") {
    Somebody s;
    const Point p = s.above(s.row("a3"));
    s.ms += 1000;
    s.press(p);
    s.go({p.x + 2, p.y - 3});
    CHECK(s.app.dragged().empty());
    s.let_go({p.x + 2, p.y - 3});
    CHECK(s.brushes(0) == Ids{"a1", "a2", "a3", "a4", "a5", "a6"});
    CHECK(s.name_in_hand() == "A3");
}

TEST_CASE("names of brushes and sets are typed in their rows") {
    Somebody s;
    App& a = s.app;
    s.click(s.row("a2"));
    s.click(Act::NameBrush);
    CHECK(s.face().named_brush == 1);
    // The old name is marked, so the first letter takes its place.
    s.type("Quill");
    a.key('1', {}, false);
    s.type("1");
    CHECK(s.face().line.text == "Quill1");
    CHECK(s.name_in_hand() == "A2");
    a.key(KEY_ENTER, {}, false);
    CHECK(s.name_in_hand() == "Quill1");
    CHECK_FALSE(a.is_writing());

    // A click elsewhere keeps the name, and Escape does not.
    s.click(Act::NameBrush);
    s.type("Goose");
    s.click(s.row("a5"));
    CHECK(a.library.find("a2")->brush.make->name == "Goose");
    CHECK(s.name_in_hand() == "A5");
    s.click(Act::NameBrush);
    s.type("Nonsense");
    a.key(KEY_ESCAPE, {}, false);
    CHECK(s.name_in_hand() == "A5");
    CHECK(s.is_open());
    // No name at all is none.
    for (const char* nothing : {"", "  "}) {
        s.click(Act::NameBrush);
        a.key(KEY_BACKSPACE, {}, false);
        s.type(nothing);
        a.key(KEY_ENTER, {}, false);
        CHECK(s.name_in_hand() == "A5");
    }

    s.twice(s.group(1));
    CHECK(s.face().named_group == FIXED_GROUPS + 1);
    s.type(" Birds ");
    a.key(KEY_ENTER, {}, false);
    CHECK(a.library.sets()[1].name == "Birds");
    s.click(Act::NameSet);
    s.type("Quills");
    a.close_library();
    CHECK(a.library.sets()[1].name == "Quills");
    CHECK_FALSE(a.is_writing());
}

TEST_CASE("a layer can still be renamed while the library is open") {
    Somebody s;
    s.click(SEARCH);
    s.type("b");
    const Point row = middle_of(s.app, Panel::Layers, {What::Layer, s.app.drawing.layer().id});
    s.click(row);
    s.ms += 50;
    s.press(row);
    s.let_go(row);
    REQUIRE(s.app.naming);
    s.type("Sky");
    CHECK(s.app.browse.search.text == "b");
    s.app.key(KEY_ENTER, {}, false);
    CHECK(s.app.drawing.layer().name == "Sky");
}

TEST_CASE("a new set comes first, is open, and gets its name at once") {
    Somebody s;
    App& a = s.app;
    s.click(s.group(4));
    s.click(Act::NewSet);
    CHECK(a.library.sets().size() == 9);
    CHECK(a.open_set() == &a.library.sets()[0]);
    CHECK(a.shown_brushes().empty());
    CHECK_FALSE(s.face().instead.empty());
    s.type("Mine");
    a.key(KEY_ENTER, {}, false);
    CHECK(a.library.sets()[0].name == "Mine");
    CHECK(a.library.sets()[0].brushes.empty());
    // The first brush gets into it, although it has no rows.
    s.click(s.group(1));
    s.drop(s.row("a1"), s.at(s.group(0)));
    CHECK(s.brushes(0) == Ids{"a1"});
    // Two that nobody gives a name can be told apart.
    s.click(Act::NewSet);
    a.key(KEY_ENTER, {}, false);
    s.click(Act::NewSet);
    a.key(KEY_ENTER, {}, false);
    CHECK(a.library.sets()[0].name != a.library.sets()[1].name);
}

TEST_CASE("a copy is beside the brush that it is of, and goes into the hand") {
    Somebody s;
    App& a = s.app;
    s.click(s.row("a6"));
    s.click(Act::Copy);
    CHECK(a.library.count() == 49);
    CHECK(s.name_in_hand() == "A6 2");
    REQUIRE(s.brushes(0).size() == 7);
    CHECK(s.brushes(0)[5] == "a6");
    CHECK(s.brushes(0)[6] == a.in_hand);
    CHECK(a.marked_brush());
    // Its row gets into sight, also if there are more than fit.
    for (int i = 0; i < 12; i++) s.click(Act::Copy);
    const Stock stock = a.stock();
    const uint64_t row = s.row(a.in_hand).n;
    CHECK(row >= stock.first);
    CHECK(row < stock.first + stock.in_sight());
}

TEST_CASE("a deleted brush gives way to the next one, and can be brought back") {
    Somebody s;
    App& a = s.app;
    CHECK(s.at(s.button(Act::BringBack)).x == -1);
    s.click(s.row("a3"));
    s.click(Act::DeleteBrush);
    CHECK_FALSE(a.library.find("a3"));
    CHECK(s.name_in_hand() == "A4");
    CHECK(says(a, "Deleted “A3”"));
    CHECK(s.face().gone == "A3");
    s.click(s.row("a6"));
    s.click(Act::DeleteBrush);
    CHECK(s.name_in_hand() == "A5");
    CHECK(a.library.pins().size() == 4);
    s.click(s.group(5));
    s.click(Act::BringBack);
    CHECK(s.name_in_hand() == "A6");
    CHECK(a.open_set() == &a.library.sets()[0]);
    s.click(Act::BringBack);
    CHECK(s.name_in_hand() == "A3");
    CHECK(s.brushes(0) == Ids{"a1", "a2", "a3", "a4", "a5", "a6"});
    CHECK(a.library.pins() == Ids{"a1", "a2", "a3", "a4", "a5", "a6"});
    CHECK(s.at(s.button(Act::BringBack)).x == -1);
}

TEST_CASE("whoever presses twice out of habit deletes one brush, and not two") {
    Somebody s;
    s.click(s.row("a3"));
    s.twice(s.button(Act::DeleteBrush));
    CHECK(s.brushes(0) == Ids{"a1", "a2", "a4", "a5", "a6"});
    s.twice(s.button(Act::Copy));
    CHECK(s.brushes(0).size() == 6);
    s.twice(s.button(Act::DeleteSet));
    CHECK(s.app.library.sets().size() == 7);
    s.click(Act::DeleteSet);
    CHECK(s.app.library.sets().size() == 6);
}

TEST_CASE("a set is deleted with its brushes, and all of that can be brought back") {
    Somebody s;
    App& a = s.app;
    s.click(s.group(7));
    s.click(s.row("h2"));
    s.go(s.at(s.button(Act::DeleteSet)));
    CHECK(s.face().hint.find("6 brushes") != std::string::npos);
    s.click(Act::DeleteSet);
    CHECK(s.set_names() == "ABCDEFG");
    CHECK(a.library.count() == 42);
    // The one beside it is open, and a brush of that is in the hand.
    CHECK(a.open_set()->name == "Set G");
    CHECK(s.name_in_hand() == "G1");
    s.click(Act::BringBack);
    CHECK(s.set_names() == "ABCDEFGH");
    CHECK(s.brushes(7).size() == 6);
    CHECK(a.open_set()->name == "Set H");
    CHECK(s.name_in_hand() == "H1");

    // An empty one goes and comes as well.
    s.click(Act::NewSet);
    a.key(KEY_ENTER, {}, false);
    s.click(Act::DeleteSet);
    CHECK(a.library.sets().size() == 8);
    s.click(Act::BringBack);
    CHECK(a.library.sets().size() == 9);
    CHECK(a.shown_brushes().empty());
    CHECK(s.name_in_hand() == "H1");
}

TEST_CASE("the last brush stays, and so does the set that it is in") {
    Somebody s;
    App& a = s.app;
    s.click(Act::NewSet);
    a.key(KEY_ENTER, {}, false);
    while (a.library.sets().size() > 2) {
        s.click(s.group(2));
        s.click(Act::DeleteSet);
    }
    s.click(s.group(1));
    while (a.library.count() > 1) {
        s.click(Spot{What::Entry, 0});
        s.click(Act::DeleteBrush);
    }
    const std::string last = a.in_hand;
    s.click(Act::DeleteBrush);
    CHECK(says(a, "only brush"));
    s.click(Act::DeleteSet);
    CHECK(a.library.sets().size() == 2);
    CHECK(a.library.count() == 1);
    CHECK(a.in_hand == last);
    CHECK(a.brush().make->name == "A6");
    while (a.library.removed_last()) s.click(Act::BringBack);
    CHECK(a.library.count() == 48);
}

TEST_CASE("the brushes of the app can be brought back even when nobody knows any more what was deleted") {
    Library library(many_brushes());
    library.remove("b2");
    library.remove_set(library.sets()[3].id);
    Somebody s;
    s.app.show_library(Library::of(library.kept(), many_brushes()));
    s.app.open_library();
    CHECK(s.at(s.button(Act::BringBack)).x == -1);
    s.go(s.at(s.button(Act::BringShipped)));
    CHECK(s.face().hint.find("7 brushes") != std::string::npos);
    s.click(Act::BringShipped);
    CHECK(s.app.library.count() == 48);
    CHECK(says(s.app, "7 brushes"));
    CHECK(s.at(s.button(Act::BringShipped)).x == -1);
    s.app.library.remove("b2");
    s.go(s.at(s.button(Act::BringShipped)));
    CHECK(s.face().hint == "Bring back 1 brush that came with the app and is gone");
}

TEST_CASE("the button for the brushes of the app is not beside the hints, unless there is no room above them") {
    Library library(many_brushes());
    library.remove("b2");
    auto low = [&](Somebody& s) { return s.at(s.button(Act::BringShipped)).y - s.at(s.button(Act::Pin)).y; };
    Somebody wide, narrow(700, 700);
    for (Somebody* s : {&wide, &narrow}) {
        s->app.show_library(Library::of(library.kept(), many_brushes()));
        s->app.open_library();
    }
    CHECK(std::abs(low(wide)) < 5);
    CHECK(low(narrow) > 15);
    // What was deleted last can be brought back there.
    wide.click(Act::DeleteBrush);
    CHECK(std::abs(wide.at(wide.button(Act::BringBack)).y - wide.at(wide.button(Act::Pin)).y) < 5);
    CHECK(low(wide) > 15);
}

TEST_CASE("Recent has the brushes that were painted with, the last one first") {
    Somebody s;
    App& a = s.app;
    auto paint_with = [&](const std::string& id) {
        a.take(id);
        drag(a, 100, 300, 200, 320);
    };
    s.click(RECENT);
    CHECK(a.shown_brushes().empty());
    CHECK_FALSE(s.face().instead.empty());
    paint_with("b2");
    paint_with("c3");
    paint_with("a1");
    paint_with("b2");
    CHECK(a.shown_brushes() == Ids{"b2", "a1", "c3"});
    // Whoever clicks on one of them does not see it jump away from under the pointer.
    s.click(s.row("c3"));
    CHECK(s.name_in_hand() == "C3");
    CHECK(a.shown_brushes() == Ids{"b2", "a1", "c3"});
    // A shape is painted as well.
    a.draws = Draws::Ellipse;
    drag(a, 100, 300, 200, 400);
    CHECK(a.shown_brushes() == Ids{"c3", "b2", "a1"});
}

TEST_CASE("the brushes in the lists have their strokes, and only those that are in sight are painted") {
    Somebody s;
    App& a = s.app;
    for (int i = 0; i < 20; i++) {
        Recipe r;
        r.size = float(100 + i);
        a.library.add(r, a.library.sets()[0].id);
    }
    s.wait(500);
    CHECK_FALSE(a.is_behind());
    const LibraryFace f = s.face();
    CHECK(f.brushes.size() == a.stock().rows);
    for (const LibraryFace::BrushRow& r : f.brushes) CHECK(r.stroke);
    auto has = [&](const std::string& id) {
        return bool(a.previews.find({a.library.find(id)->brush.make, a.stock().w - GROUPS_W, SAMPLE_H, a.scale}));
    };
    CHECK(has("a1"));
    CHECK_FALSE(has(s.brushes(0).back()));
    CHECK_FALSE(has("h1"));
    s.click(s.group(7));
    s.wait(500);
    CHECK(has("h1"));
}

TEST_CASE("the library fits into every window, and each of its buttons can be reached there") {
    struct Window { double w, h, scale; };
    for (const auto& [w, h, scale] : {Window{1280, 800, 1}, Window{900, 600, 1}, Window{2560, 1600, 2}, Window{1800, 1200, 2}, Window{1280, 800, 2},
                                      Window{640, 480, 1}, Window{480, 320, 1}, Window{3840, 2160, 1}}) {
        CAPTURE(w);
        CAPTURE(scale);
        Somebody s(w, h, scale);
        App& a = s.app;
        a.library.remove("a2");
        const Frame f = *a.frame(LIBRARY);
        CHECK(f.x >= 0);
        CHECK(f.y >= BAR_H);
        CHECK(f.x + f.w <= a.w);
        CHECK(f.y + f.h <= a.h);
        const std::vector<Part> parts = a.parts(LIBRARY);
        CHECK(a.stock().in_sight() >= 2);
        for (const Part& p : parts) {
            CHECK(p.at.x >= 0);
            CHECK(p.at.y >= 0);
            CHECK(p.at.x + p.at.w <= f.w + 0.001);
            CHECK(p.at.y + p.at.h <= f.h + 0.001);
            if (p.spot.what == What::Title || p.spot.what == What::Search) continue;
            s.go({(f.x + p.at.x + p.at.w / 2) * scale, (f.y + p.at.y + p.at.h / 2) * scale});
            CHECK(a.hover == p.spot);
        }
        // Beside the panels on the right, if there is room for that.
        if (w / scale >= 900) CHECK(f.x + f.w <= a.frame(Panel::Brushes)->x);
    }
}

TEST_CASE("the library is moved by its title, and stays there") {
    Somebody s;
    App& a = s.app;
    const Frame f = *a.frame(LIBRARY);
    drag(a, f.x + 40, f.y + 10, 60, 210);
    CHECK(a.frame(LIBRARY)->x == doctest::Approx(20));
    CHECK(a.frame(LIBRARY)->y == doctest::Approx(200));
    a.close_library();
    a.open_library();
    CHECK(a.frame(LIBRARY)->x == doctest::Approx(20));
    // It gets lower where there is less room below it, but some rows are always there.
    CHECK(a.stock().rows >= 2);
    CHECK(a.frame(Panel::Brushes)->x > 1000);
    a.resize(1000, 700, 1);
    CHECK(a.frame(LIBRARY)->x == doctest::Approx(20));
    CHECK(a.frame(Panel::Brushes)->x + PANEL_W <= 1000);
}

TEST_CASE("another library takes the place of the first one, with a brush in the hand that paints") {
    Somebody s;
    App& a = s.app;
    Library other(many_brushes());
    Recipe rubs;
    rubs.name = "Rubs", rubs.does = paint::Does::Erase;
    const std::string rubber = other.add(rubs, other.sets()[2].id);
    other.use("d4");
    other.use(rubber);
    a.take("h6");
    s.click(SEARCH);
    s.type("nothing like that");
    a.show_library(std::move(other));
    CHECK(s.name_in_hand() == "D4");
    CHECK_FALSE(a.is_writing());
    CHECK(a.open_set() == &a.library.sets()[3]);
    CHECK(a.shown_brushes().size() == 6);
    plain(a, 'e');
    CHECK(s.name_in_hand() == "Rubs");
}

TEST_CASE("no brush gets lost, whatever is clicked, dragged and typed, as long as nothing is deleted") {
    std::mt19937 random(7);
    auto any = [&](size_t n) { return size_t(random() % n); };
    Somebody s(900, 600);
    App& a = s.app;
    const Ids all = a.library.search("");
    for (int i = 0; i < 3000; i++) {
        if (!s.is_open()) a.open_library();
        const std::vector<Part> parts = a.parts(LIBRARY);
        const Spot from = parts[any(parts.size())].spot, to = parts[any(parts.size())].spot;
        if (from == Spot{What::Act, uint64_t(Act::DeleteBrush)} || from == Spot{What::Act, uint64_t(Act::DeleteSet)}) continue;
        switch (any(6)) {
            case 0: s.drop(from, s.at(to)); break;
            case 1: s.twice(from); break;
            case 2: s.type(std::string(1, char('a' + any(8)))); break;
            case 3: plain(a, any(2) ? KEY_ENTER : KEY_ESCAPE); break;
            case 4: a.wheel(0, any(2) ? 1 : -1, hand(s.at(from).x, s.at(from).y, s.ms)); break;
            default: s.click(from); break;
        }
        a.tick(1'000'000'000 + s.ms * 1'000'000);
        REQUIRE(a.library.find(a.in_hand));
        for (const std::string& id : all) REQUIRE(a.library.set_of(id));
        // Copies would pile up without an end.
        if (a.library.count() > 200) a.show_library(Library(many_brushes()));
    }
}

TEST_CASE("the line at the foot says what a brush is for, if it has a note") {
    Somebody s;
    App& a = s.app;
    Recipe r = *a.library.find("a2")->brush.make;
    r.note = "For thin lines\nthat stay even";
    a.library.change("a2", r);
    s.go(s.at(s.row("a2")));
    CHECK(s.face().hint == "For thin lines that stay even");
    s.go(s.at(s.row("a3")));
    CHECK(s.face().hint == "Click to take, twice to change, drag to move");
}

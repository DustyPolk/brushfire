#include "doctest.h"
#include "paint/library.hpp"

using namespace paint;

namespace {

using Ids = std::vector<std::string>;

Recipe named(const std::string& name) {
    Recipe r;
    r.name = name;
    return r;
}
Library usual() { return Library(shipped_brushes()); }
std::string name_of(const Library& l, std::string_view id) { return l.find(id)->brush.make->name; }

}  // namespace

TEST_CASE("at first the library has the brushes that come with the app, and six of them are pinned") {
    const std::vector<Library::Shipped> all = shipped_brushes();
    const Library l(all);
    CHECK(l.count() == all.size());
    CHECK(l.pins() == Ids{"ink", "pencil", "marker", "airbrush", "eraser", "blend"});
    CHECK(l.recent().empty());
    for (const Library::Shipped& s : all) {
        REQUIRE(l.find(s.id));
        CHECK(l.find(s.id)->brush == fresh(s.make));
        CHECK(l.find(s.id)->built_in);
        CHECK_FALSE(l.find(s.id)->is_changed());
        CHECK(l.set_of(s.id)->name == s.set);
    }
}

TEST_CASE("a brush that is changed keeps its sliders and can be reset") {
    Library l = usual();
    l.sliders("ink")->size = 77;
    l.sliders("ink")->hard = 0.5f;
    Recipe r = *l.find("ink")->brush.make;
    r.spacing = 0.5f;
    l.change("ink", r);
    CHECK(l.find("ink")->brush.size == 77);
    CHECK(l.find("ink")->brush.hard == 0.5f);
    CHECK(l.find("ink")->brush.make->spacing == 0.5f);
    CHECK(l.find("ink")->is_changed());
    l.reset("ink");
    CHECK(l.find("ink")->brush == fresh(basic(Tool::Ink)));
    CHECK_FALSE(l.find("ink")->is_changed());

    // What the studio sets for a slider is where it goes.
    r.size = 120;
    l.change("ink", r);
    CHECK(l.find("ink")->brush.size == 120);
    // And no slider stands where the brush does not go.
    r.most_size = 50;
    l.change("ink", r);
    CHECK(l.find("ink")->brush.size == 50);

    l.set_origin("ink");
    CHECK_FALSE(l.find("ink")->is_changed());
    r.spacing = 1;
    l.change("ink", r);
    l.reset("ink");
    CHECK(l.find("ink")->brush.make->spacing == 0.5f);
}

TEST_CASE("another name is no change that is to be reset") {
    Library l = usual();
    l.rename("ink", "Black ink");
    CHECK(name_of(l, "ink") == "Black ink");
    CHECK_FALSE(l.find("ink")->is_changed());
    Recipe r = *l.find("ink")->brush.make;
    r.spacing = 0.5f;
    l.change("ink", r);
    l.rename("ink", "Dotted ink");
    CHECK(l.find("ink")->is_changed());
    l.reset("ink");
    CHECK(name_of(l, "ink") == "Dotted ink");
    CHECK(l.find("ink")->brush.make->spacing == basic(Tool::Ink)->spacing);
    l.rename("ink", "");
    CHECK(name_of(l, "ink") == "Dotted ink");
}

TEST_CASE("a copy lies next to its brush, with the next number and the same sliders") {
    Library l = usual();
    l.sliders("ink")->size = 33;
    const std::string one = l.copy("ink"), two = l.copy("ink");
    CHECK(name_of(l, one) == "Ink 2");
    CHECK(name_of(l, two) == "Ink 3");
    CHECK(l.find(one)->brush.size == 33);
    const Ids& in = l.set_of("ink")->brushes;
    CHECK(Ids(in.begin(), in.begin() + 3) == Ids{"ink", two, one});
    CHECK_FALSE(l.find(one)->built_in);
    CHECK(l.copy("nothing").empty());
}

TEST_CASE("a new brush goes where it is wanted") {
    Library l = usual();
    const std::string set = l.add_set("Mine");
    const std::string a = l.add(named("A"), set), b = l.add(named("B"), set, 0), c = l.add(named("C"), "no such set");
    CHECK(l.set(set)->brushes == Ids{b, a});
    CHECK(l.set_of(c) == &l.sets().front());
    l.move(a, set, 0);
    CHECK(l.set(set)->brushes == Ids{a, b});
    l.move("ink", set, 1);
    CHECK(l.set(set)->brushes == Ids{a, "ink", b});
    CHECK(l.set_of("ink")->id == set);
}

TEST_CASE("nine brushes can be pinned, and their order can be changed") {
    Library l = usual();
    const std::string a = l.add(named("A"), ""), b = l.add(named("B"), ""), c = l.add(named("C"), ""), d = l.add(named("D"), "");
    CHECK(l.pin(a, true));
    CHECK(l.pin(b, true));
    CHECK(l.pin(c, true));
    CHECK_FALSE(l.pin(d, true));
    CHECK(l.pin(a, true));  // it is already
    CHECK(l.pins().size() == 9);
    CHECK(l.pin("ink", false));
    CHECK(l.pin(d, true));
    l.move_pin(d, 0);
    CHECK(l.pins() == Ids{d, "pencil", "marker", "airbrush", "eraser", "blend", a, b, c});
}

TEST_CASE("the brushes that were used last come first, each once, and not too many") {
    Library l = usual();
    for (const char* id : {"ink", "pencil", "ink", "ink", "marker"}) l.use(id);
    CHECK(l.recent() == Ids{"marker", "ink", "pencil"});
    for (int i = 0; i < 20; i++) l.use(l.add(named("A"), ""));
    CHECK(l.recent().size() == Library::MOST_RECENT);
}

TEST_CASE("brushes are found by all words of a search, in their name or their set") {
    Library l({{"ink", "Basics", basic(Tool::Ink)}});
    const std::string set = l.add_set("Dry media");
    const std::string a = l.add(named("Soft Pastel"), set), b = l.add(named("Charcoal"), set);
    CHECK(l.search("pastel") == Ids{a});
    CHECK(l.search("  DRY   media ") == Ids{a, b});
    CHECK(l.search("dry char") == Ids{b});
    CHECK(l.search("dry ink").empty());
    CHECK(l.search("").size() == l.count());
}

TEST_CASE("what was removed last comes back to where it was") {
    Library l = usual();
    const auto before = l.kept();
    CHECK(l.remove("marker"));
    CHECK_FALSE(l.find("marker"));
    CHECK_FALSE(l.is_pinned("marker"));
    CHECK(l.bring_back());
    CHECK(l.kept().sets == before.sets);
    CHECK(l.pins() == before.pins);
    CHECK_FALSE(l.bring_back());

    const std::string set = l.add_set("Mine", 0);
    const std::string a = l.add(named("A"), set), b = l.add(named("B"), set);
    l.pin(b, true);
    l.remove(a);
    CHECK(l.remove_set(set));
    CHECK_FALSE(l.set(set));
    CHECK_FALSE(l.find(b));
    CHECK(l.bring_back());
    CHECK(l.sets().front().brushes == Ids{b});
    CHECK(l.is_pinned(b));
    CHECK(l.bring_back());
    CHECK(l.sets().front().brushes == Ids{a, b});
}

TEST_CASE("the last brush stays") {
    Library l({{"ink", "Basics", basic(Tool::Ink)}});
    CHECK_FALSE(l.remove("ink"));
    CHECK_FALSE(l.remove_set("basics"));
    CHECK(l.count() == 1);
}

TEST_CASE("brushes that came with the app can all be brought back") {
    Library l = usual();
    l.remove("ink");
    l.remove("eraser");
    CHECK(l.bring_back_shipped() == 2);
    CHECK(l.find("ink"));
    CHECK(l.bring_back_shipped() == 0);
}

TEST_CASE("the library says what can be brought back") {
    Library l = usual();
    CHECK_FALSE(l.removed_last());
    CHECK(l.missing() == 0);
    l.remove("ink");
    CHECK(l.removed_last() == "Ink");
    CHECK(l.missing() == 1);
    const std::string set = l.add_set("Mine");
    l.add(named("A"), set);
    l.remove_set(set);
    CHECK(l.removed_last() == "Mine");
    CHECK(l.missing() == 1);
    l.bring_back();
    CHECK(l.removed_last() == "Ink");
    l.bring_back_shipped();
    CHECK(l.missing() == 0);
    CHECK_FALSE(l.removed_last());
}

TEST_CASE("what the user made of a brush that came with the app is not lost when that one comes back") {
    Library l({{"ink", "Basics", basic(Tool::Ink)}, {"pencil", "Basics", basic(Tool::Pencil)}});
    Recipe mine = *l.find("ink")->brush.make;
    mine.spacing = 0.5f;
    l.change("ink", mine);
    l.add(named("A"), l.add_set("Mine"));
    l.remove_set("basics");
    CHECK(l.bring_back_shipped() == 2);
    CHECK(l.find("ink")->brush.make == basic(Tool::Ink));
    CHECK(l.removed_last() == "Basics");
    CHECK(l.bring_back());
    CHECK(l.sets().size() == 2);
    REQUIRE(l.set("basics")->brushes.size() == 3);
    const Entry& back = *l.find(l.set("basics")->brushes[2]);
    CHECK(back.brush.make->name == "Ink");
    CHECK(back.brush.make->spacing == 0.5f);
    CHECK_FALSE(back.built_in);
}

TEST_CASE("a library that was put away comes back the same") {
    Library l = usual();
    const std::string set = l.add_set("Mine");
    const std::string a = l.add(named("A"), set);
    l.pin(a, true);
    l.use(a);
    l.sliders(a)->opacity = 0.25f;
    l.remove("blend");
    const Library back = Library::of(l.kept(), shipped_brushes());
    CHECK(back.sets() == l.sets());
    CHECK(back.pins() == l.pins());
    CHECK(back.recent() == l.recent());
    CHECK(back.find(a)->brush == l.find(a)->brush);
    CHECK_FALSE(back.find("blend"));
    // Two brushes never get the same id, though one of them was made in an earlier run.
    Library more = Library::of(l.kept(), shipped_brushes());
    CHECK(more.add(named("B"), set) != a);
}

TEST_CASE("what does not fit together in a library that was kept is mended") {
    Library::Kept k;
    const Make make = std::make_shared<const Recipe>(named("Lost"));
    k.entries = {{"lost", fresh(make), make, false}, {"", fresh(make), make, false}, {"empty", {.make = nullptr}, nullptr, false}};
    k.sets = {{"one", "One", {"unknown", "ink", "ink"}}, {"one", "Again", {"pencil"}}, {"two", "Two", {"ink"}}};
    k.pins = {"ink", "unknown", "ink", "lost"};
    k.recent = {"unknown"};
    k.removed = {"ink", "eraser"};
    const Library l = Library::of(k, shipped_brushes());
    CHECK(l.set_of("lost")->name == "Found");
    CHECK_FALSE(l.find("ink"));
    CHECK_FALSE(l.find("eraser"));
    CHECK(l.find("pencil"));  // this one is new in the app
    CHECK(l.pins() == Ids{"lost"});
    CHECK(l.recent().empty());
    size_t n = 0;
    for (const Set& s : l.sets()) n += s.brushes.size();
    CHECK(n == l.count());

    // Without anything in it, it begins anew.
    Library::Kept none;
    for (const Library::Shipped& s : shipped_brushes()) none.removed.push_back(s.id);
    CHECK(Library::of(none, shipped_brushes()).count() == shipped_brushes().size());
}

TEST_CASE("the state is another one after a change, and only then") {
    Library l = usual();
    uint64_t was = l.state();
    auto changes = [&] { return std::exchange(was, l.state()) != l.state(); };
    CHECK_FALSE(changes());
    l.use("pencil");
    CHECK(changes());
    l.use("pencil");
    CHECK_FALSE(changes());
    l.sliders("ink")->size = 99;
    CHECK(changes());
    l.rename("ink", "Black");
    CHECK(changes());
    l.remove("ink");
    CHECK(changes());
    l.bring_back();
    CHECK(changes());
}

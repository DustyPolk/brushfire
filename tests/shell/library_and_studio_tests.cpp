// The library and the studio, which lead to each other.
#include <fstream>

#include "app/acting.hpp"
#include "app/brush_files.hpp"
#include "app/studio.hpp"
#include "files/samples.hpp"
#include "hidden.hpp"

using namespace app;
using samples::Folder;
using W = Studio::What;

namespace {

constexpr Panel LIBRARY = Panel::Library;
constexpr uint64_t SECOND = 1'000'000'000;

void click_in_studio(App& a, Studio::Spot spot, uint64_t ms = 0) {
    REQUIRE(a.studio);
    const auto f = a.studio->where(spot);
    REQUIRE(f);
    const double x = (f->x + f->w / 2) * a.scale, y = (f->y + f->h / 2) * a.scale;
    a.press(Button::Left, hand(x, y, ms));
    a.release(Button::Left, hand(x, y, ms + 30));
}

// Gives the brush in the studio a name, so that it is another one than before.
void name_it(App& a, const char* name) {
    click_in_studio(a, {W::Title});
    a.write(name);
    a.key(KEY_ENTER, {}, false);
}

// A set with so many brushes that not all of them are in sight.
std::string big_set(App& a) {
    const std::string set = a.library.add_set("Many", 0);
    for (int i = 0; i < 30; i++) {
        paint::Recipe r;
        r.name = "Brush " + std::to_string(i);
        a.library.add(r, set, size_t(i));
    }
    return set;
}

// Over the brushes in the library.
void turn_wheel(App& a, double steps) {
    const Frame f = *a.frame(LIBRARY);
    a.wheel(0, steps, hand((f.x + f.w - 100) * a.scale, (f.y + 200) * a.scale, 0));
}

bool is_in_sight(const App& a, const std::string& id) {
    const Stock s = a.stock();
    const std::vector<std::string> all = a.shown_brushes();
    for (size_t i = s.first; i < s.first + s.in_sight(); i++)
        if (all[i] == id) return true;
    return false;
}

}  // namespace

TEST_CASE("a brush that was made or copied in the studio is in the hand after that, and in sight in the library") {
    App a = small();
    const std::string set = big_set(a);
    a.open_library();
    a.open_group({Group::Set, set});
    turn_wheel(a, -100);
    click_on(a, LIBRARY, {What::Act, uint64_t(Act::NewBrush)});
    name_it(a, "Mine");
    click_in_studio(a, {W::Done}, 1000);
    REQUIRE_FALSE(a.studio);
    CHECK(a.brush().make->name == "Mine");
    CHECK(a.open_set()->id == set);
    CHECK(a.marked_brush());
    CHECK(is_in_sight(a, a.in_hand));
    // And a copy of one that is far down.
    a.take(a.library.set(set)->brushes[20]);
    turn_wheel(a, 100);
    with_ctrl(a, 'b');
    name_it(a, "Another");
    click_in_studio(a, {W::Copy}, 2000);
    REQUIRE_FALSE(a.studio);
    CHECK(a.brush().make->name == "Another");
    CHECK(is_in_sight(a, a.in_hand));
    CHECK(a.library.set(set)->brushes.size() == 32);
}

TEST_CASE("a double click on a brush opens the studio, and the hand that is still down does nothing there") {
    App a = small();
    a.open_library();
    const paint::Point row = middle_of(a, LIBRARY, {What::Entry, 3});
    a.press(Button::Left, hand(row.x, row.y, 0));
    a.release(Button::Left, hand(row.x, row.y, 50));
    a.press(Button::Left, hand(row.x, row.y, 150));
    REQUIRE(a.studio);
    a.follow(hand(row.x + 30, row.y + 40, 200));
    a.release(Button::Left, hand(row.x + 30, row.y + 40, 250));
    CHECK(a.studio->subject().id == a.library.sets()[0].brushes[3]);
    CHECK_FALSE(a.studio->is_changed());
    CHECK_FALSE(a.studio->is_holding());
    CHECK(is_clean(a));
    plain(a, KEY_ESCAPE);
    CHECK_FALSE(a.studio);
    CHECK(a.frame(LIBRARY));
}

TEST_CASE("another window of the app does not take the brush out of the studio") {
    const Folder folder;
    Hidden one, two;
    one.open_library(folder / "brushes");
    two.open_library(folder / "brushes");
    const std::string id = two.app.library.add({}, two.app.library.sets()[0].id, 0);
    two.keeper.finish(two.app);
    one.keeper.keep(one.app, 1);
    REQUIRE(one.app.library.find(id));
    one.app.take(id);
    with_ctrl(one.app, 'b');
    name_it(one.app, "Mine");
    two.app.library.remove(id);
    two.keeper.finish(two.app);
    one.keeper.keep(one.app, 2);
    click_in_studio(one.app, {W::Done}, 1000);
    REQUIRE_FALSE(one.app.studio);
    CHECK(one.app.brush().make->name == "Mine");
    // It counts for the other one as well.
    one.keeper.finish(one.app);
    two.keeper.keep(two.app, 3);
    REQUIRE(two.app.library.find(id));
    CHECK(two.app.library.find(id)->brush.make->name == "Mine");
}

TEST_CASE("whoever is cut off while a brush is changed in the studio finds it in the library the next time") {
    const Folder folder;
    {
        Hidden d;
        d.open_library(folder / "brushes");
        with_ctrl(d.app, 'b');
        name_it(d.app, "Half done");
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_QUIT;
        d.take(e);
        CHECK(d.over);
        d.finish(1);
    }
    Hidden d;
    d.open_library(folder / "brushes");
    CHECK(d.app.library.search("Half done").size() == 1);
    REQUIRE(d.app.library.find("ink"));
    CHECK(d.app.library.find("ink")->brush.make->name == "Ink");
    CHECK(d.app.library.count() == paint::shipped_brushes().size() + 1);
}

// Makes it look as if a process with this number were running.
void begin(const Folder& folder, int pid) {
    std::filesystem::create_directories(folder / "proc/" + std::to_string(pid));
    std::ofstream(folder / "proc/" + std::to_string(pid) + "/stat") << pid << " (a) S 1 1 1 0 -1 4194304 81 0 0 0 0 0 0 0 20 0 1 0 100 4022272 610\n";
}
size_t copies_in(const Folder& folder) {
    std::error_code none;
    return size_t(std::distance(std::filesystem::directory_iterator(folder / "state", none), {}));
}

TEST_CASE("a brush that is open in the studio when the app is killed comes back the next time") {
    const Folder folder;
    begin(folder, 7);
    begin(folder, 8);
    {
        Hidden d;
        d.rescue = files::Rescue(folder / "state", 7, folder / "proc");
        d.open_library(folder / "brushes");
        with_ctrl(d.app, 'b');
        name_it(d.app, "Half done");
        CHECK(d.draft_due());
        while (d.app.is_busy()) d.app.tick(1);  // it paints with the new brush first
        d.keep_brushes(1);
        CHECK_FALSE(d.draft_due());
        // It ends here, without a word to anybody.
    }
    // As long as it runs, the brush is its own.
    CHECK(files::Rescue(folder / "state", 8, folder / "proc").left_brushes().empty());
    std::filesystem::remove(folder / "proc/7/stat");
    for (int i = 0; i < 2; i++) {
        Hidden d;
        d.rescue = files::Rescue(folder / "state", 8, folder / "proc");
        d.open_library(folder / "brushes");
        const std::vector<std::string> ids = d.app.library.search("Half done");
        REQUIRE(ids.size() == 1);
        CHECK(d.app.library.set_of(ids[0])->name == "Found");
        CHECK(d.app.library.count() == paint::shipped_brushes().size() + 1);
        CHECK(d.app.frame(Panel::Report).has_value() == (i == 0));
        CHECK(copies_in(folder) == 0);
        d.finish(1);
    }
}

TEST_CASE("the copy of a brush in the studio is gone once the brush is saved or not wanted") {
    for (const size_t answer : {0u, 1u}) {
        CAPTURE(answer);
        const Folder folder;
        begin(folder, 7);
        Hidden d;
        d.rescue = files::Rescue(folder / "state", 7, folder / "proc");
        d.open_library(folder / "brushes");
        with_ctrl(d.app, 'b');
        name_it(d.app, "Half done");
        while (d.app.is_busy()) d.app.tick(1);
        d.keep_brushes(1);
        d.drafter.wait();
        CHECK(copies_in(folder) == 1);
        d.app.key(KEY_ESCAPE, {}, false);
        click_in_studio(d.app, {W::Answer, answer}, 1000);
        REQUIRE_FALSE(d.app.studio);
        while (d.app.is_busy()) d.app.tick(1);  // a slow computer still paints the strokes on the panels
        d.keep_brushes(2);
        // Until the library is saved, there is only the copy.
        CHECK(copies_in(folder) == (answer == 0 ? 1 : 0));
        d.keep_brushes(3 * SECOND);
        d.keeper.wait();
        d.keep_brushes(3 * SECOND + 1);
        CHECK(copies_in(folder) == 0);
        CHECK(d.app.library.search("Half done").size() == (answer == 0 ? 1 : 0));
    }
}

TEST_CASE("a picture that is dropped on the studio is for its brush, and brushes go into the library") {
    const Folder folder;
    files::Bytes px;
    // A dark patch on white.
    for (int i = 0; i < 24 * 24; i++) {
        const uint8_t light = i % 24 > 6 && i % 24 < 18 && i / 24 > 6 && i / 24 < 18 ? 20 : 255;
        px.insert(px.end(), {light, light, light, 255});
    }
    files::write_file(folder / "Leaf.png", files::encode_png(24, 24, px), false);
    paint::Recipe r;
    r.name = "Reed";
    files::write_file(folder / "Reed.firebrush", files::pack_brushes({"", {{r, {}}}, {}}), false);
    Hidden d;
    auto drop = [&](const std::string& path) {
        for (const SDL_EventType type : {SDL_EVENT_DROP_BEGIN, SDL_EVENT_DROP_FILE, SDL_EVENT_DROP_COMPLETE}) {
            SDL_Event e = blank_event();
            e.type = type;
            e.drop.x = 400, e.drop.y = 300;
            e.drop.data = type == SDL_EVENT_DROP_FILE ? path.c_str() : nullptr;
            d.take(e);
        }
        d.wait_for_brushes();
    };
    d.app.change_brush("ink");
    drop(folder / "Leaf.png");
    REQUIRE(d.app.studio->recipe().tip);
    CHECK(d.app.studio->recipe().tip->name() == "Leaf");
    drop(folder / "Reed.firebrush");
    CHECK(says(d.app, "Imported “Reed”"));
    CHECK(d.app.studio);
    plain(d.app, KEY_ESCAPE);
    CHECK(d.app.library.search("Reed").size() == 1);
}

TEST_CASE("the brush of the studio is in the hand after Done, also if another one came in meanwhile") {
    App a = small();
    a.change_brush("pencil");
    SUBCASE("changed") { name_it(a, "Mine"); }
    SUBCASE("or as it was") {}
    import_brushes(a, {{"Reed.firebrush", {{}, {{paint::Recipe{}, {}}}, {}}, {}}});
    CHECK(a.in_hand != "pencil");
    click_in_studio(a, {W::Done}, 1000);
    REQUIRE_FALSE(a.studio);
    CHECK(a.in_hand == "pencil");
}

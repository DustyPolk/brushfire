// How the user's brushes are kept in a folder while the app runs, and between two times.
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#include "app/acting.hpp"
#include "app/studio.hpp"
#include "files/samples.hpp"
#include "hidden.hpp"

using namespace app;
using paint::Recipe, paint::Tool;
using samples::Folder;

namespace {

constexpr uint64_t SECOND = 1'000'000'000;

Recipe called(const std::string& name, float size) {
    Recipe r;
    r.name = name;
    r.size = size;
    return r;
}
std::vector<std::string> names_in(const App& a, const paint::Set& set) {
    std::vector<std::string> out;
    for (const std::string& id : set.brushes) out.push_back(a.library.find(id)->brush.make->name);
    return out;
}
using Names = std::vector<std::string>;
Names names_in(const App& a, const std::string& set) {
    for (const paint::Set& s : a.library.sets())
        if (s.name == set) return names_in(a, s);
    return {"no such set"};
}

}  // namespace

TEST_CASE("what is done to the brushes is still there when the app is started again") {
    const Folder folder;
    std::vector<paint::Set> sets;
    std::string mine;
    {
        Hidden d;
        d.open_library(folder / "brushes");
        App& a = d.app;
        mine = a.library.add(called("Mine", 77), a.library.sets()[0].id, 0);
        const std::string set = a.library.add_set("My set", 0);
        a.library.move(id_of(Tool::Marker), set, 0);
        a.library.rename(id_of(Tool::Pencil), "Graphite");
        a.library.remove(id_of(Tool::Air));
        a.library.pin(mine, true);
        a.library.move_pin(mine, 0);
        a.library.sliders(mine)->size = 12;
        a.library.sliders(mine)->opacity = 0.5f;
        a.take(mine);
        drag(a, 100, 300, 200, 300);
        sets = a.library.sets();
        d.finish(SECOND);
    }
    Hidden d;
    d.open_library(folder / "brushes");
    const App& a = d.app;
    CHECK(a.library.sets() == sets);
    CHECK(names_in(a, a.library.sets()[0]) == Names{"Marker"});
    CHECK(names_in(a, a.library.sets()[1]) == Names{"Mine", "Ink", "Graphite", "Eraser", "Blend"});
    CHECK(a.library.pins().front() == mine);
    CHECK(a.library.pins().size() == 6);
    CHECK(a.library.recent() == std::vector{mine});
    CHECK(a.library.missing() == 1);
    // The brush that was painted with last is in the hand again, just as it was.
    CHECK(a.in_hand == mine);
    CHECK(a.brush().size == 12);
    CHECK(a.brush().opacity == 0.5f);
    CHECK(*a.brush().make == called("Mine", 77));
    CHECK(a.note.empty());
    CHECK_FALSE(a.frame(Panel::Report));
}

TEST_CASE("the window can be shown while the brushes are read, and all of them are there after that") {
    const Folder folder;
    {
        Hidden d;
        d.open_library(folder / "brushes");
        for (int i = 0; i < 20; i++) d.app.library.add(called("Mine " + std::to_string(i), 77), d.app.library.sets()[0].id);
        d.app.library.pin(d.app.library.sets()[0].brushes.back(), true);
        d.finish(SECOND);
    }
    Hidden d, other;
    d.open_library(folder / "brushes", [&] { (void)d.seen(5, 5); });
    other.open_library(folder / "brushes");
    CHECK(d.app.library.sets() == other.app.library.sets());
    CHECK(d.app.library.pins() == other.app.library.pins());
    CHECK(d.app.library.find(d.app.library.pins().back())->brush.make->name == "Mine 19");
    CHECK(d.app.note.empty());
}

TEST_CASE("a name that is typed halfway is kept when the app ends") {
    const Folder folder;
    {
        Hidden d;
        d.open_library(folder / "brushes");
        d.app.open_library();
        click_on(d.app, Panel::Library, {What::Act, uint64_t(Act::NameBrush)});
        d.app.write("Quill");
        d.finish(SECOND);
    }
    Hidden d;
    d.open_library(folder / "brushes");
    CHECK(d.app.brush().make->name == "Quill");
}

TEST_CASE("the brushes are saved once nothing has changed for a second, and not with each movement of a slider") {
    const Folder folder;
    Hidden d;
    d.open_library(folder / "brushes");
    auto kept_size = [&] {
        d.keeper.wait();
        Hidden other;
        other.open_library(folder / "brushes");
        return set(other.app, Tool::Ink).size;
    };
    d.keeper.keep(d.app, SECOND);
    CHECK_FALSE(d.keeper.due());
    // A slider is pulled for some seconds.
    uint64_t now = SECOND;
    for (int i = 0; i < 30; i++) {
        now += SECOND / 10;
        set(d.app, Tool::Ink).size = float(40 + i);
        d.keeper.keep(d.app, now);
        CHECK(d.keeper.due() == now + SECOND);
        CHECK_FALSE(d.keeper.is_at_it());
    }
    d.keeper.keep(d.app, now + SECOND - 1);
    CHECK_FALSE(d.keeper.is_at_it());
    CHECK(kept_size() == 8);
    d.keeper.keep(d.app, now + SECOND);
    CHECK(d.keeper.is_at_it());
    CHECK(kept_size() == 69);
    d.keeper.keep(d.app, now + SECOND + 1);
    CHECK_FALSE(d.keeper.due());
    CHECK_FALSE(d.keeper.is_at_it());
    // What changes while it is being saved is saved after that.
    set(d.app, Tool::Ink).size = 5;
    d.keeper.keep(d.app, now + 2 * SECOND);
    d.keeper.keep(d.app, now + 3 * SECOND);
    set(d.app, Tool::Ink).size = 6;
    d.keeper.wait();
    d.keeper.keep(d.app, now + 4 * SECOND);
    CHECK(d.keeper.due() == now + 5 * SECOND);
    d.keeper.keep(d.app, now + 5 * SECOND);
    CHECK(kept_size() == 6);
}

TEST_CASE("that the brushes cannot be saved is told once, and it is tried again") {
    const Folder folder;
    std::ofstream(folder / "taken") << "a file where the folder should be";
    Hidden d;
    d.open_library(folder / "taken/brushes");
    set(d.app, Tool::Ink).size = 50;
    uint64_t now = SECOND;
    auto go_on = [&](uint64_t some) {
        now += some;
        d.keeper.keep(d.app, now);
        d.keeper.wait();
        d.keeper.keep(d.app, now);
    };
    go_on(0);
    go_on(SECOND);
    CHECK(says(d.app, "Could not save your brushes: "));
    d.app.say("");
    for (int i = 0; i < 100; i++) go_on(SECOND);
    CHECK(d.app.note.empty());
    std::filesystem::remove(folder / "taken");
    for (int i = 0; i < 30; i++) go_on(SECOND);
    CHECK_FALSE(d.keeper.due());
    Hidden other;
    other.open_library(folder / "taken/brushes");
    CHECK(set(other.app, Tool::Ink).size == 50);
}

TEST_CASE("a brush that cannot be saved is told about once, and all others are saved") {
    const Folder folder;
    Hidden d;
    d.open_library(folder / "brushes");
    const std::string bad = d.app.library.add(called("Bad", 20), "basics");
    const std::string mine = d.app.library.add(called("Mine", 30), d.app.library.add_set("My set"));
    std::filesystem::create_directories(folder / ("brushes/" + bad + ".firebrush"));  // in the way
    uint64_t now = SECOND;
    auto go_on = [&](uint64_t some) {
        now += some;
        d.keeper.keep(d.app, now);
        d.keeper.wait();
        d.keeper.keep(d.app, now);
    };
    go_on(0);
    go_on(SECOND);
    CHECK(says(d.app, "Could not save “Bad”: "));
    d.app.say("");
    set(d.app, Tool::Ink).size = 50;
    for (int i = 0; i < 100; i++) go_on(SECOND);
    CHECK(d.app.note.empty());
    Hidden other;
    other.open_library(folder / "brushes");
    CHECK(other.app.library.set_of(mine)->name == "My set");
    CHECK(set(other.app, Tool::Ink).size == 50);
    // It stays in this window, whatever is saved in the other one.
    other.app.library.add_set("Theirs");
    other.finish(now);
    go_on(SECOND);
    CHECK(d.app.library.find(bad));
}

TEST_CASE("when the app ends, brushes that are saved already are not written again") {
    const Folder folder;
    Hidden d;
    d.open_library(folder / "brushes");
    const std::string mine = d.app.library.add(called("Mine", 30), "basics");
    d.keeper.keep(d.app, SECOND);
    d.keeper.keep(d.app, 2 * SECOND);
    CHECK(d.keeper.is_at_it());
    // The app is left while they are being saved, and something else has changed.
    set(d.app, Tool::Ink).size = 50;
    d.keeper.wait();
    const std::string file = folder / ("brushes/" + mine + ".firebrush");
    std::filesystem::last_write_time(file, {});
    d.finish(3 * SECOND);
    CHECK(std::filesystem::last_write_time(file) == std::filesystem::file_time_type{});
    Hidden other;
    other.open_library(folder / "brushes");
    CHECK(set(other.app, Tool::Ink).size == 50);
}

TEST_CASE("files of brushes that cannot be read are told about, and what is in them is not lost") {
    const Folder folder;
    const auto lives_with = [&](const std::string& name) {
        Hidden d;
        d.open_library(folder / "brushes");
        d.app.library.rename(id_of(Tool::Ink), name);
        d.finish(SECOND);
        return d.app.frame(Panel::Report) ? d.app.report.title : "";
    };
    CHECK(lives_with("Quill").empty());
    // Something writes over all that is there.
    std::vector<std::string> scribbles;
    for (const auto& file : std::filesystem::directory_iterator(folder / "brushes")) {
        scribbles.push_back("scribble " + std::to_string(scribbles.size()));
        std::ofstream(file.path()) << scribbles.back();
    }
    CHECK_FALSE(scribbles.empty());
    CHECK(lives_with("Nib") == "Some of your brushes could not be read");
    std::vector<std::string> left;
    for (const auto& file : std::filesystem::recursive_directory_iterator(folder / "brushes"))
        if (file.is_regular_file()) std::getline(std::ifstream(file.path()), left.emplace_back());
    for (const std::string& s : scribbles) CHECK(std::find(left.begin(), left.end(), s) != left.end());
}

// Two windows

namespace {

// A window of the app that is one of several with the same brushes.
struct Window : Hidden {
    uint64_t now = SECOND;
    explicit Window(const std::string& folder) { open_library(folder); }
    void look() {  // as with everything that happens in the window
        while (app.is_busy()) app.tick(now += SECOND / 60);
        keeper.keep(app, now);
    }
    void leave() {
        look();
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        take(e);
        look();
        keeper.wait();
        look();
        // The next change has to be at another time.
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
};

}  // namespace

TEST_CASE("what is done to the brushes in one window of the app is there in the other one as well") {
    const Folder folder;
    Window one(folder / "brushes"), two(folder / "brushes");
    take(two.app, Tool::Marker);
    two.app.open_library();
    two.leave();
    one.app.library.add(called("Mine", 77), one.app.library.add_set("My set", 0));
    set(one.app, Tool::Marker).size = 99;
    one.leave();
    two.look();
    CHECK(two.app.library.sets() == one.app.library.sets());
    CHECK(two.app.brush().size == 99);
    // The hand and the library are as they were.
    CHECK(two.app.in_hand == id_of(Tool::Marker));
    CHECK(two.app.frame(Panel::Library));
    CHECK(two.app.open_set()->name == "Basics");
    // And back again. Nobody has lost anything.
    two.app.library.rename(id_of(Tool::Ink), "Quill");
    two.leave();
    one.look();
    CHECK(one.app.library.find(id_of(Tool::Ink))->brush.make->name == "Quill");
    CHECK(one.app.library.sets()[0].name == "My set");
    CHECK(Window(folder / "brushes").app.library.sets() == one.app.library.sets());
}

TEST_CASE("a window whose studio or search is open loses nothing of the other one, and gets it after that") {
    for (const bool in_studio : {true, false}) {
        CAPTURE(in_studio);
        const Folder folder;
        Window one(folder / "brushes"), two(folder / "brushes");
        App& a = one.app;
        if (in_studio) {
            with_ctrl(a, 'b');
            REQUIRE(a.studio);
        } else {
            a.open_library();
            click_on(a, Panel::Library, {What::Search});
            a.write("ink");
        }
        const std::string set = two.app.library.add_set("Portraits", 0), theirs = two.app.library.add(called("Theirs", 77), set);
        two.app.library.pin(theirs, true);
        two.leave();
        one.look();
        // Whatever is saved from here does not know of that yet.
        a.library.rename(id_of(Tool::Marker), "Felt pen");
        one.leave();
        if (in_studio) {
            plain(a, KEY_ESCAPE);
            REQUIRE_FALSE(a.studio);
        } else plain(a, KEY_ENTER);
        one.look();
        const Window next(folder / "brushes");
        for (const App* b : {&next.app, static_cast<const App*>(&a)}) {
            CHECK(names_in(*b, "Portraits") == Names{"Theirs"});
            CHECK(b->library.pins().back() == theirs);
            CHECK(b->library.find(id_of(Tool::Marker))->brush.make->name == "Felt pen");
        }
    }
}

TEST_CASE("a damaged file among the brushes does not keep two windows from each other") {
    const Folder folder;
    std::filesystem::create_directories(folder / "brushes");
    std::ofstream(folder / "brushes/broken.firebrush") << "half a file";
    Window one(folder / "brushes"), two(folder / "brushes");
    one.app.library.add(called("Mine", 77), one.app.library.add_set("My set", 0));
    one.leave();
    two.look();
    CHECK(two.app.library.sets()[0].name == "My set");
    set(two.app, Tool::Ink).size = 50;
    two.leave();
    one.look();
    CHECK(one.app.library.sets()[0].name == "My set");
    CHECK(set(one.app, Tool::Ink).size == 50);
}

TEST_CASE("brushes that are made while the folder cannot be read are told about, and come to the others once it can") {
    const Folder folder;
    const std::string brushes = folder / "brushes";
    {
        Window before(brushes);
        before.app.library.add(called("Mine", 77), before.app.library.add_set("My set", 0));
        before.leave();
    }
    std::filesystem::rename(brushes, folder / "elsewhere");
    std::ofstream(brushes) << "a file where the folder should be";
    Window one(brushes);
    one.app.library.add(called("New", 33), one.app.library.add_set("New set", 0));
    one.look();
    one.now += SECOND;
    one.look();
    one.keeper.wait();
    one.look();
    CHECK(says(one.app, "Could not save your brushes: "));
    std::filesystem::remove(brushes);
    std::filesystem::rename(folder / "elsewhere", brushes);
    one.now += 20 * SECOND;
    one.look();
    one.keeper.wait();
    one.look();
    const Window next(brushes);
    for (const App* a : {&next.app, static_cast<const App*>(&one.app)}) {
        CHECK(names_in(*a, "New set") == Names{"New"});
        CHECK(names_in(*a, "My set") == Names{"Mine"});
    }
    CHECK_FALSE(one.keeper.due());
}

TEST_CASE("what was deleted can be brought back although another window has changed the brushes meanwhile") {
    const Folder folder;
    Window one(folder / "brushes"), two(folder / "brushes");
    one.app.library.remove(id_of(Tool::Pencil));
    one.leave();
    two.look();
    CHECK_FALSE(two.app.library.find(id_of(Tool::Pencil)));
    set(two.app, Tool::Ink).size = 50;
    two.leave();
    one.look();
    CHECK(set(one.app, Tool::Ink).size == 50);
    CHECK(one.app.library.bring_back());
    CHECK(names_in(one.app, one.app.library.sets()[0]) == Names{"Ink", "Pencil", "Marker", "Airbrush", "Eraser", "Blend"});
}

TEST_CASE("a brush that is held, named or exported is not taken away by another window") {
    const Folder folder;
    Window one(folder / "brushes"), two(folder / "brushes");
    one.app.library.rename(id_of(Tool::Ink), "Quill");
    one.leave();
    App& a = two.app;
    a.open_library();
    click_on(a, Panel::Library, {What::Act, uint64_t(Act::NameSet)});
    two.look();
    CHECK(a.is_writing());
    CHECK(a.brush().make->name == "Ink");
    plain(a, KEY_ESCAPE);
    const paint::Point row = middle_of(a, Panel::Library, {What::Entry, 0});
    a.press(Button::Left, hand(row.x, row.y, 0));
    two.look();
    CHECK(a.brush().make->name == "Ink");
    a.release(Button::Left, hand(row.x, row.y, 50));
    two.look();
    CHECK(a.brush().make->name == "Quill");
    // A file is picked for it.
    click_on(a, Panel::Library, {What::Act, uint64_t(Act::SendBrush)});
    a.go_away(true);
    one.look();
    one.app.library.remove(id_of(Tool::Ink));
    one.leave();
    two.look();
    two.picked(Picking::ExportBrushes, folder / "Quill.firebrush");
    CHECK(says(a, "Exported “Quill”"));
    CHECK(files::load_brushes(folder / "Quill.firebrush").brushes.at(0).recipe.name == "Quill");
    two.look();
    CHECK_FALSE(a.library.find(id_of(Tool::Ink)));
}

TEST_CASE("the brushes stay in the app when their folder is damaged or taken away while it runs") {
    const Folder folder;
    Window one(folder / "brushes");
    one.app.library.rename(id_of(Tool::Ink), "Quill");
    one.leave();
    for (const auto& file : std::filesystem::directory_iterator(folder / "brushes")) files::write_file(file.path(), files::Bytes{1, 2, 3}, false);
    one.look();
    CHECK(one.app.brush().make->name == "Quill");
    std::filesystem::remove_all(folder / "brushes");
    one.look();
    CHECK(one.app.brush().make->name == "Quill");
    // All of them are written again with the next change.
    set(one.app, Tool::Marker).size = 50;
    one.leave();
    CHECK(Window(folder / "brushes").app.brush().make->name == "Quill");
}

TEST_CASE("without a folder nothing is kept, and that is no fault") {
    Hidden d;
    d.open_library("");
    d.app.library.rename(id_of(Tool::Ink), "Quill");
    d.keeper.keep(d.app, SECOND);
    CHECK_FALSE(d.keeper.due());
    d.finish(SECOND);
    CHECK(d.app.note.empty());
    CHECK(d.app.brush().make->name == "Quill");
}

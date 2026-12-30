// How the user's brushes are kept in a folder while the app runs, and between two times.
#include <algorithm>
#include <filesystem>
#include <fstream>

#include "app/acting.hpp"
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

// The folder of the user's brushes: that the library comes back as it was, and that nothing gets lost.
#include "files/shelf.hpp"

#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <fstream>
#include <random>

#include "brush_samples.hpp"
#include "doctest.h"
#include "files/zip.hpp"
#include "samples.hpp"

using namespace brush_samples;
using paint::Library, paint::Recipe, paint::Entry;
using files::Bytes, files::Shelf;
using samples::Folder;

namespace {

namespace fs = std::filesystem;

const std::vector<Library::Shipped>& shipped() {
    static const std::vector<Library::Shipped> all = paint::shipped_brushes();
    return all;
}

void check_same(const Library& a, const Library& b) {
    const Library::Kept x = a.kept(), y = b.kept();
    CHECK((x.sets == y.sets));
    CHECK(x.pins == y.pins);
    CHECK(x.recent == y.recent);
    CHECK(x.removed == y.removed);
    REQUIRE(x.entries.size() == y.entries.size());
    for (size_t i = 0; i < x.entries.size(); i++) {
        const Entry &e = x.entries[i], &f = y.entries[i];
        CAPTURE(e.id);
        CHECK(e.id == f.id);
        CHECK((*e.brush.make == *f.brush.make));
        CHECK((*e.origin == *f.origin));
        CHECK(e.built_in == f.built_in);
        CHECK(e.brush.size == f.brush.size);
        CHECK(e.brush.opacity == f.brush.opacity);
        CHECK(e.brush.smooth == f.brush.smooth);
        CHECK(e.brush.hard == f.brush.hard);
        CHECK(e.brush.flow == f.brush.flow);
    }
}

// What an app has after it started: the shelf, and what was on it.
struct Opened {
    Shelf shelf;
    Shelf::Loaded loaded;
    Library& library = loaded.library;
    std::vector<std::string>& faults = loaded.faults;
    explicit Opened(const std::string& folder) : shelf(folder), loaded(shelf.load(shipped())) {}
    void save() { shelf.save(library); }
};

std::vector<std::string> files_in(const std::string& folder) {
    std::vector<std::string> out;
    if (fs::exists(folder))
        for (const auto& f : fs::recursive_directory_iterator(folder))
            if (f.is_regular_file()) out.push_back(fs::relative(f.path(), folder).string());
    std::sort(out.begin(), out.end());
    return out;
}

void write(const std::string& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }
void write(const std::string& path, const Bytes& data) { write(path, std::string(data.begin(), data.end())); }
std::string read(const std::string& path) {
    const Bytes b = files::read_file(path);
    return {b.begin(), b.end()};
}

Bytes brush_file(const std::string& name) { return files::pack_brushes({"", {{named(name), {}}}, {}}); }

std::string name_of(const Library& l, const std::string& id) { return l.find(id) ? l.find(id)->brush.make->name : "(none)"; }

}  // namespace

TEST_CASE("without a folder there are the brushes of the app, and looking makes none") {
    const Folder temp;
    Opened o(temp / "brushes");
    CHECK(o.faults.empty());
    check_same(o.library, Library(shipped()));
    CHECK(!fs::exists(temp / "brushes"));
}

TEST_CASE("an empty path keeps nothing at all") {
    Opened o("");
    o.library.add(named("Mine"), "basics");
    o.save();
    check_same(Opened("").library, Library(shipped()));
}

TEST_CASE("the folder is in the data of the user") {
    const auto restore = [](const char* name, const char* was) { was ? ::setenv(name, was, 1) : ::unsetenv(name); };
    const std::string data = std::getenv("XDG_DATA_HOME") ? std::getenv("XDG_DATA_HOME") : "";
    const std::string home = std::getenv("HOME") ? std::getenv("HOME") : "";
    ::setenv("XDG_DATA_HOME", "/somewhere", 1);
    CHECK(Shelf::usual_folder() == "/somewhere/brushfire/brushes");
    ::unsetenv("XDG_DATA_HOME");
    ::setenv("HOME", "/me", 1);
    CHECK(Shelf::usual_folder() == "/me/.local/share/brushfire/brushes");
    ::unsetenv("HOME");
    CHECK(Shelf::usual_folder() == "");
    restore("XDG_DATA_HOME", data.empty() ? nullptr : data.c_str());
    restore("HOME", home.empty() ? nullptr : home.c_str());
}

TEST_CASE("the library comes back as it was left") {
    const Folder temp;
    const std::string folder = temp / "brushes";
    Opened first(folder);
    Library& l = first.library;
    std::mt19937 random(2);
    const std::string set = l.add_set("Mine 😀", 0);
    // Sliders that fit the limits of their brush.
    const auto any = [&] {
        Recipe r = any_recipe(random);
        r.least_size = 1, r.most_size = 500, r.least_opacity = 0.01f, r.most_opacity = 1;
        return r;
    };
    const std::string a = l.add(any(), set), b = l.add(any(), set), c = l.add(any(), "basics", 1);
    l.pin(a, true);
    l.pin("marker", false);
    l.use(b);
    l.use("ink");
    l.remove("airbrush");
    l.move("pencil", set, 0);
    Recipe changed = *l.find("ink")->brush.make;
    changed.spacing = 0.33f;
    l.change("ink", changed);
    l.sliders("ink")->size = 77;
    l.sliders("eraser")->opacity = 0.25f;
    l.sliders("eraser")->smooth = 0.5f;
    l.sliders("eraser")->hard = 0;
    l.sliders(c)->flow = 0.5f;
    l.change(b, any());
    first.save();

    Opened second(folder);
    CHECK(second.faults.empty());
    check_same(l, second.library);
    // Only brushes that were made or changed have a file.
    std::vector<std::string> wanted{a + ".firebrush", b + ".firebrush", c + ".firebrush", "ink.firebrush", "library.json"};
    std::sort(wanted.begin(), wanted.end());
    CHECK(files_in(folder) == wanted);
}

TEST_CASE("where reset leads is kept, for brushes of the app too") {
    const Folder temp;
    Opened first(temp.path);
    Recipe r = *first.library.find("ink")->brush.make;
    r.spacing = 0.4f;
    first.library.change("ink", r);
    first.library.set_origin("ink");
    first.library.rename("pencil", "My pencil");
    const std::string own = first.library.add(named("Own"), "basics");
    Recipe o = named("Own");
    o.spacing = 0.9f;
    first.library.change(own, o);
    first.save();
    Opened second(temp.path);
    check_same(first.library, second.library);
    CHECK(!second.library.find("ink")->is_changed());
    second.library.reset(own);
    CHECK(second.library.find(own)->brush.make->spacing == 0.1f);
}

TEST_CASE("a brush of the app that is reset needs no file any more") {
    const Folder temp;
    Opened o(temp.path);
    Recipe r = *o.library.find("ink")->brush.make;
    r.spacing = 0.4f;
    o.library.change("ink", r);
    o.save();
    CHECK(fs::exists(temp / "ink.firebrush"));
    o.library.reset("ink");
    o.save();
    CHECK(files_in(temp.path) == std::vector<std::string>{"library.json"});
}

TEST_CASE("the file of a brush that is removed goes, and comes back with the brush") {
    const Folder temp;
    Opened o(temp.path);
    const std::string id = o.library.add(named("Mine"), "basics");
    o.save();
    o.library.remove(id);
    o.save();
    CHECK(files_in(temp.path) == std::vector<std::string>{"library.json"});
    CHECK(!Opened(temp.path).library.find(id));
    o.library.bring_back();
    o.save();
    CHECK(name_of(Opened(temp.path).library, id) == "Mine");
}

TEST_CASE("only what has changed is written again") {
    const Folder temp;
    Opened o(temp.path);
    const std::string id = o.library.add(named("Mine"), "basics"), other = o.library.add(named("Other"), "basics");
    o.save();
    const auto age = [&](const std::string& name) { fs::last_write_time(temp / name, fs::file_time_type{}); };
    const auto is_old = [&](const std::string& name) { return fs::last_write_time(temp / name) == fs::file_time_type{}; };
    const auto age_all = [&] { age(id + ".firebrush"), age(other + ".firebrush"), age("library.json"); };
    age_all();
    o.save();
    CHECK(is_old(id + ".firebrush"));
    CHECK(is_old("library.json"));
    o.library.sliders(id)->size = 99;
    o.save();
    CHECK(is_old(id + ".firebrush"));
    CHECK(!is_old("library.json"));
    age_all();
    Recipe r = named("Mine");
    r.spacing = 1;
    o.library.change(id, r);
    o.save();
    CHECK(!is_old(id + ".firebrush"));
    CHECK(is_old(other + ".firebrush"));
    // And the same after the app was closed.
    Opened again(temp.path);
    age_all();
    again.save();
    CHECK(is_old(id + ".firebrush"));
    CHECK(is_old("library.json"));
}

TEST_CASE("a brush that cannot be read is told about and stays where it is") {
    const Folder temp;
    Opened first(temp.path);
    const std::string id = first.library.add(named("Mine"), "basics"), good = first.library.add(named("Good"), "basics");
    first.save();
    write(temp / (id + ".firebrush"), std::string("half a fi"));
    Opened second(temp.path);
    REQUIRE(second.faults.size() == 1);
    CHECK(second.faults[0] == "Could not open " + id + ".firebrush: it is not a brush file or a picture");
    CHECK(!second.library.find(id));
    CHECK(name_of(second.library, good) == "Good");
    second.library.remove(good);
    second.save();
    CHECK(read(temp / (id + ".firebrush")) == "half a fi");
}

TEST_CASE("a damaged file of a brush of the app is not written over when that brush is changed") {
    const Folder temp;
    write(temp / "ink.firebrush", std::string("half a fi"));
    Opened o(temp.path);
    CHECK(o.faults.size() == 1);
    Recipe r = *o.library.find("ink")->brush.make;
    r.spacing = 0.4f;
    o.library.change("ink", r);
    o.save();
    CHECK(read(temp / "ink.firebrush.kept") == "half a fi");
    CHECK(Opened(temp.path).library.find("ink")->brush.make->spacing == 0.4f);
}

TEST_CASE("a brush whose picture is missing comes without it, and its file is never written over or thrown away") {
    const Folder temp;
    const std::string list = R"({"brushfire": 1, "brushes": [{"name": "Mine", "tip": {"file": "pictures/0.png"}}]})";
    const Bytes file = files::zip({{"brushes.json", {list.begin(), list.end()}}});
    write(temp / "mine.firebrush", file);
    Opened o(temp.path);
    CHECK(o.faults == std::vector<std::string>{"mine.firebrush: The tip of “Mine” is missing"});
    CHECK(name_of(o.library, "mine") == "Mine");
    o.save();
    CHECK(files::read_file(temp / "mine.firebrush") == file);
    o.library.remove("mine");
    o.save();
    CHECK(files::read_file(temp / "mine.firebrush.kept") == file);
    CHECK(!Opened(temp.path).library.find("mine"));
}

TEST_CASE("what another app wrote is neither lost nor taken away") {
    const Folder temp;
    Opened one(temp.path), two(temp.path);
    const std::string id = one.library.add(named("From one"), "basics");
    CHECK(two.library.add(named("From two"), "basics") == id);
    one.save();
    two.save();
    Opened three(temp.path);
    CHECK(name_of(three.library, id) == "From two");
    CHECK(name_of(three.library, id + "-kept") == "From one");
    // The first one does not take away what is not its own any more.
    one.library.remove(id);
    one.save();
    CHECK(name_of(Opened(temp.path).library, id) == "From two");
}

TEST_CASE("files that somebody put into the folder come into the set Found, and stay once") {
    const Folder temp;
    Opened first(temp.path);
    first.save();
    write(temp / "ink-wash.firebrush", brush_file("Wash"));
    write(temp / "A Set.firebrush", files::pack_brushes({"Theirs", {{named("One"), {}}, {named("Two"), {}}}, {}}));
    write(temp / "notes.txt", std::string("not a brush"));
    Opened second(temp.path);
    CHECK(second.faults.empty());
    const paint::Set* found = second.library.set("found");
    REQUIRE(found);
    std::vector<std::string> names;
    for (const std::string& id : found->brushes) names.push_back(name_of(second.library, id));
    std::sort(names.begin(), names.end());
    CHECK(names == std::vector<std::string>{"One", "Two", "Wash"});
    second.save();
    second.save();
    Opened third(temp.path);
    CHECK(third.faults.empty());
    check_same(second.library, third.library);
    CHECK(fs::exists(temp / "taken/A Set.firebrush"));
    CHECK(fs::exists(temp / "ink-wash.firebrush"));
    CHECK(fs::exists(temp / "notes.txt"));
}

TEST_CASE("a damaged list costs no brush, and is kept") {
    for (const char* damage : {"{\"brushfire\": 1, \"sets\": [", "", "[1, 2]", "not json at all"}) {
        CAPTURE(damage);
        const Folder temp;
        Opened first(temp.path);
        const std::string id = first.library.add(named("Mine"), "basics");
        Recipe r = *first.library.find("ink")->brush.make;
        r.spacing = 0.4f;
        first.library.change("ink", r);
        first.save();
        write(temp / "library.json", std::string(damage));
        Opened second(temp.path);
        REQUIRE(second.faults.size() == 1);
        CHECK(second.faults[0].starts_with("Could not open library.json: "));
        CHECK(name_of(second.library, id) == "Mine");
        CHECK(second.library.find("ink")->brush.make->spacing == 0.4f);
        CHECK(second.library.set_of("ink")->id == "basics");
        CHECK(second.library.pins().size() == 6);
        second.save();
        CHECK(read(temp / "library.json.kept") == damage);
        CHECK(Opened(temp.path).faults.empty());
    }
}

TEST_CASE("a list from a newer version is read as far as it can be, and a copy of it is kept") {
    const Folder temp;
    const std::string newer = R"({"brushfire": 9, "sets": [{"id": "mine", "name": "Mine", "brushes": ["ink", "new-thing"]}], "stars": [1]})";
    write(temp / "library.json", newer);
    write(temp / "new-thing.firebrush", std::string("something of tomorrow"));
    Opened o(temp.path);
    CHECK(o.faults.size() == 2);
    CHECK(o.library.set_of("ink")->id == "mine");
    o.save();
    CHECK(read(temp / "library.json.kept") == newer);
    CHECK(read(temp / "new-thing.firebrush") == "something of tomorrow");
}

TEST_CASE("an id that is no name for a file is dropped, and nothing outside of the folder is touched") {
    const Folder temp;
    const std::string folder = temp / "brushes";
    fs::create_directory(folder);
    write(temp / "outside.firebrush", brush_file("Outside"));
    write(folder + "/library.json", std::string(R"({"brushfire": 1, "sets": [{"id": "../x", "name": "Bad", "brushes": ["ink"]},
        {"id": "mine", "name": "Mine", "brushes": ["../outside", "/etc/passwd", "INK", "", "ink"]}],
        "pins": ["../outside", "ink"], "removed": ["../outside"], "sliders": {"../outside": {"size": 5}, "ink": {"size": 1e99, "flow": "x"}}})"));
    Opened o(folder);
    CHECK(!o.library.set("../x"));
    CHECK(o.library.set("mine")->brushes == std::vector<std::string>{"ink"});
    CHECK(o.library.pins() == std::vector<std::string>{"ink"});
    CHECK(o.library.find("ink")->brush.size == 500);
    CHECK(o.library.find("ink")->brush.flow == 1);
    CHECK(!o.library.find("../outside"));
    o.save();
    CHECK(fs::exists(temp / "outside.firebrush"));
}

TEST_CASE("a link in the folder is not followed to write or take away") {
    const Folder temp;
    const std::string folder = temp / "brushes";
    fs::create_directory(folder);
    write(temp / "outside.firebrush", brush_file("Outside"));
    fs::create_symlink(temp / "outside.firebrush", folder + "/linked.firebrush");
    Opened o(folder);
    o.library.change("linked", named("Changed"));
    o.save();
    CHECK(files::unpack_brushes(files::read_file(temp / "outside.firebrush")).brushes[0].recipe.name == "Outside");
    o.library.remove("linked");
    o.save();
    CHECK(fs::exists(temp / "outside.firebrush"));
}

TEST_CASE("when a brush cannot be written, that is said and what was there stays") {
    const Folder temp;
    Opened o(temp.path);
    const std::string id = o.library.add(named("Mine"), "basics");
    o.save();
    const std::string list = read(temp / "library.json"), file = read(temp / (id + ".firebrush"));
    const std::string other = o.library.add(named("Other"), "basics");
    fs::create_directory(temp / (other + ".firebrush"));  // in the way
    CHECK_THROWS_AS(o.save(), files::BadFile);
    CHECK(read(temp / "library.json") == list);
    CHECK(read(temp / (id + ".firebrush")) == file);
}

// Tests may run as root, who may write anywhere. A limit on the size of files stands for a full disk.
TEST_CASE("a full disk leaves what was there") {
    const Folder temp;
    Opened o(temp.path);
    const std::string id = o.library.add(named("Mine"), "basics");
    o.save();
    const std::vector<std::string> names = files_in(temp.path);
    const std::string list = read(temp / "library.json"), file = read(temp / (id + ".firebrush"));
    Recipe r = named("Mine");
    r.tip = dots(200, 200, "Noise");
    o.library.change(id, r);
    const pid_t child = ::fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        std::signal(SIGXFSZ, SIG_IGN);
        const rlimit small{100, 100};
        ::setrlimit(RLIMIT_FSIZE, &small);
        try { o.save(); } catch (const files::BadFile&) { ::_exit(0); }
        ::_exit(1);
    }
    int status = -1;
    REQUIRE(::waitpid(child, &status, 0) == child);
    CHECK(status == 0);
    CHECK(files_in(temp.path) == names);
    CHECK(read(temp / "library.json") == list);
    CHECK(read(temp / (id + ".firebrush")) == file);
    // With room again, it goes through.
    o.save();
    CHECK(Opened(temp.path).library.find(id)->brush.make->tip);
}

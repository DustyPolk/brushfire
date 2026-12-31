// The folder of the user's brushes: that the library comes back as it was, and that nothing gets lost, whatever several
// windows of the app do with it.
#include "files/shelf.hpp"

#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>
#include <fstream>
#include <map>
#include <random>
#include <set>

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
    void save() { CHECK(shelf.save(library).empty()); }
    // Takes over what others have done, as the app does when it has nothing of its own to save.
    void renew() {
        if (auto other = shelf.renewed()) library = std::move(*other);
    }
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
size_t count_of(const Library& l, const std::string& name) {
    const std::vector<Entry> all = l.kept().entries;
    return size_t(std::count_if(all.begin(), all.end(), [&](const Entry& e) { return e.brush.make->name == name; }));
}
bool is_pinned(const Library& l, const std::string& id) { return std::count(l.pins().begin(), l.pins().end(), id) > 0; }
std::string set_name(const Library& l, const std::string& id) { return l.set_of(id) ? l.set_of(id)->name : "(none)"; }

// While it lives, nobody can read what is at this path, not even root.
class Barred {
public:
    explicit Barred(const std::string& path) : path_(path) {
        fs::rename(path_, aside());
        fs::create_symlink(path_, path_);
    }
    ~Barred() {
        fs::remove(path_);
        fs::rename(aside(), path_);
    }

private:
    std::string aside() const { return path_ + ".aside"; }
    std::string path_;
};

// While it lives, no file can be written that is longer than a few letters. Tests may run as root, who may write anywhere and
// into the last bit of a disk, so this stands for a full one.
class FullDisk {
public:
    FullDisk() {
        std::signal(SIGXFSZ, SIG_IGN);
        ::getrlimit(RLIMIT_FSIZE, &was_);
        const rlimit small{100, was_.rlim_max};
        ::setrlimit(RLIMIT_FSIZE, &small);
    }
    ~FullDisk() { ::setrlimit(RLIMIT_FSIZE, &was_); }

private:
    rlimit was_{};
};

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
    CHECK(second.faults[0] == "Could not open " + id + ".firebrush: it is neither a brush file nor a PNG, JPEG, WebP, BMP, or GIF picture");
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

TEST_CASE("what is made in two windows is all there, whichever of them saves last") {
    const Folder temp;
    Opened one(temp.path), two(temp.path);
    const std::string comic = one.library.add_set("For the comic", 0), mine = one.library.add(named("From one"), comic);
    one.library.pin(mine, true);
    one.library.sliders(mine)->size = 64;
    one.library.sliders("ink")->size = 33;
    one.library.rename_set("basics", "Everyday");
    one.library.move("marker", comic, 0);
    // The other one is still as it was at the start.
    const std::string theirs = two.library.add(named("From two"), two.library.add_set("Portraits"));
    two.library.pin("ink", false);
    two.library.sliders("ink")->opacity = 0.5f;
    two.library.remove("pencil");
    one.save();
    two.save();
    const auto check = [&](const Library& l) {
        CHECK(l.sets().front().name == "For the comic");
        CHECK(l.set(comic)->brushes == std::vector<std::string>{"marker", mine});
        CHECK(l.set("basics")->name == "Everyday");
        CHECK(set_name(l, theirs) == "Portraits");
        CHECK(is_pinned(l, mine));
        CHECK_FALSE(is_pinned(l, "ink"));
        CHECK(l.find(mine)->brush.size == 64);
        CHECK(l.find("ink")->brush.size == 33);
        CHECK(l.find("ink")->brush.opacity == 0.5f);
        CHECK_FALSE(l.find("pencil"));
    };
    check(Opened(temp.path).library);
    one.renew();
    check(one.library);
    two.renew();
    check(two.library);
    // What was removed in one of them is gone for both.
    one.library.remove(theirs);
    one.save();
    two.library.sliders("ink")->size = 20;
    two.save();
    CHECK_FALSE(Opened(temp.path).library.find(theirs));
}

TEST_CASE("when two windows change the same brush, there are both in the end") {
    const Folder temp;
    Opened first(temp.path);
    const std::string mine = first.library.add(named("Mine"), "basics");
    first.save();
    Opened one(temp.path), two(temp.path);
    for (const std::string& id : {mine, std::string("ink")}) {
        one.library.change(id, named("One's " + id));
        two.library.change(id, named("Two's " + id));
    }
    one.save();
    two.save();
    two.renew();
    for (const Library& l : {two.library, Opened(temp.path).library})
        for (const std::string& id : {mine, std::string("ink")}) {
            CHECK(name_of(l, id) == "Two's " + id);
            CHECK(name_of(l, id + "-kept") == "One's " + id);
            CHECK(set_name(l, id + "-kept") == "Found");
        }
}

TEST_CASE("a brush that is reset in one window and changed in the other one is there both ways") {
    const Folder temp;
    Opened first(temp.path);
    const auto change = [](Library& l, float gap) {
        Recipe r = *l.find("ink")->brush.make;
        r.spacing = gap;
        l.change("ink", r);
    };
    change(first.library, 0.2f);
    first.save();
    Opened a(temp.path), b(temp.path);
    change(a.library, 0.6f);
    a.save();
    b.library.change("ink", *b.library.find("ink")->origin);
    b.save();
    for (Opened* o : {&a, &b}) o->renew();
    for (const Library& l : {a.library, b.library, Opened(temp.path).library}) {
        CHECK((*l.find("ink")->brush.make == *l.find("ink")->origin));
        const paint::Set* found = l.set("found");
        REQUIRE(found);
        REQUIRE(found->brushes.size() == 1);
        CHECK(l.find(found->brushes[0])->brush.make->spacing == 0.6f);
    }
}

TEST_CASE("a brush that is removed in one window and changed in the other one stays") {
    for (const bool changed_first : {true, false}) {
        CAPTURE(changed_first);
        const Folder temp;
        Opened first(temp.path);
        const std::string set = first.library.add_set("Mine"), id = first.library.add(named("Old"), set);
        first.save();
        Opened one(temp.path), two(temp.path);
        one.library.change(id, named("New"));
        two.library.remove_set(set);
        if (changed_first) one.save();
        two.save();
        one.save();
        const Library after = Opened(temp.path).library;
        CHECK(name_of(after, id) == "New");
        CHECK(set_name(after, id) == "Found");
    }
}

TEST_CASE("a window that has not taken over what another one did loses none of it when it saves again") {
    const Folder temp;
    Opened one(temp.path), two(temp.path);
    const std::string theirs = two.library.add(named("Theirs"), two.library.add_set("Portraits"));
    two.save();
    for (int i = 0; i < 3; i++) {
        one.library.sliders("ink")->size = float(20 + i);
        one.save();
        CHECK(set_name(Opened(temp.path).library, theirs) == "Portraits");
    }
    CHECK_FALSE(one.library.find(theirs));
    one.renew();
    CHECK(set_name(one.library, theirs) == "Portraits");
    CHECK(one.library.find("ink")->brush.size == 22);
}

// Everything that people do with brushes, at random, in two windows that save whenever they like, also on a full disk, and that
// sometimes take over what the other one did. Each thing that is made has a mark of its own.
TEST_CASE("whatever two windows do and whichever saves first, in the end there is all that was made, but for what was removed") {
    std::mt19937 random(11);
    const auto some = [&](const auto& list) { return list[random() % list.size()]; };
    for (int round = 0; round < 60; round++) {
        CAPTURE(round);
        const Folder temp;
        Opened windows[] = {Opened(temp.path), Opened(temp.path)};
        bool saved[] = {true, true};
        std::set<std::string> brushes, sets, pins, gone_sets;  // brushes by their note, which is new after each change
        std::map<std::string, std::string> place;              // the set of a brush that nobody has moved since
        for (int step = 0; step < 40; step++) {
            const size_t w = random() % 2;
            Library& l = windows[w].library;
            const std::string mark = "mark " + std::to_string(step), set = some(l.sets()).id;
            Recipe r = named("Brush " + std::to_string(step));
            r.note = mark;
            const Library::Kept all = l.kept();
            const Entry& e = some(all.entries);
            const std::string id = e.id, note = e.brush.make->note, name = e.brush.make->name;
            const size_t what = random() % 9;
            saved[w] = what >= 7 && saved[w];
            if (what <= 1) {
                place[l.add(r, set)] = set;
                brushes.insert(mark);
            } else if (what == 2) {
                r.name = name;
                l.change(id, r);
                brushes.erase(note);
                brushes.insert(mark);
            } else if (what == 3 && l.remove(id)) {
                brushes.erase(note);
                pins.erase(id);
            } else if (what == 4) {
                sets.insert(l.add_set(mark, random() % 4));
            } else if (what == 5) {
                const paint::Set was = *l.set(set);
                if (!l.remove_set(set)) continue;
                gone_sets.insert(set);
                for (const Entry& one : all.entries)
                    if (std::count(was.brushes.begin(), was.brushes.end(), one.id)) brushes.erase(one.brush.make->note), pins.erase(one.id);
            } else if (what == 6 && place.contains(id) && pins.size() < 3) {
                l.pin(id, true);
                pins.insert(id);
            } else if (what == 7 && random() % 3 == 0) {
                const FullDisk full;
                try { saved[w] = windows[w].shelf.save(l).empty(); } catch (const files::BadFile&) { saved[w] = false; }
            } else if (what == 7) {
                windows[w].save();
                saved[w] = true;
            } else if (what == 8 && saved[w]) {
                windows[w].renew();
            }
        }
        const size_t first = random() % 2;
        windows[first].save();
        windows[1 - first].save();

        const Opened last(temp.path);
        CHECK(last.loaded.faults.empty());
        for (const Entry& e : last.loaded.library.kept().entries) {
            const std::string& note = e.brush.make->note;
            // The copy of a brush that both had changed may be made before one of them removes it.
            if (!e.id.ends_with("-kept") && note.starts_with("mark ")) CHECK(brushes.contains(note));
            brushes.erase(note);
        }
        CHECK(brushes == std::set<std::string>{});
        for (const std::string& id : sets) CHECK((last.loaded.library.set(id) != nullptr) == !gone_sets.contains(id));
        for (const std::string& id : pins)
            if (last.loaded.library.find(id)) CHECK(is_pinned(last.loaded.library, id));
        for (const auto& [id, set] : place)
            if (last.loaded.library.find(id) && !gone_sets.contains(set)) CHECK(last.loaded.library.set_of(id)->id == set);
    }
}

// The same in processes of their own, which save at the same time. Each one is `f` with its number.
template <class F> void at_once(int n, F f) {
    std::vector<pid_t> all;
    for (int i = 0; i < n; i++) {
        const pid_t child = ::fork();
        REQUIRE(child >= 0);
        if (child == 0) {
            f(i);
            ::_exit(0);
        }
        all.push_back(child);
    }
    for (const pid_t child : all) {
        int status = -1;
        REQUIRE(::waitpid(child, &status, 0) == child);
        CHECK(status == 0);
    }
}

TEST_CASE("several windows that save at the same time lose nothing of each other") {
    const Folder temp;
    at_once(4, [&](int i) {
        Opened o(temp.path);
        const std::string name = std::to_string(i), set = o.library.add_set("Set " + name);
        for (int k = 0; k < 10; k++) {
            o.library.add(named(name + "." + std::to_string(k)), set);
            o.save();
        }
    });
    const Opened last(temp.path);
    CHECK(last.loaded.faults.empty());
    const std::vector<paint::Set>& sets = last.loaded.library.sets();
    for (int i = 0; i < 4; i++) {
        const auto set = std::find_if(sets.begin(), sets.end(), [&](const paint::Set& s) { return s.name == "Set " + std::to_string(i); });
        REQUIRE(set != sets.end());
        CHECK(set->brushes.size() == 10);
    }
}

TEST_CASE("an app that is killed while it saves leaves a folder that opens, with all that was saved before") {
    const Folder temp;
    Opened first(temp.path);
    const std::string mine = first.library.add(named("Mine"), first.library.add_set("My set", 0));
    first.library.pin(mine, true);
    first.save();
    std::mt19937 random(3);
    for (int i = 0; i < 25; i++) {
        const pid_t child = ::fork();
        REQUIRE(child >= 0);
        if (child == 0) {
            Opened o(temp.path);
            for (int k = 0;; k++) {
                Recipe r = named("Mine");
                r.note = std::to_string(k);
                o.library.change(mine, r);
                o.library.remove(o.library.add(r, "basics"));
                o.library.add(r, o.library.add_set("Another", 1));
                if (k > 5) o.library.remove_set(o.library.sets()[1].id);
                o.shelf.save(o.library);
            }
        }
        ::usleep(unsigned(random() % 30'000));
        ::kill(child, SIGKILL);
        REQUIRE(::waitpid(child, nullptr, 0) == child);
        const Opened o(temp.path);
        CHECK(o.loaded.faults.empty());
        CHECK(name_of(o.loaded.library, mine) == "Mine");
        CHECK(set_name(o.loaded.library, mine) == "My set");
        CHECK(is_pinned(o.loaded.library, mine));
    }
}

TEST_CASE("a brush that cannot be read for a while keeps its set, its pin and its sliders") {
    const Folder temp;
    Opened first(temp.path);
    const std::string mine = first.library.add(named("Mine"), first.library.add_set("My set", 0));
    first.library.pin(mine, true);
    first.library.move_pin(mine, 0);
    first.library.sliders(mine)->size = 64;
    first.save();
    {
        const Barred barred(temp / (mine + ".firebrush"));
        Opened second(temp.path);
        CHECK(second.faults.size() == 1);
        CHECK_FALSE(second.library.find(mine));
        second.library.add(named("Other"), "basics");
        second.library.sliders("ink")->size = 20;
        second.save();
    }
    const Library after = Opened(temp.path).library;
    CHECK(name_of(after, mine) == "Mine");
    CHECK(set_name(after, mine) == "My set");
    CHECK(after.pins().front() == mine);
    CHECK(after.find(mine)->brush.size == 64);
    CHECK(count_of(after, "Other") == 1);
}

TEST_CASE("a list that cannot be read for a while is not written over, and what was made meanwhile comes to it") {
    const Folder temp;
    Opened first(temp.path);
    const std::string mine = first.library.add(named("Mine"), first.library.add_set("My set", 0));
    first.save();
    auto barred = std::make_unique<Barred>(temp / "library.json");
    Opened second(temp.path);
    CHECK(second.faults.size() == 1);
    const std::string theirs = second.library.add(named("Theirs"), second.library.add_set("Their set", 0));
    CHECK_THROWS_AS(second.shelf.save(second.library), files::BadFile);
    CHECK_THROWS_AS(second.shelf.save(second.library), files::BadFile);
    barred.reset();
    second.save();
    second.renew();
    for (const Library& l : {second.library, Opened(temp.path).library}) {
        CHECK(set_name(l, mine) == "My set");
        CHECK(set_name(l, theirs) == "Their set");
        CHECK_FALSE(l.set("found"));
    }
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

TEST_CASE("a set Found that got another name stays when it is empty") {
    const Folder temp;
    write(temp / "ink-wash.firebrush", brush_file("Wash"));
    Opened first(temp.path);
    first.library.rename_set("found", "My inks");
    first.library.move("ink-wash", "basics", 0);
    first.save();
    const std::string mine = first.library.add(named("Mine"), "found");
    first.save();
    const Library after = Opened(temp.path).library;
    CHECK(set_name(after, mine) == "My inks");
    CHECK(set_name(after, "ink-wash") == set_name(after, "ink"));
}

TEST_CASE("two windows that each find another file in the folder take in all of the brushes, and each of them once") {
    const Folder temp;
    Opened(temp.path).save();
    const auto pack = [&](const char* file, const char* one, const char* two) {
        write(temp / file, files::pack_brushes({file, {{named(one), {}}, {named(two), {}}}, {}}));
    };
    pack("y.firebrush", "One", "Two");
    Opened a(temp.path);
    pack("x.firebrush", "Three", "Four");
    Opened b(temp.path);
    for (Opened* o : {&a, &b, &a, &b}) o->save(), o->renew();
    for (const Library& l : {a.library, b.library, Opened(temp.path).library})
        for (const char* name : {"One", "Two", "Three", "Four"}) CHECK(count_of(l, name) == 1);
}

TEST_CASE("a file that was not put away because the app was killed gives its brushes only once") {
    const Folder temp;
    write(temp / "x.firebrush", files::pack_brushes({"Theirs", {{named("One"), {}}}, {}}));
    Opened first(temp.path);
    first.save();
    fs::rename(temp / "taken/x.firebrush", temp / "x.firebrush");
    Opened second(temp.path);
    CHECK(count_of(second.library, "One") == 1);
    second.save();
    CHECK(count_of(Opened(temp.path).library, "One") == 1);
    CHECK(fs::exists(temp / "taken/x.firebrush"));
}

TEST_CASE("what an app that was killed had not written to its end is taken away some time later") {
    const Folder temp;
    write(temp / ".brushfire-7-1", std::string("half of a brush"));
    write(temp / ".brushfire-8-1", std::string("another window writes this right now"));
    fs::last_write_time(temp / ".brushfire-7-1", fs::file_time_type::clock::now() - std::chrono::hours(2));
    Opened o(temp.path);
    CHECK(files_in(temp.path) == std::vector<std::string>{".brushfire-8-1"});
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

TEST_CASE("a brush that cannot be written is told about, and all the others are saved") {
    const Folder temp;
    Opened o(temp.path);
    const std::string set = o.library.add_set("My set", 0), bad = o.library.add(named("Bad"), set);
    fs::create_directory(temp / (bad + ".firebrush"));  // in the way
    Recipe r = named("Good");
    r.tip = dots(50, 50, "Noise");
    const std::string good = o.library.add(r, set);
    o.library.sliders("ink")->size = 33;
    const std::vector<std::string> faults = o.shelf.save(o.library);
    REQUIRE(faults.size() == 1);
    CHECK(faults[0].starts_with("“Bad”: "));
    Opened second(temp.path);
    CHECK(set_name(second.library, good) == "My set");
    CHECK(second.library.find("ink")->brush.size == 33);
    // It is tried again, and then it is where it was.
    fs::remove(temp / (bad + ".firebrush"));
    o.save();
    check_same(Opened(temp.path).library, o.library);
}

TEST_CASE("a brush that could not be written is not lost when another window saves before it is tried again") {
    const Folder temp;
    Opened first(temp.path);
    const std::string old = first.library.add(named("Old"), "basics");
    first.save();
    Opened one(temp.path), two(temp.path);
    const std::string fresh = one.library.add(named("New"), one.library.add_set("My set"));
    fs::create_directory(temp / (fresh + ".firebrush"));  // in the way
    CHECK(one.shelf.save(one.library).size() == 1);
    fs::remove(temp / (fresh + ".firebrush"));
    one.library.change(old, named("Changed"));
    {
        const FullDisk full;
        CHECK(one.shelf.save(one.library).size() == 2);
    }
    two.library.sliders("ink")->size = 33;
    two.save();
    one.save();
    const Library after = Opened(temp.path).library;
    CHECK(name_of(after, old) == "Changed");
    CHECK(name_of(after, fresh) == "New");
    CHECK(set_name(after, fresh) == "My set");
    CHECK(after.find("ink")->brush.size == 33);
}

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
    {
        const FullDisk full;
        CHECK(o.shelf.save(o.library).size() == 1);
        o.library.pin(id, true);
        CHECK_THROWS_AS(o.shelf.save(o.library), files::BadFile);
    }
    CHECK(files_in(temp.path) == names);
    CHECK(read(temp / "library.json") == list);
    CHECK(read(temp / (id + ".firebrush")) == file);
    // With room again, it goes through.
    o.save();
    CHECK(Opened(temp.path).library.find(id)->brush.make->tip);
}

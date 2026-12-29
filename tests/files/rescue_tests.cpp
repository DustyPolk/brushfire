// Whether a drawing that is not saved can be brought back after its app is gone, and only then.
#include "files/rescue.hpp"

#include <fcntl.h>
#include <sys/stat.h>

#include <fstream>
#include <random>

#include "doctest.h"
#include "samples.hpp"

using namespace samples;
using files::Bytes, files::Found, files::Rescue;

namespace {

constexpr uint64_t SECOND = 1'000'000'000;
constexpr Camera VIEW{.x = 12, .y = -7.5, .zoom = 0.5};

void check_same(const Drawing& a, const Drawing& b) { CHECK((files::pack(a, VIEW) == files::pack(b, VIEW))); }

void dot(Drawing& d, double x, double y) { line(d, INK, 0x0000ff, {x, y}, {x + 4, y}); }

Drawing dotted(double x, double y) {
    Drawing d;
    dot(d, x, y);
    return d;
}

bool there(const std::string& path) { return std::filesystem::exists(path); }

void write(const std::string& path, const std::string& text) { std::ofstream(path) << text; }

void set_age(const std::string& path, int64_t seconds) {
    const timespec times[2] = {{0, UTIME_OMIT}, {seconds, 0}};
    REQUIRE(::utimensat(AT_FDCWD, path.c_str(), times, 0) == 0);
}

// Does all there is to do for a copy at that time, and says how many jobs that took.
int copy(Rescue& r, const Drawing& d, uint64_t no, const std::string& path, uint64_t now_ns) {
    int n = 0;
    while (auto j = r.next_job(d, no, VIEW, path, now_ns)) {
        CHECK(j->tiles() <= 16);
        j->run();
        CHECK(!r.take(std::move(*j)));
        n++;
    }
    return n;
}

// A folder with a place for copies, one for drawings, and processes of its own.
struct World {
    Folder folder;
    std::string proc = folder / "proc", home = folder / "home", state = folder / "state";
    World() { std::filesystem::create_directory(home); }

    // Makes it look as if there was a process with this number that began at this time.
    void begin(int pid, int at) const {
        const std::string p = std::to_string(pid), own = proc + "/" + p;
        std::filesystem::create_directories(own);
        write(own + "/stat", p + " (a) (b c) S 1 1 1 0 -1 4194304 81 0 0 0 0 0 0 0 20 0 1 0 " + std::to_string(at) + " 4022272 610\n");
    }
    void end(int pid) const { std::filesystem::remove(proc + "/" + std::to_string(pid) + "/stat"); }
    Rescue rescue(int pid) const { return Rescue(state, pid, proc); }
    // Leaves a copy behind, as an app would that began at that time.
    void leave(int pid, const Drawing& d, const std::string& path, int64_t age) const {
        begin(pid, 1);
        Rescue r = rescue(pid);
        REQUIRE(copy(r, d, 0, path, 0) == 1);
        end(pid);
        set_age(state + "/" + std::to_string(pid) + "-1.brushfire", age);
    }
    size_t count() const { return size_t(std::distance(std::filesystem::directory_iterator(state), {})); }
};

}  // namespace

TEST_CASE("a copy is what a saved file would be, and knows where the drawing belongs") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    const Drawing d = sample();
    const std::string path = w.home + "/cat.brushfire";
    CHECK(copy(r, d, 0, path, 0) == 1);
    const Bytes whole = files::pack(d, VIEW), made = files::read_file(w.state + "/7-100.brushfire");
    REQUIRE(made.size() == whole.size() + path.size() + 4);
    CHECK(std::equal(whole.begin(), whole.end(), made.begin()));
    CHECK(std::string(made.begin() + std::ptrdiff_t(whole.size()), made.end() - 4) == path);
    // So it can be opened by hand as well.
    check_same(d, files::open(w.state + "/7-100.brushfire").drawing);
    CHECK(w.count() == 1);
    // And nobody else can read it.
    struct stat s;
    REQUIRE(::stat((w.state + "/7-100.brushfire").c_str(), &s) == 0);
    CHECK((s.st_mode & 0777) == 0600);
}

TEST_CASE("a file that is made from what is packed for the copy already is the same") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    Drawing d = sample();
    auto check = [&](uint64_t no) { CHECK((files::pack(d, VIEW, r.packed(no)) == files::pack(d, VIEW))); };
    check(0);
    copy(r, d, 0, "", 0);
    check(0);
    dot(d, -100, -100);
    check(0);
    d.undo();
    check(0);
    dot(d, -100, -90);
    check(0);
    d.delete_layer(d.layers()[1].id);
    check(0);
    d.undo();
    d.choose(d.layers()[1].id);
    d.merge_down();
    check(0);
    d.undo();
    check(0);
    copy(r, d, 0, "", 20 * SECOND);
    check(0);
    d = dotted(1, 1);
    check(1);
}

TEST_CASE("whatever is done to a drawing, a file from what was packed before is the same as a new one") {
    for (unsigned seed = 0; seed < 3; seed++) {
        std::mt19937 dice(seed);
        auto any = [&](size_t n) { return size_t(dice() % n); };
        auto place = [&] { return double(any(700)) - 350; };
        Drawing d;
        files::Store store;
        for (int i = 0; i < 300; i++) {
            const double x = place(), y = place();
            switch (any(12)) {
            case 0: case 1: case 2: line(d, any(2) ? INK : PENCIL, uint32_t(any(1 << 24)), {x, y}, {x + 90, y - 60}); break;
            case 3: case 4: case 5: d.undo(); break;
            case 6: d.redo(); break;
            case 7: if (d.layers().size() < 5) d.add_layer(); break;
            case 8: d.delete_layer(d.layers()[any(d.layers().size())].id); break;
            case 9: if (d.can_merge()) d.merge_down(); break;
            case 10: d.choose(d.layers()[any(d.layers().size())].id); break;
            case 11:
                if (d.take_up() == Picked::Done) {
                    d.pull({GripKind::Whole}, {0, 0}, {x, y}, false);
                    d.lift();
                }
                d.settle();
                break;
            }
            if (any(3) == 0) REQUIRE((files::pack(d, VIEW, store) == files::pack(d, VIEW)));
        }
    }
}

TEST_CASE("a copy that is still being made when another drawing is shown and saved does not get into that") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    const Drawing one = dotted(100, 100), two = dotted(100, 150);  // each on the same tile, in its first state
    auto j = r.next_job(one, 1, VIEW, "", 0);
    REQUIRE(j);
    CHECK((files::pack(two, VIEW, r.packed(2)) == files::pack(two, VIEW)));
    j->run();
    CHECK(!r.take(std::move(*j)));
    CHECK((files::pack(two, VIEW, r.packed(2)) == files::pack(two, VIEW)));
    copy(r, two, 2, "", 20 * SECOND);
    check_same(two, files::open(w.state + "/7-100.brushfire").drawing);
}

TEST_CASE("a big drawing is handed over bit by bit, and then only what changed") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    const std::string own = w.state + "/7-100.brushfire";
    Drawing d;
    for (int i = 0; i < 40; i++) dot(d, 100 + 256.0 * i, 100);
    CHECK(copy(r, d, 0, "", 0) == 3);
    d.add_layer();
    dot(d, 100, 100);
    auto j = r.next_job(d, 0, VIEW, "", 20 * SECOND);
    REQUIRE(j);
    CHECK(j->tiles() == 1);
    j->run();
    CHECK(!r.take(std::move(*j)));
    check_same(d, files::open(own).drawing);
    // What was undone is not kept any longer.
    for (int i = 0; i < 12; i++) d.undo();
    CHECK(r.store().tiles.size() == 41);
    CHECK(copy(r, d, 0, "", 40 * SECOND) == 1);
    CHECK(r.store().tiles.size() == 30);
    check_same(d, files::open(own).drawing);
    // Another drawing begins from nothing, though its tiles have the same places.
    const Drawing other = dotted(100, 100);
    CHECK(copy(r, other, 1, "", 60 * SECOND) == 1);
    check_same(other, files::open(own).drawing);
}

TEST_CASE("copies are made only when something is new, and not too often") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    Drawing d = dotted(100, 100);
    // The first one is made at once.
    CHECK(r.due(d, 0, VIEW) == 0);
    CHECK(copy(r, d, 0, "", 5 * SECOND) == 1);
    CHECK(!r.due(d, 0, VIEW));
    CHECK(copy(r, d, 0, "", 90 * SECOND) == 0);
    dot(d, 300, 300);
    CHECK(r.due(d, 0, VIEW) == 15 * SECOND);
    CHECK(copy(r, d, 0, "", 14 * SECOND) == 0);
    CHECK(copy(r, d, 0, "", 16 * SECOND) == 1);
    // What does not change the pixels counts too.
    d.toggle_layer(d.layer().id);
    CHECK(r.due(d, 0, VIEW));
    CHECK(r.due(d, 0, Camera{}));
    // A slider that moves on is still the same step for undoing, but not the same drawing.
    for (float opacity : {0.75f, 0.5f, 0.25f}) {
        d.fade_layer(opacity);
        r.hurry();
        CHECK(copy(r, d, 0, "", 16 * SECOND) == 1);
        CHECK(files::open(w.state + "/7-100.brushfire").drawing.layer().opacity == opacity);
    }
    d.undo();
    CHECK(r.due(d, 0, VIEW));
    CHECK(d.layer().opacity == 1);
    // The app ends, so there is no time to wait.
    r.hurry();
    CHECK(copy(r, d, 0, "", 17 * SECOND) == 1);
}

TEST_CASE("a big copy is not made again right away") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    // Noise, which does not get smaller when it is packed: 12 MB of it in 48 tiles.
    std::vector<Layer> layers(1);
    uint32_t x = 1;
    for (int32_t k = 0; k < 48; k++) {
        Pixels p(AREA);
        for (uint32_t& pixel : p) x = x * 1664525 + 1013904223, pixel = 0xff000000 | (x >> 8);
        layers[0].sheet.exchange({k, 0}, std::move(p));
    }
    Drawing d(std::move(layers));
    CHECK(copy(r, d, 0, "", 100 * SECOND) == 3);
    const uint64_t size = std::filesystem::file_size(w.state + "/7-100.brushfire");
    CHECK(size > 10'000'000);
    dot(d, 500, 500);
    // A microsecond for each byte.
    CHECK(r.due(d, 0, VIEW) == 100 * SECOND + size * 1000);
}

TEST_CASE("a copy goes when nobody needs it") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    const std::string own = w.state + "/7-100.brushfire";
    r.forget();
    Drawing d = dotted(100, 100);
    CHECK(copy(r, d, 0, "", 0) == 1);
    CHECK(there(own));
    r.forget();
    CHECK(!there(own));
    // It is made again when there is something new.
    dot(d, 300, 300);
    CHECK(copy(r, d, 0, "", 20 * SECOND) == 1);
    CHECK(there(own));
}

TEST_CASE("a drawing is brought back only when its app is gone") {
    World w;
    w.begin(7, 100);
    w.begin(8, 200);
    Rescue r = w.rescue(7);
    const Drawing d = sample();
    CHECK(copy(r, d, 0, "", 0) == 1);
    const Rescue next = w.rescue(8);
    CHECK(!next.find(""));
    w.end(7);
    const auto f = next.find("");
    REQUIRE(f);
    check_same(d, f->drawing);
    CHECK((f->camera == VIEW));
    CHECK(f->path == "");
    CHECK(f->copy == w.state + "/7-100.8-200.brushfire");
    // It belongs to that app now, so two that are started at once do not both show it.
    w.begin(9, 300);
    CHECK(!w.rescue(9).find(""));
    CHECK(!next.find(""));
    // Another program has the same number as an app that is gone.
    w.leave(5, d, "", 0);
    w.begin(5, 300);
    CHECK(next.find(""));
}

TEST_CASE("no app tries a drawing again that another one ended over") {
    World w;
    w.begin(8, 1);
    w.begin(9, 1);
    const Drawing d = sample();
    const std::string cat = w.home + "/cat.brushfire", left = w.state + "/4-1.8-1.brushfire";
    w.leave(4, d, cat, 1000);
    CHECK(w.rescue(8).find(""));
    w.end(8);
    const Rescue r = w.rescue(9);
    for (const std::string& path : {std::string(), cat}) CHECK(fault([&] { r.find(path); }) == "the last try failed. It is still in " + w.state);
    CHECK(!r.find(w.home + "/dog.brushfire"));
    CHECK(there(left));
    // The others still come back.
    w.leave(5, dotted(1, 1), "", 500);
    CHECK(r.find(""));
    // And so does this one, if somebody wants it to.
    const auto f = r.find(files::real_path(left));
    REQUIRE(f);
    check_same(d, f->drawing);
    CHECK(f->path == cat);
    CHECK(f->copy == w.state + "/4-1.8-1.9-1.brushfire");
}

TEST_CASE("files of other names in the folder are not copies") {
    World w;
    w.begin(9, 1);
    std::filesystem::create_directory(w.state);
    const Rescue r = w.rescue(9);
    for (const char* name : {"cat", "my-cat", "7", "7-", "7-1-2", "7-1.cat", ".7-1"}) {
        const std::string file = w.state + "/" + name + ".brushfire";
        files::save(dotted(1, 1), VIEW, file);
        CHECK(!r.find(""));
        CHECK(!r.find(files::real_path(file)));
        CHECK(there(file));
    }
}

TEST_CASE("half a copy goes when the app that wrote it is gone") {
    const World w;
    w.begin(7, 1);
    w.begin(8, 1);
    std::filesystem::create_directory(w.state);
    const auto half = [&](int pid) { return w.state + "/.brushfire-" + std::to_string(pid) + "-0"; };
    for (int pid : {7, 8, 9}) write(half(pid), "BRUS");
    write(w.state + "/.brushfire-mine", "");
    CHECK(!w.rescue(7).find(""));
    CHECK(there(half(7)));
    CHECK(there(half(8)));
    CHECK(!there(half(9)));  // there is no such process
    CHECK(there(w.state + "/.brushfire-mine"));
}

TEST_CASE("a clock that is centuries ahead does no harm") {
    const World w;
    w.leave(5, dotted(0, 0), "", 10'413'810'000);
    w.leave(6, dotted(300, 0), "", 1'000'000'000);
    w.begin(7, 1);
    auto found = w.rescue(7).find("");
    REQUIRE(found);
    check_same(found->drawing, dotted(0, 0));
}

TEST_CASE("the copy that a drawing came from stays until there is a new one") {
    World w;
    std::filesystem::create_directory(w.state);
    w.begin(8, 200);
    const std::string own = w.state + "/8-200.brushfire", fifth = w.state + "/5-1.brushfire", sixth = w.state + "/6-1.brushfire";
    const Drawing d = dotted(100, 100);
    files::save(d, VIEW, w.state + "/7-100.brushfire");
    Rescue r = w.rescue(8);
    const auto f = r.find("");
    REQUIRE(f);
    r.brought_back(f->copy, 3);
    // A copy of the drawing before it was still being made.
    CHECK(copy(r, dotted(9, 9), 2, "", 0) == 1);
    CHECK(there(f->copy));
    CHECK(there(own));
    r.hurry();
    CHECK(copy(r, f->drawing, 3, "", 0) == 1);
    CHECK(w.count() == 1);
    CHECK(there(own));
    check_same(d, files::open(own).drawing);
    // The drawing is given up for another one, and that is given up too before there is a copy of it.
    files::save(d, VIEW, fifth);
    files::save(d, VIEW, sixth);
    r.brought_back(fifth, 4);
    CHECK(!there(own));
    CHECK(there(fifth));
    r.brought_back(sixth, 5);
    CHECK(!there(fifth));
    CHECK(there(sixth));
    r.forget();
    CHECK(w.count() == 0);
}

TEST_CASE("the latest drawing comes back first, and the one of a file when that is opened") {
    World w;
    w.begin(9, 1);
    const Rescue r = w.rescue(9);
    w.leave(3, dotted(100, 100), "", 1000);
    w.leave(4, dotted(200, 100), w.home + "/cat.brushfire", 3000);
    w.leave(5, dotted(300, 100), w.home + "/dog.brushfire", 2000);
    const auto any = r.find(""), dog = r.find(w.home + "/dog.brushfire");
    REQUIRE(any);
    REQUIRE(dog);
    CHECK(any->path == w.home + "/cat.brushfire");
    CHECK(any->copy == w.state + "/4-1.9-1.brushfire");
    CHECK(dog->path == w.home + "/dog.brushfire");
    CHECK((dog->drawing.pixel(300, 100) >> 24) == 255);
    CHECK(!r.find(w.home + "/cow.brushfire"));
}

TEST_CASE("a file that was saved once more since then is not overwritten by accident") {
    World w;
    w.begin(9, 1);
    const Rescue r = w.rescue(9);
    const std::string cat = w.home + "/cat.brushfire";
    files::save(dotted(1, 1), VIEW, cat);
    set_age(cat, 1000);
    w.leave(4, dotted(200, 100), cat, 2000);
    CHECK(r.find(cat));
    w.leave(5, dotted(200, 100), cat, 2000);
    set_age(cat, 3000);
    CHECK(!r.find(cat));
    const auto f = r.find("");
    REQUIRE(f);
    CHECK(f->path == "");
}

TEST_CASE("a damaged copy is told about, and never in the way") {
    World w;
    std::filesystem::create_directory(w.state);
    w.begin(9, 1);
    const Rescue r = w.rescue(9);
    CHECK(!r.find(""));
    const std::string bad = w.state + "/2-2.brushfire";
    write(bad, "oh no");
    write(w.state + "/notes.txt", "not a drawing");
    for (const std::string& path : {std::string(), files::real_path(bad)}) {
        CHECK(fault([&] { r.find(path); }) == "it is not a Brushfire drawing");
        CHECK(there(bad));
    }
    CHECK(!r.find(w.home + "/cat.brushfire"));
    w.leave(4, dotted(200, 100), "", 0);
    CHECK(r.find(""));
}

TEST_CASE("when no copy can be made, that is said once") {
    World w;
    w.begin(7, 100);
    write(w.state, "in the way");
    Rescue r = w.rescue(7);
    const Drawing d = dotted(100, 100);
    std::vector<std::string> said;
    for (uint64_t i = 0; i < 3; i++) {
        auto j = r.next_job(d, 0, VIEW, "", i * 10 * SECOND);
        REQUIRE(j);
        j->run();
        if (auto why = r.take(std::move(*j))) said.push_back(*why);
        // It is tried again, but not right away.
        CHECK(r.due(d, 0, VIEW) == (i + 1) * 10 * SECOND);
    }
    REQUIRE(said.size() == 1);
    CHECK(!said[0].empty());
    std::filesystem::remove(w.state);
    CHECK(copy(r, d, 0, "", 90 * SECOND) == 1);
    CHECK(there(w.state + "/7-100.brushfire"));
}

TEST_CASE("without a folder or a name there are no copies") {
    World w;
    const Drawing d = dotted(100, 100);
    w.begin(8, 1);
    for (const Rescue& r : {Rescue(), Rescue("", 8, w.proc), w.rescue(7)}) {
        CHECK(!r.due(d, 0, VIEW));
        CHECK(!r.find(""));
    }
}

TEST_CASE("unsaved rescue copies preserve reference images and drop deleted ones") {
    World w;
    w.begin(7, 100);
    w.begin(8, 200);
    Rescue r = w.rescue(7);
    Drawing d = dotted(100, 100);
    files::Decoded dec = files::decode_image(tiny_png(10, 200, 90, 255));
    const uint64_t id = d.add_reference("ref.png", Pose{{240, 180}, 60, 45, 0.5}, dec.image.w, dec.image.h, std::move(dec.image.pixels), std::move(dec.raw));
    d.fade_reference(id, 0.4f);
    d.set_reference_above(id, false);
    const std::string art = w.home + "/art.brushfire";
    CHECK(copy(r, d, 0, art, 0) == 1);
    CHECK(r.store().images.size() == 1);
    w.end(7);
    const auto f = w.rescue(8).find("");
    REQUIRE(f);
    CHECK(f->path == art);
    REQUIRE(f->drawing.references().size() == 1);
    const Reference& back = f->drawing.references()[0];
    CHECK(back.name == "ref.png");
    CHECK(back.opacity == 0.4f);
    CHECK(!back.above);
    CHECK((back.pose == d.references()[0].pose));
    // Deleting the reference drops its bytes with the next copy.
    w.begin(7, 100);
    d.delete_reference(id);
    r.hurry();
    CHECK(copy(r, d, 0, art, 20 * SECOND) == 1);
    CHECK(r.store().images.empty());
}

TEST_CASE("a copy has a held piece where it is now, and does not set it down") {
    World w;
    w.begin(7, 100);
    Rescue r = w.rescue(7);
    const std::string own = w.state + "/7-100.brushfire";
    Drawing d = dotted(20, 20);
    dot(d, 900, 40);
    CHECK(copy(r, d, 0, "", 0) > 0);
    d.select({{0, 0}, {60, 0}, {60, 60}, {0, 60}}, Joins::New);
    CHECK(d.take_up() == Picked::Done);
    d.pull({GripKind::Whole}, {20, 20}, {420, 320}, false);
    d.lift();
    d.tick(0);
    CHECK(copy(r, d, 0, "", 60 * SECOND) > 0);
    Drawing moved = files::open(own).drawing;
    CHECK(moved.pixel(422, 320) == d.pixel(422, 320));
    CHECK(moved.pixel(422, 320) != moved.pixel(22, 20));
    CHECK(moved.pixel(902, 40) == d.pixel(902, 40));
    CHECK(d.has_moved_piece());
    // The pull is taken back, so the tile that it went to is empty again.
    d.undo();
    d.tick(0);
    CHECK(copy(r, d, 0, "", 120 * SECOND) > 0);
    Drawing back = files::open(own).drawing;
    CHECK(back.pixel(22, 20) == d.pixel(22, 20));
    CHECK(back.pixel(422, 320) == d.pixel(422, 320));
    CHECK(back.pixel(22, 20) != back.pixel(422, 320));
}

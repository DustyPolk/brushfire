// Brushes in files: how they are imported and exported.
#include <algorithm>
#include <array>
#include <fstream>

#include "app/acting.hpp"
#include "app/brush_files.hpp"
#include "files/brush_samples.hpp"
#include "files/samples.hpp"
#include "hidden.hpp"

using namespace app;
using files::Box;
using paint::Recipe, paint::Tool;
using samples::Folder;

namespace {

constexpr Panel LIBRARY = Panel::Library;
constexpr uint64_t SECOND = 1'000'000'000;

Box box_of(const std::string& set, std::initializer_list<const char*> names) {
    Box out{set, {}, {}};
    for (const char* name : names) {
        out.brushes.push_back({});
        out.brushes.back().recipe.name = name;
    }
    return out;
}
void write(const std::string& path, const Box& box) { files::write_file(path, files::pack_brushes(box), false); }
void write(const std::string& path, const std::string& text) { std::ofstream(path) << text; }
// A picture of a dark dot on white paper.
void write_picture(const std::string& path) {
    files::Bytes pixels;
    for (int i = 0; i < 64; i++) {
        const bool dark = i % 8 >= 2 && i % 8 < 6 && i >= 16 && i < 48;
        pixels.insert(pixels.end(), 3, dark ? 0 : 255);
        pixels.push_back(255);
    }
    files::write_file(path, files::encode_png(8, 8, pixels), false);
}

std::vector<std::string> names_in(const App& a, const paint::Set& set) {
    std::vector<std::string> out;
    for (const std::string& id : set.brushes) out.push_back(a.library.find(id)->brush.make->name);
    return out;
}
using Names = std::vector<std::string>;

// Puts a set into the library that takes a while to write, and chooses it for that.
void choose_big_set(App& a) {
    Box big = box_of("Big", {"One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight"});
    for (unsigned i = 0; i < 8; i++) big.brushes[i].recipe.grain = brush_samples::dots(2048, 2048, "Paper", i);
    Imported so_far;
    take_in(a, big, "Big", so_far);
    a.parcel = {a.open_set()->id, true};
}

void click_on(Desk& d, Act act) { app::click_on(d.app, LIBRARY, {What::Act, uint64_t(act)}); }

// Files are dropped on a place in the window.
void drop(Desk& d, double x, double y, const std::vector<std::string>& paths) {
    auto send = [&](SDL_EventType type, const char* data) {
        SDL_Event e = blank_event();
        e.type = type;
        e.drop.x = float(x);
        e.drop.y = float(y);
        e.drop.data = data;
        d.take(e);
    };
    send(SDL_EVENT_DROP_BEGIN, nullptr);
    for (const std::string& path : paths) send(SDL_EVENT_DROP_FILE, path.c_str());
    send(SDL_EVENT_DROP_COMPLETE, nullptr);
    d.wait_for_brushes();
}

}  // namespace

// Importing

TEST_CASE("a file with a set comes in as a new set, which is open then") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One", "Two", "Three"}));
    write(folder / "Dry things.firebrush", box_of("", {"Four", "Five"}));
    Hidden d;
    App& a = d.app;
    const std::string before = a.in_hand;
    const size_t sets = a.library.sets().size(), brushes = a.library.count();
    d.picked(Picking::ImportBrushes, folder / "a.firebrush");
    CHECK(a.frame(LIBRARY));
    CHECK(a.open_set() == &a.library.sets()[0]);
    CHECK(a.open_set()->name == "Inks");
    CHECK(names_in(a, a.library.sets()[0]) == Names{"One", "Two", "Three"});
    CHECK(a.note == "Imported “Inks” with 3 brushes");
    // Whoever only gets a set goes on with the brush there was.
    CHECK(a.in_hand == before);
    // One without a name is called like its file.
    d.picked(Picking::ImportBrushes, folder / "Dry things.firebrush");
    CHECK(a.library.sets()[0].name == "Dry things");
    // The same once more is another one, and the first one stays as it is.
    d.picked(Picking::ImportBrushes, folder / "a.firebrush");
    CHECK(a.library.sets()[0].name == "Inks 2");
    CHECK(a.library.sets().size() == sets + 3);
    CHECK(a.library.count() == brushes + 3 + 2 + 3);
}

TEST_CASE("a single brush comes into the set that is open, and into the hand") {
    const Folder folder;
    write(folder / "one.firebrush", box_of("", {"One"}));
    write(folder / "two.firebrush", box_of("", {"Two"}));
    write(folder / "nameless.firebrush", box_of("", {""}));
    Hidden d;
    App& a = d.app;
    const size_t sets = a.library.sets().size();
    a.open_library();
    d.picked(Picking::ImportBrushes, folder / "one.firebrush" + "\n" + folder / "two.firebrush");
    REQUIRE(a.library.sets().size() == sets);
    CHECK(names_in(a, a.library.sets()[0]).front() == "One");
    CHECK(names_in(a, a.library.sets()[0])[1] == "Two");
    CHECK(a.brush().make->name == "Two");
    CHECK(a.marked_brush());
    CHECK(a.note == "Imported 2 brushes from 2 files");
    d.picked(Picking::ImportBrushes, folder / "nameless.firebrush");
    CHECK(a.brush().make->name == "nameless");
    CHECK(a.note == "Imported “nameless”");
    // If nobody sees which set is open, or it is no set, it goes to one that is made for that.
    a.close_library();
    d.picked(Picking::ImportBrushes, folder / "one.firebrush");
    CHECK(a.library.sets()[0].name == "Imported");
    a.open_group({Group::Pinned});
    d.picked(Picking::ImportBrushes, folder / "two.firebrush");
    CHECK(a.library.sets().size() == sets + 1);
    CHECK(names_in(a, a.library.sets()[0]) == Names{"Two", "One"});
    CHECK(a.open_set() == &a.library.sets()[0]);
}

TEST_CASE("a picture is made into a brush that is called like its file") {
    const Folder folder;
    write_picture(folder / "Leaf.png");
    Hidden d;
    d.picked(Picking::ImportBrushes, folder / "Leaf.png");
    CHECK(d.app.brush().make->name == "Leaf");
    CHECK(d.app.brush().make->tip);
}

TEST_CASE("one thing that goes wrong is told in a note, and more in a list that can be read") {
    const Folder folder;
    write(folder / "good.firebrush", box_of("Good", {"One"}));
    write(folder / "bad.abr", "nonsense");
    Hidden d;
    App& a = d.app;
    d.picked(Picking::ImportBrushes, folder / "bad.abr");
    CHECK(says(a, "Could not import bad.abr: "));
    CHECK_FALSE(a.frame(Panel::Report));
    CHECK_FALSE(a.frame(LIBRARY));

    // The good one comes in all the same.
    d.picked(Picking::ImportBrushes, folder / "bad.abr" + "\n" + folder / "good.firebrush" + "\n" + folder / "missing.brush");
    CHECK(a.library.sets()[0].name == "Good");
    CHECK(says(a, "Imported “Good”"));
    REQUIRE(a.frame(Panel::Report));
    CHECK(a.report.title == "Not everything was imported");
    const auto begins = [&] { return std::count_if(a.report.rows.begin(), a.report.rows.end(), [](const Report::Row& r) { return r.begins; }); };
    CHECK(begins() == 2);

    // A long list goes on below, and the wheel or the bar gets there. The words are broken so that they fit.
    std::string all;
    const std::string long_name = folder / "missing with quite a long name, so that it takes more than one row ";
    for (int i = 0; i < 40; i++) all += long_name + std::to_string(i) + ".brush\n";
    d.picked(Picking::ImportBrushes, all);
    CHECK(a.report.title == "Nothing was imported");
    CHECK(begins() == 40);
    CHECK(a.report.rows.size() > 40);
    for (const Report::Row& r : a.report.rows) CHECK(d.view.font().width(r.text, 12.5) < REPORT_W - 30);
    const Frame f = *a.frame(Panel::Report);
    CHECK(f.y + f.h <= a.h);
    CHECK(a.first_report_row() == 0);
    a.wheel(0, -1000, hand(f.x + 50, f.y + 60, 0));
    CHECK(a.first_report_row() + a.report_rows() == a.report.rows.size());
    CHECK(ReportFace::of(a).rows.back() == a.report.rows.back());
    const paint::Point bar = middle_of(a, Panel::Report, {What::ReportBar});
    drag(a, bar.x, bar.y, bar.x, f.y - 50);
    CHECK(a.first_report_row() == 0);
    // It is moved like the others, and closed like them.
    drag(a, f.x + 50, f.y + 5, f.x + 90, f.y + 45);
    CHECK(a.frame(Panel::Report)->x == f.x + 40);
    plain(a, KEY_ESCAPE);
    CHECK_FALSE(a.frame(Panel::Report));
    CHECK(a.frame(LIBRARY));
}

TEST_CASE("what of a brush could not be taken over is told together with what came in") {
    Hidden d;
    auto taken_in = [&](Box box, std::vector<std::string> left_out, Imported so_far = {}) {
        box.left_out = std::move(left_out);
        take_in(d.app, box, "file", so_far);
        return so_far;
    };
    // Some lines say which brush they are about, and others leave that to whoever shows them.
    const Imported one = taken_in(box_of("", {"Quill"}), {"Scattering by pen tilt"});
    CHECK(in_short(one) == "Imported “Quill”. Not quite as it was: Scattering by pen tilt");
    CHECK(one.left_out == Names{"Quill: Scattering by pen tilt"});
    const Imported named = taken_in(box_of("", {"Quill"}), {"Quill: 3D materials were left out"});
    CHECK(in_short(named) == "Imported “Quill”. Not quite as it was: 3D materials were left out");
    const Imported set = taken_in(box_of("Inks", {"Reed", "Nib"}), {"Nib: 3D materials were left out"});
    CHECK(in_short(set) == "Imported “Inks” with 2 brushes. Not quite as it was: Nib: 3D materials were left out");
    // More than one thing, or a long one, is too much for a note.
    const Imported both = taken_in(box_of("", {"Quill"}), {"Scattering by pen tilt"}, set);
    CHECK(in_short(both).empty());
    CHECK(summary_of(both) == "Imported 3 brushes from 2 files");
    CHECK(both.left_out == Names{"Nib: 3D materials were left out", "Quill: Scattering by pen tilt"});
    // All of them are there, so the list must not say that something is missing.
    CHECK(title_of(both) == "Imported, but not quite the same");
    CHECK(in_short(taken_in(box_of("", {"Quill"}), {std::string(200, 'x')})).empty());
}

TEST_CASE("files with brushes are dropped anywhere, and pictures on the library") {
    const Folder folder;
    write(folder / "Inks.FIREBRUSH", box_of("Inks", {"One"}));
    write_picture(folder / "Leaf.png");
    write(folder / "notes.txt", "nothing");
    Hidden d;
    App& a = d.app;
    const size_t brushes = a.library.count();
    drop(d, 100, 500, {folder / "Leaf.png"});
    CHECK(a.library.count() == brushes);
    CHECK(says(a, "Drop pictures on the open library"));
    drop(d, 100, 500, {folder / "notes.txt"});
    CHECK(says(a, "Only brushes and pictures"));
    drop(d, 100, 500, {folder / "Leaf.png", folder / "Inks.FIREBRUSH"});
    CHECK(a.library.count() == brushes + 1);
    CHECK(a.library.sets()[0].name == "Inks");
    const Frame f = *a.frame(LIBRARY);
    drop(d, (f.x + f.w / 2) * a.scale, (f.y + f.h / 2) * a.scale, {folder / "Leaf.png"});
    CHECK(a.brush().make->name == "Leaf");
    CHECK(a.library.set_of(a.in_hand)->name == "Inks");
    // Nothing comes in behind the back of a question.
    a.question = Question{};
    drop(d, 100, 500, {folder / "Inks.FIREBRUSH"});
    CHECK(a.library.count() == brushes + 2);
}

TEST_CASE("a name that is typed halfway is kept when brushes are dropped") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One"}));
    Hidden d;
    d.app.open_library();
    click_on(d, Act::NameSet);
    d.app.write("Mine");
    drop(d, 100, 500, {folder / "a.firebrush"});
    CHECK_FALSE(d.app.is_writing());
    CHECK(d.app.library.sets()[0].name == "Inks");
    CHECK(d.app.library.sets()[1].name == "Mine");
}

TEST_CASE("a brush that lacks nothing comes in with a note alone, however long its name is") {
    const Folder folder;
    std::string name;
    for (int i = 0; i < 100; i++) name += "ж";
    write(folder / "a.firebrush", box_of("", {name.c_str()}));
    write(folder / "b.firebrush", box_of(name, {"One", "Two"}));
    for (const char* file : {"a.firebrush", "b.firebrush"}) {
        Hidden d;
        d.picked(Picking::ImportBrushes, folder / file);
        CHECK_FALSE(d.app.frame(Panel::Report));
        CHECK(d.app.note.starts_with("Imported “жжж"));
    }
}

// Beside the app

TEST_CASE("the app goes on while brushes are read, and all of them come in at once when the hand is free") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One", "Two"}));
    write(folder / "b.firebrush", box_of("", {"Three"}));
    Hidden d;
    App& a = d.app;
    const size_t before = a.library.count();
    d.import_brushes({folder / "a.firebrush", folder / "b.firebrush"});
    CHECK(a.library.count() == before);
    a.press(Button::Left, hand(100, 300, 0));
    a.follow(hand(200, 300, 10));
    d.importer.wait();
    d.take_brushes(SECOND);
    CHECK(a.library.count() == before);
    CHECK_FALSE(a.frame(LIBRARY));
    a.release(Button::Left, hand(200, 300, 20));
    CHECK(paints_at(a, 150, 300));
    d.take_brushes(SECOND + 1);
    CHECK(a.library.count() == before + 3);
    CHECK(a.frame(LIBRARY));
    CHECK(a.brush().make->name == "Three");
    CHECK(a.note == "Imported 3 brushes from 2 files");
    // That was all.
    d.take_brushes(SECOND + 2);
    CHECK(a.library.count() == before + 3);
}

TEST_CASE("a note says that brushes are opened, once that takes longer than a moment and as long as it takes") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One"}));
    Hidden d;
    App& a = d.app;
    d.import_brushes({folder / "a.firebrush"});
    a.press(Button::Left, hand(100, 300, 0));  // so that it takes as long as the test
    uint64_t now = SECOND;
    auto pass = [&](uint64_t ns) {
        now += ns;
        d.take_brushes(now);
        a.tick(now);
    };
    pass(0);
    pass(SECOND / 10);
    CHECK(a.note.empty());
    pass(SECOND / 2);
    CHECK(a.note == "Opening brushes…");
    for (int i = 0; i < 20; i++) pass(SECOND);
    CHECK(a.note == "Opening brushes…");
    // Another one is not covered by it.
    a.say("Saved cat");
    pass(SECOND / 10);
    CHECK(a.note == "Saved cat");
    for (int i = 0; i < 20; i++) pass(SECOND);
    CHECK(a.note == "Opening brushes…");
    a.release(Button::Left, hand(100, 300, 0));
    d.importer.wait();
    pass(1);
    CHECK(a.note == "Imported “Inks” with 1 brush");
}

TEST_CASE("the app goes on while brushes are written, and tells when it takes a while and when they are") {
    const Folder folder;
    Hidden d;
    App& a = d.app;
    choose_big_set(a);
    d.Desk::picked(Picking::ExportBrushes, folder / "Big");
    d.take_brushes(SECOND);
    CHECK(a.note.empty());
    d.take_brushes(2 * SECOND);
    CHECK(a.note == "Exporting brushes…");
    // The file has them as they were.
    a.library.rename_set(a.parcel.id, "Small");
    a.library.remove(a.library.set(a.parcel.id)->brushes[0]);
    d.exporter.wait();
    d.take_brushes(9 * SECOND);
    a.tick(9 * SECOND);
    a.tick(10 * SECOND);
    CHECK(a.note == "Exported “Big” as Big.firebrush");
    const Box written = files::load_brushes(folder / "Big.firebrush");
    CHECK(written.name == "Big");
    CHECK(written.brushes.size() == 8);
    d.take_brushes(11 * SECOND);
    CHECK_FALSE(d.exporter.is_at_it());
}

TEST_CASE("brushes that are being exported are in their file when the app has ended") {
    const Folder folder;
    Hidden d;
    choose_big_set(d.app);
    d.Desk::picked(Picking::ExportBrushes, folder / "Big");
    d.finish(SECOND);
    CHECK(files::load_brushes(folder / "Big.firebrush").brushes.size() == 8);
}

TEST_CASE("the window closes once brushes that are exported are in their file, and stays if they cannot be") {
    const Folder folder;
    Hidden d;
    App& a = d.app;
    choose_big_set(a);
    SDL_Event close = blank_event();
    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    auto leave = [&](const std::string& path) {
        d.Desk::picked(Picking::ExportBrushes, path);
        d.take(close);
        CHECK_FALSE(d.over);
        d.exporter.wait();
        d.take_brushes(SECOND);
        d.keep_brushes(SECOND);
    };
    leave(folder / "missing/Big");
    CHECK_FALSE(d.over);
    CHECK_FALSE(a.is_waiting());
    CHECK(a.note.starts_with("Could not export Big.firebrush: "));
    leave(folder / "Big");
    CHECK(d.over);
    CHECK(files::load_brushes(folder / "Big.firebrush").brushes.size() == 8);
}

TEST_CASE("files that are picked while others are read come in after them") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One"}));
    write(folder / "b.firebrush", box_of("Chalks", {"Two"}));
    Hidden d;
    App& a = d.app;
    const size_t before = a.library.count();
    d.import_brushes({folder / "a.firebrush"});
    d.import_brushes({folder / "missing.brush", folder / "b.firebrush"});
    d.importer.wait();
    d.take_brushes(1);
    CHECK(a.library.sets()[0].name == "Inks");
    CHECK(a.library.count() == before + 1);
    CHECK(a.note == "Imported “Inks” with 1 brush");
    d.importer.wait();
    d.take_brushes(2);
    CHECK(a.library.sets()[0].name == "Chalks");
    CHECK(a.library.count() == before + 2);
    CHECK(says(a, "Imported “Chalks”"));
    CHECK(says(a, "Could not import missing.brush: "));
}

TEST_CASE("brushes that are read do not come in between a question and its answer, or into a name that is typed") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One"}));
    Hidden d;
    App& a = d.app;
    const size_t before = a.library.count();
    a.open_library();
    d.import_brushes({folder / "a.firebrush"});
    d.importer.wait();
    a.question = Question{};
    d.take_brushes(1);
    CHECK(a.library.count() == before);
    a.question.reset();
    click_on(d, Act::NameSet);
    a.write("Mi");
    d.take_brushes(2);
    CHECK(a.library.count() == before);
    a.write("ne");
    plain(a, KEY_ENTER);
    d.take_brushes(3);
    CHECK(a.library.count() == before + 1);
    CHECK(a.library.sets()[1].name == "Mine");
}

TEST_CASE("the app may end while brushes are read, and has all others the next time") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One"}));
    size_t before = 0;
    {
        Hidden d;
        d.open_library(folder / "brushes");
        d.app.library.rename(d.app.in_hand, "Quill");
        before = d.app.library.count();
        d.import_brushes({folder / "a.firebrush"});
        d.import_brushes({folder / "a.firebrush"});
        d.finish(SECOND);
    }
    Hidden d;
    d.open_library(folder / "brushes");
    CHECK(d.app.library.count() == before);
    CHECK(d.app.brush().make->name == "Quill");
}

// Exporting

TEST_CASE("a brush that is exported comes back as it was, with what Reset leads to") {
    const Folder folder;
    const std::string file = folder / "Quill.firebrush";
    Recipe quill = *paint::basic(Tool::Ink);
    quill.name = "Quill";
    quill.spacing = 0.4f;
    {
        Hidden d;
        d.app.library.change(id_of(Tool::Ink), quill);
        d.app.open_library();
        click_on(d, Act::SendBrush);
        CHECK(std::exchange(d.app.wish, Wish::Nothing) == Wish::ExportBrushes);
        CHECK(file_name_for(box_for(d.app, d.app.parcel)) == "Quill.firebrush");
        d.picked(Picking::ExportBrushes, file);
        CHECK(d.app.note == "Exported “Quill” as Quill.firebrush");
    }
    Hidden d;
    d.picked(Picking::ImportBrushes, file);
    CHECK(*d.app.brush().make == quill);
    CHECK(d.app.library.find(d.app.in_hand)->is_changed());
    d.app.library.reset(d.app.in_hand);
    CHECK(d.app.brush().make->spacing == paint::basic(Tool::Ink)->spacing);
}

TEST_CASE("a brush that is exported keeps what its sliders say, and Reset leads back to where they stood at first") {
    const Folder folder;
    const std::string file = folder / "Ink.firebrush";
    paint::Brush held;
    {
        Hidden d;
        paint::Brush& b = *d.app.library.sliders(id_of(Tool::Ink));
        b.size = 44, b.opacity = 0.5f, b.smooth = 0.3f, b.hard = 0.2f, b.flow = 0.7f;
        held = b;
        d.app.open_library();
        click_on(d, Act::SendBrush);
        d.picked(Picking::ExportBrushes, file);
    }
    Hidden d;
    d.picked(Picking::ImportBrushes, file);
    auto sliders = [](const paint::Brush& b) { return std::array{b.size, b.opacity, b.smooth, b.hard, b.flow}; };
    CHECK(sliders(d.app.brush()) == sliders(held));
    d.app.library.reset(d.app.in_hand);
    CHECK(sliders(d.app.brush()) == sliders(paint::fresh(paint::basic(Tool::Ink))));
}

TEST_CASE("a whole set is exported in its order") {
    const Folder folder;
    Hidden d;
    d.app.open_library();
    click_on(d, Act::SendSet);
    CHECK(std::exchange(d.app.wish, Wish::Nothing) == Wish::ExportBrushes);
    CHECK(file_name_for(box_for(d.app, d.app.parcel)) == "Basics.firebrush");
    // The ending is added, also behind a dot that belongs to the name.
    d.picked(Picking::ExportBrushes, folder / "Basics 1.5");
    CHECK(d.app.note == "Exported “Basics” as Basics 1.5.firebrush");
    d.picked(Picking::ImportBrushes, folder / "Basics 1.5.firebrush");
    CHECK(d.app.library.sets()[0].name == "Basics 2");
    CHECK(names_in(d.app, d.app.library.sets()[0]) == names_in(d.app, d.app.library.sets()[1]));
}

TEST_CASE("an export does not replace a file that nobody was asked about") {
    const Folder folder;
    write(folder / "Mine.firebrush", box_of("Mine", {"One"}));
    const files::Bytes before = files::read_file(folder / "Mine.firebrush");
    Hidden d;
    d.app.open_library();
    click_on(d, Act::SendBrush);
    d.app.wish = Wish::Nothing;
    d.picked(Picking::ExportBrushes, folder / "Mine");
    CHECK(d.app.note == "Mine.firebrush already exists. Type its whole name to replace it.");
    CHECK(files::read_file(folder / "Mine.firebrush") == before);
    // The picker has asked about a name that was typed as a whole.
    d.picked(Picking::ExportBrushes, folder / "Mine.firebrush");
    CHECK(files::read_file(folder / "Mine.firebrush") != before);
    d.picked(Picking::ExportBrushes, folder / "no such folder/Mine.firebrush");
    CHECK(says(d.app, "Could not export Mine.firebrush: "));
}

TEST_CASE("any name of a brush makes a name for a file") {
    auto file_for = [](const std::string& name) { return file_name_for(box_of("", {name.c_str()})); };
    CHECK(file_for("Dry ink") == "Dry ink.firebrush");
    CHECK(file_for("1/2 inch") == "1-2 inch.firebrush");
    CHECK(file_for("../../etc/passwd") == "-..-etc-passwd.firebrush");
    CHECK(file_for(".hidden") == "hidden.firebrush");
    CHECK(file_for("two\nlines") == "two-lines.firebrush");
    CHECK(file_for("...") == "Brush.firebrush");
    CHECK(file_for("") == "Brush.firebrush");
    std::string many;
    for (int i = 0; i < 200; i++) many += "ü";
    const std::string cut = file_for(many);
    CHECK(cut.size() <= 100 + files::BRUSH_ENDING.size());
    CHECK(cut.starts_with("üü"));
    CHECK(cut[cut.size() - files::BRUSH_ENDING.size() - 1] == "ü"[1]);
}

TEST_CASE("the picker shows every kind of file that brushes can be in, and takes several of them") {
    const auto words = picker_words(Picking::ImportBrushes, "");
    CHECK(std::find(words.begin(), words.end(), "--multiple") != words.end());
    const auto filter = std::find_if(words.begin(), words.end(), [](const std::string& w) { return w.starts_with("--file-filter=Brushes"); });
    REQUIRE(filter != words.end());
    for (const char* ending : {".firebrush", ".brush", ".brushset", ".abr", ".gbr", ".gih"}) {
        CHECK((*filter + " ").find(std::string("*") + ending + " ") != std::string::npos);
        CHECK(is_brush_file(std::string("/home/somebody/Some") + ending));
    }
    CHECK_FALSE(is_brush_file("/home/somebody/drawing.brushfire"));
    CHECK_FALSE(is_brush_file("/home/somebody.brush/drawing"));
    CHECK(is_picture_file("Leaf.PNG"));
    const auto saving = picker_words(Picking::ExportBrushes, "Ink.firebrush");
    CHECK(std::find(saving.begin(), saving.end(), "--save") != saving.end());
}

TEST_CASE("the picker begins where brushes were picked last, and with a name for what is exported") {
    const Folder folder;
    write(folder / "a.firebrush", box_of("Inks", {"One"}));
    write(folder / "b.firebrush", box_of("", {"Two"}));
    Hidden d;
    d.app.open_library();
    d.picked(Picking::ImportBrushes, folder / "a.firebrush" + "\n" + folder / "b.firebrush");
    CHECK(d.suggestion(Picking::ImportBrushes) == folder / "");
    click_on(d, Act::SendSet);
    CHECK(d.suggestion(Picking::ExportBrushes) == folder / "Inks.firebrush");
    click_on(d, Act::SendBrush);
    CHECK(d.suggestion(Picking::ExportBrushes) == folder / "Two.firebrush");
}

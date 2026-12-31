#include "app/brush_files.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

#include "app/faults.hpp"
#include "files/format.hpp"

namespace app {

namespace {

constexpr const char* FOR_SINGLES = "Imported";  // the set for brushes that come alone, unless another one is open

// Puts one brush into a set, and gives its id.
std::string add(App& app, const files::Kept& k, const std::string& set, size_t at, const std::string& file) {
    paint::Recipe now = k.recipe, first = k.origin.value_or(k.recipe);
    if (now.name.empty()) now.name = file;
    if (first.name.empty()) first.name = file;
    const std::string id = app.library.add(first, set, at);
    if (!(now == first)) app.library.change(id, now);
    return id;
}

std::string set_for_singles(App& app) {
    if (const paint::Set* open = app.open_set(); open && app.frame(Panel::Library)) return open->id;
    for (const paint::Set& s : app.library.sets())
        if (s.name == FOR_SINGLES) return s.id;
    return app.library.add_set(FOR_SINGLES, 0);
}

}  // namespace

bool is_brush_file(std::string_view path) { return files::has_ending(path, files::BRUSH_ENDINGS); }
bool is_picture_file(std::string_view path) { return files::has_ending(path, files::PICTURE_ENDINGS); }

void read(BrushFile& file) {
    file.fault = fault_of([&] { file.box = files::load_brushes(file.path); });
}
void write(BrushFile& file) {
    file.fault = fault_of([&] { files::write_file(file.path, files::pack_brushes(file.box), true); });
}

void take_in(App& app, const files::Box& box, const std::string& file, Imported& so_far) {
    if (box.brushes.empty()) throw files::BadFile("there are no brushes in it");
    const std::string called = file.empty() ? "Brush" : file;
    const bool is_set = !box.name.empty() || box.brushes.size() > 1;
    // Those that were imported before are not in the way of new ones, and nothing takes their place.
    const std::string set = is_set ? app.library.add_set(app.free_set_name(box.name.empty() ? called : box.name), 0) : set_for_singles(app);
    std::string id;
    for (size_t i = 0; i < box.brushes.size(); i++) id = add(app, box.brushes[i], set, is_set ? i : so_far.singles++, called);
    if (!is_set) app.take(id);
    app.open_library();
    app.open_group({Group::Set, set});
    if (!is_set) app.show_brush(id);
    so_far.files++;
    so_far.brushes += box.brushes.size();
    so_far.is_set = is_set;
    so_far.name = is_set ? app.library.set(set)->name : app.library.find(id)->brush.make->name;
    for (const std::string& what : box.left_out) {
        auto is_named = [&](const files::Kept& k) { return !k.recipe.name.empty() && what.find(k.recipe.name) != std::string::npos; };
        const bool says_where = std::any_of(box.brushes.begin(), box.brushes.end(), is_named);
        so_far.left_out.push_back(says_where ? what : so_far.name + ": " + what);
    }
}

Imported import_brushes(App& app, const std::vector<BrushFile>& files) {
    Imported out;
    for (const BrushFile& f : files) {
        std::string why = f.fault;
        if (why.empty()) why = fault_of([&] { take_in(app, f.box, std::filesystem::path(f.path).stem().string(), out); });
        if (!why.empty()) out.faults.push_back("Could not import " + last_part(f.path) + ": " + why);
    }
    return out;
}

std::string summary_of(const Imported& i) {
    if (i.files == 0) return {};
    const std::string many = std::to_string(i.brushes) + (i.brushes == 1 ? " brush" : " brushes");
    if (i.files > 1) return "Imported " + many + " from " + std::to_string(i.files) + " files";
    return "Imported " + quoted(i.name) + (i.is_set ? " with " + many : "");
}

std::string in_short(const Imported& i) {
    constexpr size_t SHORT = 120;
    if (i.faults.size() + i.left_out.size() > 1) return {};
    std::string out = summary_of(i);
    if (!i.faults.empty()) out += (out.empty() ? "" : ". ") + i.faults.front();
    if (!i.left_out.empty()) {
        std::string what = i.left_out.front();
        // The name is there already.
        if (i.files == 1 && what.starts_with(i.name + ": ")) what.erase(0, i.name.size() + 2);
        out += ". Not quite as it was: " + what;
    }
    return out.size() <= SHORT ? out : "";
}

std::string title_of(const Imported& i) {
    if (i.files == 0) return "Nothing was imported";
    return i.faults.empty() ? "Imported, but not quite the same" : "Not everything was imported";
}

files::Box box_for(const App& app, const App::Parcel& parcel) {
    files::Box out;
    auto put = [&](const std::string& id) {
        const paint::Entry* e = app.library.find(id);
        if (!e) return;
        // A file has no sliders beside the recipe, only where they stand when the brush is taken for the first time.
        const paint::Brush& b = e->brush;
        paint::Recipe now = *b.make;
        now.size = b.size, now.opacity = b.opacity, now.smooth = b.smooth, now.hard = b.hard, now.flow = b.flow;
        const bool is_changed = !(now == *e->origin);
        out.brushes.push_back({std::move(now), is_changed ? std::optional(*e->origin) : std::nullopt});
    };
    if (!parcel.is_set) {
        put(parcel.id);
        return out;
    }
    if (const paint::Set* set = app.library.set(parcel.id)) {
        out.name = set->name;
        for (const std::string& id : set->brushes) put(id);
    }
    return out;
}

std::string file_name_for(const files::Box& box) {
    std::string name = !box.name.empty() ? box.name : box.brushes.empty() ? "" : box.brushes.front().recipe.name;
    // A name can have anything in it, but a slash would lead to another folder.
    for (char& c : name)
        if (c == '/' || uint8_t(c) < ' ') c = '-';
    name.erase(0, name.find_first_not_of(". "));
    constexpr size_t MOST = 100;  // bytes, of which a file's name can have 255
    if (name.size() > MOST) name.resize(left_of(name, MOST + 1));
    return (name.empty() ? "Brush" : name) + files::BRUSH_ENDING;
}

}  // namespace app

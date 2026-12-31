#include "files/shelf.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <set>

#include "files/format.hpp"
#include "files/json.hpp"
#include "paint/crew.hpp"

namespace files {

namespace {

namespace fs = std::filesystem;
using paint::Library;

constexpr int VERSION = 1;
constexpr const char* LIST = "library.json";
constexpr size_t MOST_ID = 64;
constexpr size_t MOST_LIST = 16u << 20;
constexpr const char* SLIDERS[] = {"size", "opacity", "smoothing", "hardness", "flow"};
constexpr float paint::Brush::*SLIDER_OF[] = {&paint::Brush::size, &paint::Brush::opacity, &paint::Brush::smooth, &paint::Brush::hard,
                                              &paint::Brush::flow};

// Ids become names of files, and anybody can write into library.json.
bool is_id(std::string_view id) {
    return !id.empty() && id.size() <= MOST_ID &&
           std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

bool is_there(const std::string& path) {
    std::error_code e;
    return fs::exists(fs::symlink_status(path, e));
}

size_t print_of(std::span<const uint8_t> data) { return std::hash<std::string_view>{}({reinterpret_cast<const char*>(data.data()), data.size()}); }

// Whether the file still has these bytes.
bool holds(const std::string& path, std::optional<size_t> print) {
    if (!print) return false;
    try { return print_of(read_file(path)) == *print; } catch (const BadFile&) { return false; }
}

// A name that nothing has yet: what comes before, then a number from the second one on, then what comes after.
std::string free_name(const std::string& before, const std::string& after) {
    std::string out = before + after;
    for (int i = 2; is_there(out); i++) out = before + "-" + std::to_string(i) + after;
    return out;
}

void move_file(const std::string& from, const std::string& to) {
    std::error_code e;
    fs::rename(from, to, e);
    if (e) fail_with(e.value());
}

// The ids in a list, without what is none.
std::vector<std::string> ids_in(const Json* from) {
    std::vector<std::string> out;
    const auto* list = from ? from->as<Json::List>() : nullptr;
    if (list)
        for (const Json& item : *list)
            if (const std::string* id = item.as<std::string>(); id && is_id(*id)) out.push_back(*id);
    return out;
}

Json list_of(const std::vector<std::string>& ids) {
    Json::List out;
    for (const std::string& id : ids) out.push_back({id});
    return {std::move(out)};
}

// What library.json says, without the brushes, which are in their own files or in the app.
Library::Kept read_list(const Json& from) {
    Library::Kept kept;
    const Json* sets = from.at("sets");
    if (const auto* list = sets ? sets->as<Json::List>() : nullptr)
        for (const Json& item : *list) {
            const Json *id = item.at("id"), *name = item.at("name");
            const std::string* key = id ? id->as<std::string>() : nullptr;
            const std::string* text = name ? name->as<std::string>() : nullptr;
            if (key && is_id(*key)) kept.sets.push_back({*key, text ? *text : *key, ids_in(item.at("brushes"))});
        }
    kept.pins = ids_in(from.at("pins"));
    kept.recent = ids_in(from.at("recent"));
    kept.removed = ids_in(from.at("removed"));
    return kept;
}

std::string write_list(const Library::Kept& kept) {
    Json::List sets;
    for (const paint::Set& s : kept.sets) sets.push_back({Json::Object{{"id", {s.id}}, {"name", {s.name}}, {"brushes", list_of(s.brushes)}}});
    // Sliders that stand where the brush itself puts them are left out.
    Json::Object sliders;
    for (const paint::Entry& e : kept.entries) {
        const paint::Brush usual = paint::fresh(e.brush.make);
        Json::Object moved;
        for (size_t i = 0; i < std::size(SLIDERS); i++)
            if (e.brush.*SLIDER_OF[i] != usual.*SLIDER_OF[i]) moved.push_back({SLIDERS[i], {double(e.brush.*SLIDER_OF[i])}});
        if (!moved.empty()) sliders.push_back({e.id, {std::move(moved)}});
    }
    return write_json({Json::Object{{"brushfire", {double(VERSION)}},
                                    {"sets", {std::move(sets)}},
                                    {"pins", list_of(kept.pins)},
                                    {"recent", list_of(kept.recent)},
                                    {"removed", list_of(kept.removed)},
                                    {"sliders", {std::move(sliders)}}}});
}

void set_sliders(paint::Brush& brush, const Json* from) {
    if (!from) return;
    for (size_t i = 0; i < std::size(SLIDERS); i++) {
        const Json* v = from->at(SLIDERS[i]);
        const double* d = v ? v->as<double>() : nullptr;
        if (!d) continue;
        // The setting of the same name knows the limits.
        const paint::Setting& s = *paint::setting(SLIDERS[i]);
        paint::Recipe mended;
        s.set(mended, float(std::clamp(*d, -1e30, 1e30)));
        brush.*SLIDER_OF[i] = s.get(mended);
    }
}

// What is in a file of the folder, or why that cannot be had.
struct Found {
    Box box;
    size_t print = 0;
    std::string fault;
};
Found found_in(const std::string& path) {
    Found out;
    try {
        const Bytes data = read_file(path);
        out.print = print_of(data);
        out.box = open_brushes(data, fs::path(path).stem().string());
    } catch (const BadFile& bad) {
        out.fault = bad.what();
    } catch (const std::exception&) {  // a thread may throw nothing
        out.fault = "there is not enough memory";
    }
    return out;
}

paint::Make make_of(paint::Recipe recipe) { return std::make_shared<const paint::Recipe>(std::move(recipe)); }

}  // namespace

std::string Shelf::usual_folder() {
    if (const char* s = std::getenv("XDG_DATA_HOME"); s && *s == '/') return std::string(s) + "/brushfire/brushes";
    if (const char* s = std::getenv("HOME"); s && *s) return std::string(s) + "/.local/share/brushfire/brushes";
    return "";
}

Shelf::Loaded Shelf::load(const std::vector<Library::Shipped>& shipped) {
    shipped_.clear();
    written_.clear();
    taken_.clear();
    listed_.clear();
    keeps_list_ = false;
    for (const Library::Shipped& s : shipped) shipped_[s.id] = s.make;
    std::vector<std::string> faults;
    if (folder_.empty()) return {Library(shipped), {}};
    auto fault = [&](const std::string& name, const std::string& why) { faults.push_back("Could not open " + name + ": " + why); };

    std::optional<Json> list;
    if (is_there(path_of(LIST))) {
        try {
            const Bytes data = read_file(path_of(LIST));
            if (data.size() > MOST_LIST) throw BadFile("it is too big");
            const std::string text(data.begin(), data.end());
            Json read = parse_json(text);
            const Json* version = read.at("brushfire");
            const double* number = version ? version->as<double>() : nullptr;
            if (!number || !(*number >= 1)) throw BadFile("it is not a list of brushes");
            if (*number > VERSION) {
                fault(LIST, "it was made by a newer version of Brushfire. What can be read is used, and a copy of the file is kept");
                keeps_list_ = true;
            } else {
                listed_ = text;
            }
            list = std::move(read);
        } catch (const BadFile& bad) {
            fault(LIST, std::string(bad.what()) + ". A copy of it is kept, and your brushes are taken from their files");
            keeps_list_ = true;
        }
    }
    // Without a list, the library is as it came.
    Library::Kept kept = list ? read_list(*list) : Library(shipped).kept();

    // The files. Some are those of a brush, and others somebody put there.
    std::vector<std::string> names;
    std::error_code e;
    for (fs::directory_iterator it(folder_, e), end; !e && it != end; it.increment(e)) {
        const std::string name = it->path().filename().string();
        std::error_code ignored;
        if (name[0] != '.' && has_ending(name, BRUSH_ENDINGS) && !it->is_directory(ignored)) names.push_back(name);
    }
    if (e && e != std::errc::no_such_file_or_directory) fault(folder_, e.message());
    std::sort(names.begin(), names.end());

    std::map<std::string, paint::Entry> entries;
    for (paint::Entry& entry : kept.entries) entries[entry.id] = std::move(entry);
    for (const paint::Set& s : kept.sets)
        for (const std::string& id : s.brushes)
            if (const auto it = shipped_.find(id); it != shipped_.end()) entries[id] = {id, paint::fresh(it->second), it->second};

    std::vector<paint::Entry> found;
    std::set<std::string> used;
    for (const auto& [id, entry] : entries) used.insert(id);
    for (const auto& [id, make] : shipped_) used.insert(id);
    for (const std::string& name : names) used.insert(fs::path(name).stem().string());
    // Unpacking the pictures takes longest by far, so threads share it.
    std::vector<Found> all(names.size());
    paint::share_out(names.size(), [&](size_t i) { all[i] = found_in(path_of(names[i])); });
    int next = 1;
    for (size_t i = 0; i < names.size(); i++) {
        const std::string &name = names[i], stem = fs::path(name).stem().string();
        auto& [box, print, why] = all[i];
        if (!why.empty()) {
            fault(name, why);
            continue;
        }
        for (const std::string& what : box.left_out) faults.push_back(name + ": " + what);
        const bool own = fs::path(name).extension() == BRUSH_ENDING && is_id(stem) && box.name.empty() && box.brushes.size() == 1;
        for (Kept& k : box.brushes) {
            const paint::Make make = make_of(std::move(k.recipe));
            std::string id = stem;
            if (!own)
                do id = "found-" + std::to_string(next++);
                while (used.contains(id));
            const auto ours = shipped_.find(id);
            paint::Make origin = k.origin ? make_of(std::move(*k.origin)) : ours != shipped_.end() ? ours->second : make;
            paint::Entry entry{id, paint::fresh(make), std::move(origin)};
            if (own) {
                written_[id] = {entry.brush.make, entry.origin, print, box.left_out.empty()};
                entries[id] = std::move(entry);
            } else {
                found.push_back(std::move(entry));
            }
        }
        if (!own) taken_.push_back(name);
    }

    if (!found.empty()) {
        auto set = std::find_if(kept.sets.begin(), kept.sets.end(), [](const paint::Set& s) { return s.id == "found"; });
        if (set == kept.sets.end()) set = kept.sets.insert(set, {"found", "Found"});
        for (paint::Entry& entry : found) {
            set->brushes.push_back(entry.id);
            entries[entry.id] = std::move(entry);
        }
    }
    kept.entries.clear();
    const Json* sliders = list ? list->at("sliders") : nullptr;
    for (auto& [id, entry] : entries) {
        if (sliders) set_sliders(entry.brush, sliders->at(id));
        kept.entries.push_back(std::move(entry));
    }
    return {Library::of(std::move(kept), shipped), std::move(faults)};
}

// A file that holds what this shelf has not seen is not overwritten: it moves to another name. A brush that can be read
// comes up again as a brush of its own.
void Shelf::make_way(const std::string& path, std::optional<size_t> print) const {
    std::error_code ignored;
    // A folder stays where it is, and writing there fails.
    if (!is_there(path) || fs::is_directory(fs::symlink_status(path, ignored)) || holds(path, print)) return;
    const fs::path file(path);
    bool readable = false;
    if (file.extension() == BRUSH_ENDING) {
        try { readable = unpack_brushes(read_file(path)).left_out.empty(); } catch (const BadFile&) {}
    }
    move_file(path, readable ? free_name(path_of(file.stem().string() + "-kept"), BRUSH_ENDING) : free_name(path + ".kept", ""));
}

void Shelf::save(const Library& library) {
    if (folder_.empty()) return;
    const Library::Kept kept = library.kept();
    std::set<std::string> needed;
    for (const paint::Entry& e : kept.entries) {
        if (!is_id(e.id)) continue;
        const auto ours = shipped_.find(e.id);
        const bool shipped = ours != shipped_.end();
        // A brush of the app that is as it came is in the app, and needs no file.
        if (shipped && *e.brush.make == *ours->second && *e.origin == *ours->second) continue;
        needed.insert(e.id);
        const auto seen = written_.find(e.id);
        if (seen != written_.end() && *seen->second.make == *e.brush.make && *seen->second.origin == *e.origin) continue;
        Box box{{}, {{*e.brush.make, {}}}, {}};
        if (!(*e.origin == *(shipped ? ours->second : e.brush.make))) box.brushes[0].origin = *e.origin;
        const Bytes data = pack_brushes(box);
        const std::string path = path_of(e.id + BRUSH_ENDING);
        make_way(path, seen != written_.end() && seen->second.whole ? std::optional(seen->second.print) : std::nullopt);
        write_private(path, data);
        written_[e.id] = {e.brush.make, e.origin, print_of(data), true};
    }

    const std::string list = write_list(kept);
    if (list != listed_ || !is_there(path_of(LIST))) {
        if (keeps_list_) make_way(path_of(LIST), std::nullopt);
        keeps_list_ = false;
        write_private(path_of(LIST), {reinterpret_cast<const uint8_t*>(list.data()), list.size()});
        listed_ = list;
    }

    for (auto it = written_.begin(); it != written_.end();) {
        if (needed.contains(it->first)) {
            ++it;
            continue;
        }
        const std::string path = path_of(it->first + BRUSH_ENDING);
        if (holds(path, it->second.print)) {
            std::error_code e;
            if (it->second.whole) fs::remove(path, e);
            else move_file(path, free_name(path + ".kept", ""));
            if (e) fail_with(e.value());
        }
        it = written_.erase(it);
    }

    // Their brushes have files of their own now, so they would come in twice the next time.
    while (!taken_.empty()) {
        const fs::path file(taken_.back());
        std::error_code e;
        fs::create_directory(path_of("taken"), e);
        if (e) fail_with(e.value());
        if (is_there(path_of(taken_.back())))
            move_file(path_of(taken_.back()), free_name(path_of("taken/" + file.stem().string()), file.extension().string()));
        taken_.pop_back();
    }
}

}  // namespace files

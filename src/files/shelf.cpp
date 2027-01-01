#include "files/shelf.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <new>
#include <random>
#include <set>

#include "files/format.hpp"
#include "paint/crew.hpp"

namespace files {

namespace {

namespace fs = std::filesystem;
using paint::Entry, paint::Library, paint::Make;

constexpr int VERSION = 1;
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

// The same for one that nobody may look at. Only what is surely not there is none.
bool may_be_there(const std::string& path) {
    std::error_code e;
    return fs::symlink_status(path, e).type() != fs::file_type::not_found;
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
Library::Kept listed_in(const Json& from) {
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

// `sliders` are those of brushes that are not known here.
std::string text_of(const Library::Kept& kept, Json::Object sliders) {
    Json::List sets;
    for (const paint::Set& s : kept.sets) sets.push_back({Json::Object{{"id", {s.id}}, {"name", {s.name}}, {"brushes", list_of(s.brushes)}}});
    // Sliders that stand where the brush itself puts them are left out.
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

// Takes away what an app that was killed had not written to its end. A window that is at it now needs far less than an hour.
void sweep(const std::string& folder) {
    std::error_code e;
    for (fs::directory_iterator it(folder, e), end; !e && it != end; it.increment(e)) {
        std::error_code gone;
        const auto at = it->last_write_time(gone);
        const bool old = !gone && fs::file_time_type::clock::now() - at > std::chrono::hours(1);
        if (old && it->path().filename().string().starts_with(UNDONE)) fs::remove(it->path(), gone);
    }
}

Make make_of(paint::Recipe recipe) { return std::make_shared<const paint::Recipe>(std::move(recipe)); }

const Entry* find(const Library::Kept& in, const std::string& id) {
    const auto it = std::find_if(in.entries.begin(), in.entries.end(), [&](const Entry& e) { return e.id == id; });
    return it == in.entries.end() ? nullptr : &*it;
}

// Makes a brush what it was before, which may be that it is not there.
void put_back(Library::Kept& in, const Library::Kept& before, const std::string& id) {
    std::erase_if(in.entries, [&](const Entry& e) { return e.id == id; });
    if (const Entry* was = find(before, id)) in.entries.push_back(*was);
}

// A library that was made of `all`, and again with what is in the lists of that but not known here: a brush that another
// window is only about to write, one of a newer version, or one whose file cannot be read now. They keep their places.
Library::Kept with_strangers(Library::Kept known, const Library::Kept& all) {
    std::set<std::string> ids;
    for (const Entry& e : known.entries) ids.insert(e.id);
    for (paint::Set& s : known.sets) {
        const auto was = std::find_if(all.sets.begin(), all.sets.end(), [&](const paint::Set& o) { return o.id == s.id; });
        const auto stays = [&](const std::string& id) { return !ids.contains(id) || has(s.brushes, id); };
        if (was != all.sets.end()) s.brushes = woven(was->brushes, s.brushes, stays);
    }
    known.pins = all.pins;
    known.recent = all.recent;
    return known;
}

// How long it takes to pack the pictures of a brush, more or less.
size_t weight_of(const Entry& e) {
    size_t out = 0;
    for (const paint::Picture* p : {&e.brush.make->tip, &e.brush.make->grain})
        if (*p) out += size_t((*p)->w()) * size_t((*p)->h());
    return out;
}

}  // namespace

// While it lives, no other window of the app writes into the folder.
class Shelf::Turn {
public:
    explicit Turn(Shelf& shelf) : shelf_(shelf) {
        std::error_code ignored;  // writing tells why there can be no folder
        fs::create_directories(shelf.folder_, ignored);
        fd_ = ::open(shelf.folder_.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        // An app that hangs must not hold up the others for good, and where a folder cannot be locked it goes without.
        constexpr int TRIES = 500, REST_US = 10'000;
        for (int i = 0; i < TRIES && ::flock(fd_, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK; i++) ::usleep(REST_US);
        if (shelf.now() != shelf.seen_) shelf.news_ = true;
    }
    ~Turn() {
        shelf_.seen_ = shelf_.now();
        if (fd_ >= 0) ::close(fd_);
    }
    Turn(const Turn&) = delete;
    Turn& operator=(const Turn&) = delete;

private:
    Shelf& shelf_;
    int fd_;
};

Shelf::Stamp Shelf::stamp_of(const std::string& path) {
    struct stat s;
    if (::stat(path.c_str(), &s) != 0) return {};
    return {int64_t(s.st_ino), int64_t(s.st_size), int64_t(s.st_ctim.tv_sec), int64_t(s.st_ctim.tv_nsec)};
}

std::string Shelf::usual_folder() {
    if (const char* s = std::getenv("XDG_DATA_HOME"); s && *s == '/') return std::string(s) + "/brushfire/brushes";
    if (const char* s = std::getenv("HOME"); s && *s) return std::string(s) + "/.local/share/brushfire/brushes";
    return "";
}

const Make* Shelf::shipped(const std::string& id) const {
    const auto it = std::find_if(shipped_.begin(), shipped_.end(), [&](const Library::Shipped& s) { return s.id == id; });
    return it == shipped_.end() ? nullptr : &it->make;
}

// Reading

Shelf::Loaded Shelf::load(const std::vector<Library::Shipped>& shipped) {
    shipped_ = shipped;
    written_.clear();
    taken_.clear();
    strangers_.clear();
    // Without a list, the library is as it came.
    there_ = common_ = Library(shipped).kept();
    if (folder_.empty()) return {Library(shipped), {}};
    sweep(folder_);
    std::vector<std::string> faults;
    Library library = read(faults);
    common_ = library.kept();
    return {std::move(library), std::move(faults)};
}

std::optional<Library> Shelf::renewed() {
    if (folder_.empty() || (!news_ && now() == seen_)) return {};
    std::vector<std::string> ignored;
    Library library = read(ignored);
    common_ = library.kept();
    return library;
}

// What library.json says. None if it is not there, or if nothing can be made of it.
std::optional<Json> Shelf::read_list(std::vector<std::string>& faults) {
    const auto fault = [&](const std::string& why) { faults.push_back("Could not open " + std::string(LIST) + ": " + why); };
    listed_.reset();
    unread_.clear();
    keeps_list_ = false;
    if (!may_be_there(path_of(LIST))) return {};
    try {
        const Bytes data = read_file(path_of(LIST));
        listed_ = std::string(data.begin(), data.end());
    } catch (const BadFile& bad) {
        unread_ = bad.what();
        fault(unread_);
        return {};
    }
    try {
        if (listed_->size() > MOST_LIST) throw BadFile("it is too big");
        Json list = parse_json(*listed_);
        const Json* version = list.at("brushfire");
        const double* number = version ? version->as<double>() : nullptr;
        if (!number || !(*number >= 1)) throw BadFile("it is not a list of brushes");
        keeps_list_ = *number > VERSION;
        if (keeps_list_) fault("it was made by a newer version of Brushfire. What can be read is used, and a copy of the file is kept");
        return list;
    } catch (const BadFile& bad) {
        keeps_list_ = true;
        fault(std::string(bad.what()) + ". A copy of it is kept, and your brushes are taken from their files");
        return {};
    }
}

// Reads all that is in the folder. What cannot be read now is as it was known before.
Library Shelf::read(std::vector<std::string>& faults) {
    seen_ = now();  // first, so that what changes from here on is looked at the next time
    news_ = false;
    const std::optional<Json> list = read_list(faults);
    // It is known once all the rest is. There may not be enough memory for that.
    std::optional<std::string> listed = std::exchange(listed_, std::nullopt);

    std::map<std::string, Entry> before, entries;
    for (const Entry& e : there_.entries) before[e.id] = e;
    Kept all = list ? listed_in(*list) : there_;
    for (const paint::Set& s : all.sets)
        for (const std::string& id : s.brushes) {
            const auto was = before.find(id);
            if (const Make* make = shipped(id); make && (list || was == before.end())) entries[id] = {id, paint::fresh(*make), *make};
            else if (was != before.end()) entries[id] = was->second;
        }

    // The files. Some are those of a brush, and others somebody put there.
    const auto fault = [&](const std::string& name, const std::string& why) { faults.push_back("Could not open " + name + ": " + why); };
    std::vector<std::string> names;
    std::error_code e;
    for (fs::directory_iterator it(folder_, e), end; !e && it != end; it.increment(e)) {
        const std::string name = it->path().filename().string();
        std::error_code ignored;
        if (name[0] != '.' && has_ending(name, BRUSH_ENDINGS) && !it->is_directory(ignored)) names.push_back(name);
    }
    if (e && e != std::errc::no_such_file_or_directory) fault(folder_, e.message());
    std::sort(names.begin(), names.end());

    std::set<std::string> used;
    for (const auto* some : {&before, &entries})
        for (const auto& [id, entry] : *some) used.insert(id);
    for (const Library::Shipped& s : shipped_) used.insert(s.id);
    for (const std::string& name : names) used.insert(fs::path(name).stem().string());
    const auto put = [&](const std::string& id, const Make& make, const Make& origin) {
        const auto was = before.find(id);
        entries[id] = {id, was == before.end() ? paint::fresh(make) : paint::adapted(was->second.brush, make), origin};
    };
    const std::map<std::string, Seen> written = std::exchange(written_, {});
    const std::map<std::string, Ids> taken = std::exchange(taken_, {});
    std::vector<Stamp> stamps;
    for (const std::string& name : names) stamps.push_back(stamp_of(path_of(name)));
    const auto known = [&](size_t i) -> const Seen* {
        const std::string stem = fs::path(names[i]).stem().string();
        const auto it = written.find(stem);
        return it != written.end() && names[i] == stem + BRUSH_ENDING && it->second.stamp == stamps[i] ? &it->second : nullptr;
    };
    // Unpacking the pictures takes longest by far. So it is done once for each file, and threads share it.
    std::vector<Found> files(names.size());
    paint::share_out(names.size(), [&](size_t i) {
        if (!known(i) && !taken.contains(names[i])) files[i] = found_in(path_of(names[i]));
    });
    Ids found;
    for (size_t i = 0; i < names.size(); i++) {
        const std::string &name = names[i], stem = fs::path(name).stem().string();
        if (const Seen* same = known(i)) {
            put(stem, same->make, same->origin);
            written_[stem] = *same;
            continue;
        }
        if (const auto it = taken.find(name); it != taken.end()) {
            for (const std::string& id : it->second)
                if (const auto was = before.find(id); was != before.end()) entries[id] = was->second, found.push_back(id);
            taken_.insert(*it);
            continue;
        }
        auto& [box, print, why] = files[i];
        if (!why.empty()) {
            fault(name, why);
            const auto was = before.find(stem), is = entries.find(stem);
            if (was != before.end() && is != entries.end()) is->second = was->second;
            continue;
        }
        for (const std::string& what : box.left_out) faults.push_back(name + ": " + what);
        const bool own = name == stem + BRUSH_ENDING && is_id(stem) && box.name.empty() && box.brushes.size() == 1;
        for (size_t n = 0; n < box.brushes.size(); n++) {
            // A file gives its brushes the same ids in every window, and again if the app is killed before it is put away.
            const std::string id = own ? stem : "found-" + std::to_string(print) + "-" + std::to_string(n + 1);
            if (!own) {
                found.push_back(id);
                taken_[name].push_back(id);
                if (used.contains(id)) continue;
            }
            const Make make = make_of(std::move(box.brushes[n].recipe));
            const Make* ours = shipped(id);
            const Make origin = box.brushes[n].origin ? make_of(std::move(*box.brushes[n].origin)) : ours ? *ours : make;
            put(id, make, origin);
            if (own) written_[id] = {make, origin, print, stamps[i], box.left_out.empty()};
        }
    }
    // Those that were here before keep their places.
    std::erase_if(found, [&](const std::string& id) {
        return std::any_of(all.sets.begin(), all.sets.end(), [&](const paint::Set& s) { return has(s.brushes, id); });
    });
    if (!found.empty()) {
        auto set = std::find_if(all.sets.begin(), all.sets.end(), [](const paint::Set& s) { return s.id == "found"; });
        if (set == all.sets.end()) set = all.sets.insert(set, {"found", "Found"});
        set->brushes.insert(set->brushes.end(), found.begin(), found.end());
    }

    const Json* sliders = list ? list->at("sliders") : nullptr;
    all.entries.clear();
    for (auto& [id, entry] : entries) {
        if (list) {
            entry.brush = paint::fresh(entry.brush.make);
            set_sliders(entry.brush, sliders ? sliders->at(id) : nullptr);
        }
        all.entries.push_back(std::move(entry));
    }
    // Two windows that make new brushes at the same time must not give them the same ids.
    all.next = std::random_device{}();
    Library library = Library::of(all, shipped_);
    there_ = with_strangers(library.kept(), all);
    if (list) strangers_.clear();
    if (const auto* all_of_them = sliders ? sliders->as<Json::Object>() : nullptr)
        for (const auto& [id, some] : *all_of_them)
            if (is_id(id) && !library.find(id)) strangers_.push_back({id, some});
    listed_ = std::move(listed);
    return library;
}

// Writing

// Whether library.json is still the one that this shelf has read or written.
bool Shelf::knows_list() const {
    if (!unread_.empty()) return false;
    if (!may_be_there(path_of(LIST))) return !listed_;
    try {
        const Bytes data = read_file(path_of(LIST));
        return listed_ == std::string(data.begin(), data.end());
    } catch (const BadFile&) { return false; }
}

// A file that holds what this shelf has not seen is not overwritten: it moves to another name. A brush that can be read
// comes up again as a brush of its own.
void Shelf::make_way(const std::string& path, std::optional<size_t> print) {
    std::error_code ignored;
    // A folder stays where it is, and writing there fails.
    if (!is_there(path) || fs::is_directory(fs::symlink_status(path, ignored)) || holds(path, print)) return;
    const fs::path file(path);
    bool readable = false;
    if (file.extension() == BRUSH_ENDING) {
        try { readable = unpack_brushes(read_file(path)).left_out.empty(); } catch (const BadFile&) {}
    }
    move_file(path, readable ? free_name(path_of(file.stem().string() + "-kept"), BRUSH_ENDING) : free_name(path + ".kept", ""));
    news_ |= readable;
}

// A brush of the app that is as it came is in the app, and needs no file.
bool Shelf::needs_file(const Entry& e) const {
    const Make* ours = shipped(e.id);
    return is_id(e.id) && !(ours && *e.brush.make == **ours && *e.origin == **ours);
}

// This library, and what others have changed in the folder since this shelf has looked.
Library::Kept Shelf::with_others(const Kept& mine) {
    if (!knows_list()) {
        std::vector<std::string> ignored;
        read(ignored);
        news_ = true;
    }
    Kept all = together(common_, mine, there_);
    all = with_strangers(Library::of(all, shipped_).kept(), all);
    // What others have made of a brush that was changed here too is not written over. It becomes a brush of its own.
    for (const Entry& e : all.entries) {
        const Entry *theirs = find(there_, e.id), *before = find(common_, e.id);
        const auto seen = written_.find(e.id);
        if (seen != written_.end() && theirs && !is_same(*theirs, e) && !(before && is_same(*before, *theirs))) seen->second.whole = false;
    }
    return all;
}

std::vector<std::string> Shelf::save(const Library& library) {
    if (folder_.empty()) return {};
    const Kept mine = library.kept();
    Kept had, shared;  // the folder, and what it had in common with this library, before anything is written
    std::vector<Entry> brushes;
    std::string why;  // the list cannot be written
    // The list goes first. So another window knows where the brushes belong before their files are there, and so does the next
    // one if the app is ended in the middle of it.
    {
        const Turn turn(*this);
        Kept all = with_others(mine);
        had = there_;
        shared = common_;
        brushes = all.entries;
        try {
            write_list(all);
            there_ = std::move(all);
            common_ = mine;
            drop_files();
        } catch (const BadFile& bad) { why = bad.what(); }
    }

    std::erase_if(brushes, [&](const Entry& e) {
        const auto seen = written_.find(e.id);
        return !needs_file(e) || (seen != written_.end() && *seen->second.make == *e.brush.make && *seen->second.origin == *e.origin);
    });
    // The quick ones first, so that most of them are safe if the app is ended meanwhile.
    std::stable_sort(brushes.begin(), brushes.end(), [](const Entry& a, const Entry& b) { return weight_of(a) < weight_of(b); });
    std::vector<std::string> faults;
    for (const Entry& e : brushes) {
        const auto fault = [&](const std::string& what) {
            faults.push_back("“" + e.brush.make->name + "”: " + what);
            // It is still to be saved, whatever others do until then.
            put_back(there_, had, e.id);
            put_back(common_, shared, e.id);
        };
        try {
            write_brush(e);
        } catch (const BadFile& bad) {
            fault(bad.what());
        } catch (const std::bad_alloc&) {
            fault("there is not enough memory");
        }
        // If the list does not go either, it is not about this brush.
        if (!why.empty() && !faults.empty()) break;
    }
    if (!why.empty()) throw BadFile(why);
    if (faults.empty()) put_away();
    return faults;
}

void Shelf::write_list(const Kept& all) {
    if (!unread_.empty()) throw BadFile(unread_);
    const std::string text = text_of(all, strangers_);
    if (listed_ == text && !keeps_list_) return;
    if (keeps_list_) make_way(path_of(LIST), std::nullopt);
    keeps_list_ = false;
    write_private(path_of(LIST), {reinterpret_cast<const uint8_t*>(text.data()), text.size()});
    listed_ = text;
}

void Shelf::write_brush(const Entry& e) {
    Box box{{}, {{*e.brush.make, {}}}, {}};
    const Make* ours = shipped(e.id);
    if (!(*e.origin == (ours ? **ours : *e.brush.make))) box.brushes[0].origin = *e.origin;
    const Bytes data = pack_brushes(box);  // takes long, so the others may write meanwhile
    const std::string path = path_of(e.id + BRUSH_ENDING);
    const Turn turn(*this);
    const auto seen = written_.find(e.id);
    make_way(path, seen != written_.end() && seen->second.whole ? std::optional(seen->second.print) : std::nullopt);
    write_private(path, data);
    written_[e.id] = {e.brush.make, e.origin, print_of(data), stamp_of(path), true};
}

// Takes away the files of brushes that are gone, or that are as they came with the app again.
void Shelf::drop_files() {
    std::set<std::string> needed;
    for (const Entry& e : there_.entries)
        if (needs_file(e)) needed.insert(e.id);
    for (auto it = written_.begin(); it != written_.end();) {
        const auto& [id, seen] = *it;
        if (needed.contains(id)) {
            ++it;
            continue;
        }
        const std::string path = path_of(id + BRUSH_ENDING);
        const bool same = holds(path, seen.print);
        if (same && seen.whole) {
            std::error_code e;
            fs::remove(path, e);
            if (e) fail_with(e.value());
        } else if (same || find(there_, id)) make_way(path, std::nullopt);  // else another window has changed what is gone here, so it stays
        it = written_.erase(it);
    }
}

// Files that somebody put there. Their brushes have files of their own now, so they would come in twice the next time.
void Shelf::put_away() {
    if (taken_.empty()) return;
    const Turn turn(*this);
    while (!taken_.empty()) {
        const std::string name = taken_.begin()->first;
        const fs::path file(name);
        std::error_code e;
        fs::create_directory(path_of("taken"), e);
        if (e) fail_with(e.value());
        if (is_there(path_of(name))) move_file(path_of(name), free_name(path_of("taken/" + file.stem().string()), file.extension().string()));
        taken_.erase(taken_.begin());
    }
}

}  // namespace files

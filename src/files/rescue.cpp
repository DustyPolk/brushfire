#include "files/rescue.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>

#include "files/letters.hpp"

namespace files {

using namespace paint;

namespace {

// How long it takes at least from one copy to the next. For big ones it is this much for each byte, so that the disk never
// has to take more than a megabyte in a second.
constexpr uint64_t REST_NS = 10'000'000'000, BYTE_NS = 1'000;
// The most tiles that are handed over in one go. Copying them is what the app has to wait for.
constexpr size_t MOST_TILES = 16;

std::vector<std::string> split(const std::string& text, char at) {
    std::vector<std::string> out;
    for (size_t from = 0;;) {
        const size_t to = text.find(at, from);
        out.push_back(text.substr(from, to - from));
        if (to == std::string::npos) return out;
        from = to + 1;
    }
}

bool is_number(const std::string& s) {
    uint64_t n;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), n);
    return error == std::errc() && end == s.data() + s.size();
}

// The number in the name of a process. Empty if it is not such a name.
std::string pid_of(const std::string& name) {
    const auto parts = split(name, '-');
    return parts.size() == 2 && is_number(parts[0]) && is_number(parts[1]) ? parts[0] : "";
}

// The path at the end of a copy.
std::string origin_of(const Bytes& data) {
    uint32_t n;
    if (data.size() < sizeof n) return "";
    const size_t end = data.size() - sizeof n;
    std::memcpy(&n, data.data() + end, sizeof n);
    if (n > end) return "";
    const std::span<const uint8_t> path = std::span(data).subspan(end - n, n);
    return is_utf8(path) ? std::string(path.begin(), path.end()) : "";
}

// When a file was changed. None if there is no such file.
std::optional<Moment> changed_at(const std::string& path) {
    struct stat s;
    if (::stat(path.c_str(), &s) != 0) return {};
    return Moment{s.st_mtim.tv_sec, s.st_mtim.tv_nsec};
}

bool is_newer(const std::string& path, const std::string& than) {
    const auto a = changed_at(path), b = changed_at(than);
    return a && b && *a > *b;
}

// Deletes a copy, and says whether it is gone.
bool drop(const std::string& copy) { return ::unlink(copy.c_str()) == 0 || errno == ENOENT; }

}  // namespace

Rescue::Rescue(std::string folder, int pid, std::string processes) : processes_(std::move(processes)) {
    name_ = name_of(std::to_string(pid));
    if (folder.empty() || name_.empty()) return;
    folder_ = std::move(folder);
    own_ = folder_ + "/" + name_ + ENDING;
}

// What the copy of a running process is called. It goes by when the process began as well, because its number will be used
// again some day. Empty if there is no such process.
std::string Rescue::name_of(const std::string& pid) const {
    std::string told;
    try {
        const Bytes data = read_file(processes_ + "/" + pid + "/stat");
        told.assign(data.begin(), data.end());
    } catch (const BadFile&) { return ""; }
    // The name of the program is in there too. It stands in brackets, and may have anything in it.
    const size_t end = told.rfind(") ");
    if (end == std::string::npos) return "";
    const auto parts = split(told.substr(end + 2), ' ');
    return parts.size() < 20 ? "" : pid + "-" + parts[19];
}

// Making copies

std::optional<uint64_t> Rescue::due(const Drawing& d, uint64_t no, const Camera& camera) const {
    if (folder_.empty() || kept_ == Job::State{no, d.mark(), d.history().changes(), d.at(), camera}) return {};
    return after_ns_;
}

Store& Rescue::packed(uint64_t no) {
    // In another drawing, the same numbers stand for other tiles.
    if (no_ != no) store_ = {};
    no_ = no;
    return store_;
}

std::optional<Job> Rescue::next_job(const Drawing& d, uint64_t no, const Camera& camera, const std::string& path, uint64_t now_ns) {
    const auto when = due(d, no, camera);
    if (!when || now_ns < *when) return {};
    packed(no);
    for (const Reference& r : d.references())
        if (!store_.images.contains(r.id)) store_.images[r.id] = image_of(r);
    Job j;
    bool whole = true;
    for (const Layer& l : d.layers())
        for (Key key : l.sheet.keys()) {
            const Tile* t = l.sheet.tile(0, key);
            const Place at{l.id, key};
            const auto packed = store_.tiles.find(at);
            if (!t || (packed != store_.tiles.end() && packed->second.rev == t->rev)) continue;
            if (j.loose_.size() < MOST_TILES) j.loose_.push_back({at, t->rev, t->pixels});
            else whole = false;
        }
    j.store_ = std::exchange(store_, {});
    // The painting may go on between two jobs, so only the one that finds nothing else missing knows what to write.
    if (whole) j.outline_ = outline_of(d, camera);
    j.state_ = {no, d.mark(), d.history().changes(), d.at(), camera};
    if (!path.empty()) j.origin_ = real_path(path);
    j.file_ = own_;
    j.began_ns_ = now_ns;
    return j;
}

void Job::run() {
    try {
        Packer packer;
        for (const Loose& t : loose_) store_.tiles[t.at] = {t.rev, packer.pack(t.pixels)};
        loose_.clear();
        if (outline_) write();
    } catch (const std::exception& e) { fault_ = e.what(); }
}

void Job::write() {
    Bytes data = filled(*outline_, store_);
    data.insert(data.end(), origin_.begin(), origin_.end());
    const uint32_t n = uint32_t(origin_.size());
    data.resize(data.size() + sizeof n);
    std::memcpy(data.data() + data.size() - sizeof n, &n, sizeof n);
    size_ = data.size();
    // Tiles and images that are gone from the drawing are not needed any more.
    std::set<Place> tiles;
    for (const auto& l : outline_->layers)
        for (Key key : l.keys) tiles.insert({l.id, key});
    std::erase_if(store_.tiles, [&](const auto& t) { return !tiles.contains(t.first); });
    std::set<uint64_t> images;
    for (const auto& r : outline_->refs) images.insert(r.id);
    std::erase_if(store_.images, [&](const auto& i) { return !images.contains(i.first); });
    write_private(file_, data);
}

std::optional<std::string> Rescue::take(Job j) {
    // Another drawing may have been saved in the meantime.
    no_ = j.state_.no;
    store_ = std::move(j.store_);
    if (!j.outline_ && j.fault_.empty()) return {};
    after_ns_ = j.began_ns_ + std::max(REST_NS, j.size_ * BYTE_NS);
    if (!j.fault_.empty()) {
        if (std::exchange(told_, true)) return {};
        return j.fault_;
    }
    told_ = false;
    if (former_ && former_->first == j.state_.no) drop_former();
    kept_ = j.state_;
    return {};
}

void Rescue::drop_former() {
    if (former_ && drop(former_->second)) former_.reset();
}

void Rescue::forget() {
    drop_former();
    if (kept_ && drop(own_)) kept_.reset();
}

// Bringing back what was left behind

std::optional<Found> Rescue::find(const std::string& path) const {
    std::string fault;
    for (const Left& l : left_behind()) {
        Bytes data;
        try { data = read_file(l.file); } catch (const BadFile&) { continue; }
        std::string origin = origin_of(data);
        if (!origin.empty() && is_newer(origin, l.file)) origin.clear();
        const bool by_hand = !path.empty() && real_path(l.file) == path;
        if (!path.empty() && origin != path && !by_hand) continue;
        if (l.tried && !by_hand) {
            fault = "the last try failed. It is still in " + folder_;
            continue;
        }
        const std::string copy = l.file.substr(0, l.file.size() - ENDING.size()) + "." + name_ + ENDING;
        if (std::rename(l.file.c_str(), copy.c_str()) != 0) {
            // If it is gone, an app that was started at the same time was faster.
            if (errno != ENOENT) fault = std::strerror(errno);
            continue;
        }
        try {
            Opened o = unpack(data);
            return Found{std::move(o.drawing), o.camera, std::move(origin), copy};
        } catch (const BadFile& e) { fault = e.what(); }
        // Nothing ended over this one.
        if (std::rename(copy.c_str(), l.file.c_str()) != 0) fault = std::strerror(errno);
    }
    if (!fault.empty()) throw BadFile(fault);
    return {};
}

// The copies whose apps are gone, the latest one first.
std::vector<Rescue::Left> Rescue::left_behind() const {
    std::vector<Left> out;
    if (folder_.empty()) return out;
    std::error_code error;
    for (std::filesystem::directory_iterator i(folder_, error), end; !error && i != end; i.increment(error)) {
        const std::string name = i->path().filename().string();
        // Half of a copy, whose app was ended while it wrote.
        if (name.starts_with(UNDONE)) {
            const std::string pid = pid_of(name.substr(UNDONE.size()));
            if (!pid.empty() && name_of(pid).empty()) drop(i->path().string());
        }
        if (name.starts_with(".") || !name.ends_with(ENDING)) continue;
        const auto names = split(name.substr(0, name.size() - ENDING.size()), '.');
        // Somebody may have put other files here.
        const std::string pid = pid_of(names.back());
        if (pid.empty() || name_of(pid) == names.back()) continue;
        const std::string file = folder_ + "/" + name;
        if (const auto at = changed_at(file)) out.push_back({file, *at, names.size() > 1});
    }
    std::stable_sort(out.begin(), out.end(), [](const Left& a, const Left& b) { return a.at > b.at; });
    return out;
}

std::vector<std::string> Rescue::left_brushes() const {
    std::vector<std::string> out;
    std::error_code error;
    for (std::filesystem::directory_iterator i(folder_, error), end; !error && i != end; i.increment(error)) {
        const std::string stem = i->path().stem().string(), pid = pid_of(stem);
        if (i->path().extension() == BRUSH_ENDING && !pid.empty() && name_of(pid) != stem) out.push_back(i->path().string());
    }
    return out;
}

void Rescue::brought_back(const std::string& copy, uint64_t no) {
    forget();
    former_ = {no, copy};
}

}  // namespace files

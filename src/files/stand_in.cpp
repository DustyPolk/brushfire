// Reads and writes brushes until what does it in earnest is there. It keeps names and settings, but no pictures.
#include <cstdlib>
#include <filesystem>
#include <sstream>

#include "files/images.hpp"
#include "files/shelf.hpp"

namespace files {

using namespace paint;

namespace {

constexpr const char* FIRST = "Brushes, as the stand-in writes them";

Bytes bytes_of(const std::string& text) { return Bytes(text.begin(), text.end()); }
std::string text_of(std::span<const uint8_t> data) { return std::string(data.begin(), data.end()); }

// Every line has a word and what goes with it.
void put(std::ostream& out, const std::string& word, std::string rest) {
    for (char& c : rest)
        if (c == '\n') c = ' ';
    out << word << ' ' << rest << '\n';
}
bool get(std::istream& in, std::string& word, std::string& rest) {
    std::string line;
    if (!std::getline(in, line)) return false;
    const size_t cut = line.find(' ');
    word = line.substr(0, cut);
    rest = cut == std::string::npos ? "" : line.substr(cut + 1);
    return true;
}

void put(std::ostream& out, const Recipe& r) {
    put(out, "name", r.name);
    put(out, "maker", r.maker);
    put(out, "note", r.note);
    char number[32];
    for (const Setting& s : settings()) {
        std::snprintf(number, sizeof number, "%.9g", double(s.get(r)));
        put(out, s.key, number);
    }
    out << "end\n";
}
Recipe get_recipe(std::istream& in) {
    Recipe r;
    for (std::string word, rest; get(in, word, rest) && word != "end";) {
        if (word == "name") r.name = rest;
        else if (word == "maker") r.maker = rest;
        else if (word == "note") r.note = rest;
        else if (const Setting* s = setting(word)) s->set(r, std::strtof(rest.c_str(), nullptr));
    }
    return r;
}

std::istringstream opened(std::span<const uint8_t> data) {
    std::istringstream in(text_of(data));
    std::string first;
    if (!std::getline(in, first) || first != FIRST) throw BadFile("there are no brushes in it");
    return in;
}

}  // namespace

Bytes pack_brushes(const Box& box) {
    std::ostringstream out;
    out << FIRST << '\n';
    if (!box.name.empty()) put(out, "set", box.name);
    for (const Kept& k : box.brushes) {
        out << "brush\n";
        put(out, k.recipe);
        if (!k.origin) continue;
        out << "origin\n";
        put(out, *k.origin);
    }
    return bytes_of(out.str());
}

Box unpack_brushes(std::span<const uint8_t> data) {
    std::istringstream in = opened(data);
    Box box;
    for (std::string word, rest; get(in, word, rest);) {
        if (word == "set") box.name = rest;
        if (word == "brush") box.brushes.push_back({get_recipe(in), {}});
        if (word == "origin" && !box.brushes.empty()) box.brushes.back().origin = get_recipe(in);
    }
    return box;
}

Box open_brushes(std::span<const uint8_t> data, const std::string& name) {
    if (text_of(data).starts_with(FIRST)) return unpack_brushes(data);
    // The dark parts of a picture paint, and those that can be seen through do not.
    const Image image = decode_image(data).image;
    std::vector<uint8_t> gray;
    for (size_t i = 0; i + 3 < image.pixels.size(); i += 4) gray.push_back(uint8_t((255 - image.pixels[i + 1]) * image.pixels[i + 3] / 255));
    Recipe r;
    r.name = name;
    r.tip = picture_of(image.w, image.h, std::move(gray), name);
    return {"", {{r, {}}}, {}};
}

Box load_brushes(const std::string& path) { return open_brushes(read_file(path), std::filesystem::path(path).stem().string()); }

std::string Shelf::usual_folder() {
    if (const char* s = std::getenv("XDG_DATA_HOME"); s && *s) return std::string(s) + "/brushfire/brushes";
    if (const char* s = std::getenv("HOME"); s && *s) return std::string(s) + "/.local/share/brushfire/brushes";
    return "";
}

Shelf::Loaded Shelf::load(const std::vector<Library::Shipped>& shipped) {
    std::error_code error;
    const std::string path = folder_ + "/library.txt";
    if (folder_.empty() || !std::filesystem::exists(path, error)) return {Library(shipped), {}};
    std::istringstream in = opened(read_file(path));
    Library::Kept kept;
    for (std::string word, rest; get(in, word, rest);) {
        if (word == "brush" || word == "built") kept.entries.push_back({.id = rest, .brush = {}, .origin = {}, .built_in = word == "built"});
        if (word == "recipe") kept.entries.back().brush = fresh(std::make_shared<const Recipe>(get_recipe(in)));
        if (word == "origin") kept.entries.back().origin = std::make_shared<const Recipe>(get_recipe(in));
        if (word == "sliders") {
            Brush& b = kept.entries.back().brush;
            std::istringstream(rest) >> b.size >> b.opacity >> b.smooth >> b.hard >> b.flow;
        }
        if (word == "set") kept.sets.push_back({rest, "", {}});
        if (word == "called") kept.sets.back().name = rest;
        if (word == "holds") kept.sets.back().brushes.push_back(rest);
        if (word == "pin") kept.pins.push_back(rest);
        if (word == "recent") kept.recent.push_back(rest);
        if (word == "removed") kept.removed.push_back(rest);
    }
    return {Library::of(std::move(kept), shipped), {}};
}

void Shelf::save(const Library& library) {
    if (folder_.empty()) return;
    const Library::Kept kept = library.kept();
    std::ostringstream out;
    out << FIRST << '\n';
    for (const Entry& e : kept.entries) {
        put(out, e.built_in ? "built" : "brush", e.id);
        out << "recipe\n";
        put(out, *e.brush.make);
        out << "origin\n";
        put(out, *e.origin);
        const Brush& b = e.brush;
        out << "sliders " << b.size << ' ' << b.opacity << ' ' << b.smooth << ' ' << b.hard << ' ' << b.flow << '\n';
    }
    for (const Set& s : kept.sets) {
        put(out, "set", s.id);
        put(out, "called", s.name);
        for (const std::string& id : s.brushes) put(out, "holds", id);
    }
    for (const std::string& id : kept.pins) put(out, "pin", id);
    for (const std::string& id : kept.recent) put(out, "recent", id);
    for (const std::string& id : kept.removed) put(out, "removed", id);
    write_private(folder_ + "/library.txt", bytes_of(out.str()));
}

}  // namespace files

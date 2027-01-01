// Drawings to put into files.
#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>

#include "files/format.hpp"
#include "files/images.hpp"

namespace samples {

using namespace paint;

inline const Brush INK{basic(Tool::Ink), 12, 1, 0};
inline const Brush PENCIL{basic(Tool::Pencil), 30, 0.8f, 0};

inline void line(Drawing& d, Brush brush, uint32_t color, Point from, Point to) {
    d.press(brush, color, 1, {from.x, from.y, 1.0f, 0, 1'000'000'000});
    d.follow({to.x, to.y, 1.0f, 0, 1'020'000'000});
    d.lift();
}

// Something on tiles all around the origin, and far out, on layers of all kinds.
inline Drawing sample() {
    Drawing d;
    line(d, INK, 0x2040ff, {-300, -200}, {400, 300});
    d.add_layer();
    line(d, PENCIL, 0x80a010, {-100, 350}, {300, -250});
    d.fade_layer(0.35f);
    d.rename_layer(d.layer().id, "Weiß, 線 “x”");
    d.add_layer();
    d.toggle_layer(d.layer().id);
    d.add_layer();
    line(d, INK, 0, {-50'000, 80'000}, {-49'900, 80'010});
    d.choose(d.layers()[1].id);
    return d;
}

inline files::Bytes tiny_png(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    files::Bytes px;
    for (int i = 0; i < 16; i++) px.insert(px.end(), {r, g, b, a});
    return files::encode_png(4, 4, px);
}

inline uint32_t version_of(const files::Bytes& file) { return file[8]; }

// Why something is refused, or nothing if it is not.
template <class F> std::string fault(F&& f) {
    try { f(); } catch (const files::BadFile& bad) { return bad.what(); }
    return "";
}

// A folder that is gone when the test is over.
struct Folder {
    std::string path;
    Folder() {
        std::string name = (std::filesystem::temp_directory_path() / "brushfire-test-XXXXXX").string();
        path = ::mkdtemp(name.data());
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    ~Folder() {
        std::error_code e;
        std::filesystem::remove_all(path, e);
    }
    std::string operator/(const std::string& name) const { return path + "/" + name; }
};

}  // namespace samples

// Brushes of GIMP. A .gbr file has one picture, and a .gih file has several that take turns.
//
// How they are stored is written down in `devel-docs/gbr.txt` and `devel-docs/gih.txt` of GIMP.
#include <algorithm>
#include <charconv>

#include "files/big_endian.hpp"
#include "files/brushes.hpp"
#include "files/format.hpp"
#include "files/letters.hpp"

namespace files {

using namespace paint;

namespace {

constexpr uint32_t MARK = 0x47494d50;  // "GIMP"
constexpr uint32_t OLD_HEAD = 20, HEAD = 28;
constexpr uint32_t LONGEST_SIDE = 1 << 15;

[[noreturn]] void damaged() { throw BadFile("it is damaged"); }

// All that a .gbr file holds, and each picture of a .gih file.
struct Cell {
    uint32_t w, h, bytes, spacing;
    std::span<const uint8_t> name, pixels;
};
Cell cell_in(BigEndian in) {
    const uint32_t head = in.u32(), version = in.u32();
    Cell c{};
    c.w = in.u32();
    c.h = in.u32();
    c.bytes = in.u32();
    c.spacing = 25;  // which GIMP takes for version 1, where it is not said
    if (version < 1 || version > 3) throw BadFile("it is of a version of GIMP that is not known here");
    if (version > 1) {
        if (in.u32() != MARK) damaged();
        c.spacing = in.u32();
    }
    const uint32_t least = version > 1 ? HEAD : OLD_HEAD;
    if (head < least || c.w < 1 || c.h < 1 || c.w > LONGEST_SIDE || c.h > LONGEST_SIDE) damaged();
    if (c.bytes != 1 && c.bytes != 4) throw BadFile("it has a picture of a kind that is not known here");
    c.name = in.take(head - least);
    c.pixels = in.take(uint64_t(c.w) * c.h * c.bytes);
    return c;
}

// Before the pictures of a .gih file are two lines: its name, and how many pictures there are, with how they take turns.
struct Lines {
    std::span<const uint8_t> name;
    int count = 0;
    size_t end = 0;  // where the first picture begins. 0 if these are no such lines
};
Lines lines_in(std::span<const uint8_t> data) {
    Lines l;
    const auto first = std::find(data.begin(), data.end(), '\n');
    if (first == data.end()) return l;
    const auto second = std::find(first + 1, data.end(), '\n');
    if (second == data.end()) return l;
    const std::string line(first + 1, second);
    if (std::from_chars(line.data(), line.data() + line.size(), l.count).ec != std::errc()) return l;
    l.name = data.first(size_t(first - data.begin()));
    l.end = size_t(second - data.begin()) + 1;
    return l;
}

bool has_mark(std::span<const uint8_t> data) { return data.size() > HEAD && BigEndian(data.subspan(OLD_HEAD)).u32() == MARK; }

// A zero ends a name.
std::string text(std::span<const uint8_t> name) {
    const auto end = std::find(name.begin(), name.end(), 0);
    return as_name({reinterpret_cast<const char*>(name.data()), size_t(end - name.begin())});
}

}  // namespace

bool is_gimp(std::span<const uint8_t> data) {
    if (has_mark(data)) return true;
    if (const Lines l = lines_in(data); l.end > 0) return has_mark(data.subspan(l.end));
    // Version 1 has no mark, so all of its numbers have to fit to each other.
    try {
        BigEndian in(data);
        const uint32_t head = in.u32(), version = in.u32();
        return version == 1 && head + cell_in(BigEndian(data)).pixels.size() == data.size();
    } catch (const BadFile&) { return false; }
}

Box from_gimp(std::span<const uint8_t> data, const std::string& name) {
    const Lines lines = has_mark(data) ? Lines{} : lines_in(data);
    const Cell c = cell_in(BigEndian(data.subspan(lines.end)));
    Box out;
    Recipe r;
    for (const std::string& known : {text(lines.name), text(c.name), name}) {
        r.name = known;
        if (!known.empty()) break;
    }
    std::vector<uint8_t> gray(size_t(c.w) * c.h);
    for (size_t i = 0; i < gray.size(); i++) gray[i] = c.pixels[i * c.bytes + c.bytes - 1];  // the last of four is the alpha
    r.tip = picture_of(c.w, c.h, std::move(gray), r.name, BIGGEST_TIP);
    r.size = float(std::max(c.w, c.h));
    r.spacing = float(c.spacing) / 100;
    if (r.size > 500) out.left_out.push_back("Sizes above 500 px were left out");
    if (c.bytes == 4) out.left_out.push_back("Its colors: it paints with the color that is chosen");
    if (lines.count > 1) {
        out.left_out.push_back("All but the first of its " + std::to_string(lines.count) + " pictures were left out. In GIMP they take turns");
    }
    for (const Setting& s : settings()) s.set(r, s.get(r));
    out.brushes.push_back({std::move(r), {}});
    return out;
}

}  // namespace files

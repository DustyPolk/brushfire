#include "look/font.hpp"

#include <plutovg.h>

#include <algorithm>
#include <span>

namespace look {

namespace {

// A corner of a letter, or a place that its outline bends towards.
struct Dot {
    double x, y;
    bool on;
};

Dot halfway(Dot a, Dot b) { return {(a.x + b.x) / 2, (a.y + b.y) / 2, true}; }

// Goes around one contour. Between two places to bend towards there is a corner that is not written down.
void trace(std::span<const Dot> dots, plutovg_path* out) {
    const size_t n = dots.size(), skip = dots[0].on ? 1 : 0;
    const Dot start = dots[0].on ? dots[0] : halfway(dots[n - 1], dots[0]);
    auto quad = [&](Dot b, Dot to) { plutovg_path_quad_to(out, float(b.x), float(b.y), float(to.x), float(to.y)); };
    plutovg_path_move_to(out, float(start.x), float(start.y));
    const Dot* bend = nullptr;
    for (size_t i = 0; i < n; i++) {
        const Dot& d = dots[(i + skip) % n];
        if (bend) quad(*bend, d.on ? d : halfway(*bend, d));
        else if (d.on) plutovg_path_line_to(out, float(d.x), float(d.y));
        bend = d.on ? nullptr : &d;
    }
    if (bend) quad(*bend, start);
    plutovg_path_close(out);
}

void append(std::string& to, char32_t c) {
    if (c < 0x80) to += char(c);
    else if (c < 0x800) (to += char(0xc0 | c >> 6)) += char(0x80 | (c & 63));
    else if (c < 0x10000) ((to += char(0xe0 | c >> 12)) += char(0x80 | (c >> 6 & 63))) += char(0x80 | (c & 63));
    else (((to += char(0xf0 | c >> 18)) += char(0x80 | (c >> 12 & 63))) += char(0x80 | (c >> 6 & 63))) += char(0x80 | (c & 63));
}

}  // namespace

std::vector<char32_t> letters_of(std::string_view text) {
    std::vector<char32_t> out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        const uint8_t first = uint8_t(text[i++]);
        const int more = first < 0x80 ? 0 : first >= 0xc2 && first < 0xe0 ? 1 : first >= 0xe0 && first < 0xf0 ? 2 : first >= 0xf0 && first < 0xf5 ? 3 : -1;
        if (more <= 0) {
            out.push_back(more == 0 ? first : 0xfffd);
            continue;
        }
        char32_t c = first & (0x3f >> more);
        int got = 0;
        for (; got < more && i < text.size() && (uint8_t(text[i]) & 0xc0) == 0x80; got++) c = c << 6 | (uint8_t(text[i++]) & 63);
        const bool fits = got == more && c >= (more == 1 ? 0x80u : more == 2 ? 0x800u : 0x10000u) && c <= 0x10ffff && (c < 0xd800 || c > 0xdfff);
        out.push_back(fits ? c : 0xfffd);
    }
    return out;
}

Font::Font(std::vector<uint8_t> data) : data_(std::move(data)) {
    const uint32_t kind = u32(0);
    if (kind != 0x00010000 && kind != 0x74727565) throw BadFont("is not a TrueType font");
    const size_t head = table("head");
    em_ = u16(head + 18);
    wide_ = u16(head + 50) != 0;
    widths_ = u16(table("hhea") + 34);
    if (em_ < 16 || widths_ == 0) throw BadFont("is damaged");
    hmtx_ = table("hmtx");
    loca_ = table("loca");
    glyf_ = table("glyf");
    cmap_ = letter_table(table("cmap"));
}

size_t Font::table(const char* name) const {
    uint32_t want = 0;
    for (int i = 0; i < 4; i++) want = want << 8 | uint8_t(name[i]);
    for (size_t i = 0; i < u16(4); i++)
        if (u32(12 + i * 16) == want) return u32(12 + i * 16 + 8);
    throw BadFont("has no table \"" + std::string(name) + "\"");
}

// The table that leads from the common Unicode letters to the shapes of the font.
size_t Font::letter_table(size_t cmap) const {
    for (size_t i = 0; i < u16(cmap + 2); i++) {
        const size_t entry = cmap + 4 + i * 8, at = cmap + u32(entry + 4);
        const uint32_t platform = u16(entry);
        if ((platform == 0 || (platform == 3 && u16(entry + 2) == 1)) && u16(at) == 4) return at;
    }
    throw BadFont("does not say which letter is which");
}

uint32_t Font::glyph(char32_t letter) const {
    if (letter > 0xffff) return 0;
    const uint32_t c = letter;
    // Runs of letters: where each ends, where it begins, and how to get from its letters to their shapes.
    const size_t runs = u16(cmap_ + 6) / 2, ends = cmap_ + 14, starts = ends + runs * 2 + 2, shifts = starts + runs * 2, lists = shifts + runs * 2;
    for (size_t i = 0; i < runs; i++) {
        if (u16(ends + i * 2) < c) continue;
        const uint32_t start = u16(starts + i * 2), shift = u16(shifts + i * 2), list = u16(lists + i * 2);
        if (start > c) return 0;
        if (list == 0) return (c + shift) & 0xffff;
        const uint32_t g = u16(lists + i * 2 + list + (c - start) * 2);
        return g == 0 ? 0 : (g + shift) & 0xffff;
    }
    return 0;
}

double Font::advance(uint32_t glyph) const { return u16(hmtx_ + size_t(std::min(glyph, widths_ - 1)) * 4); }

double Font::width(std::string_view text, double size) const {
    double w = 0;
    for (char32_t c : letters_of(text)) w += advance(glyph(c));
    return w * size / em_;
}

std::string Font::fit(std::string_view text, double size, double width) const {
    if (this->width(text, size) <= width) return std::string(text);
    const double room = width - this->width("…", size);
    std::string out;
    double w = 0;
    for (char32_t c : letters_of(text)) {
        w += advance(glyph(c)) * size / em_;
        if (w > room) break;
        append(out, c);
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
    return out + "…";
}

std::vector<std::string> Font::wrap(std::string_view text, double size, double width) const {
    std::vector<std::string> out{""};
    std::string word;
    // Puts the word behind the ones that are there, or on a line of its own if it does not fit any more.
    auto put = [&] {
        std::string& line = out.back();
        const std::string more = line.empty() ? word : line + " " + word;
        if (line.empty() || this->width(more, size) <= width) line = more;
        else out.push_back(word);
        word.clear();
    };
    for (char32_t c : letters_of(text)) {
        const bool ends = c <= ' ';
        std::string more = word;
        if (!ends) append(more, c);
        // A word that is too long for any line is broken.
        if (!word.empty() && (ends || this->width(more, size) > width)) put();
        if (!ends) append(word, c);
    }
    if (!word.empty()) put();
    return out;
}

void Font::outline(std::string_view text, double x, double y, double size, plutovg_path* out) const {
    const double k = size / em_;
    for (char32_t c : letters_of(text)) {
        const uint32_t g = glyph(c);
        shape(g, {k, 0, 0, -k, x, y}, 0, out);
        x += advance(g) * k;
    }
}

void Font::shape(uint32_t glyph, const Fit& fit, int depth, plutovg_path* out) const {
    const size_t i = glyph;
    const size_t from = wide_ ? u32(loca_ + i * 4) : u16(loca_ + i * 2) * 2, to = wide_ ? u32(loca_ + i * 4 + 4) : u16(loca_ + i * 2 + 2) * 2;
    if (to <= from) return;  // a space has no shape
    const size_t at = glyf_ + from;
    const int count = int(i16(at));
    if (count > 0) contours(at + 10, uint32_t(count), fit, out);
    if (count < 0 && depth < 4) parts(at + 10, fit, depth, out);
}

// A letter that is made of others, as `é` is.
void Font::parts(size_t at, const Fit& fit, int depth, plutovg_path* out) const {
    for (int i = 0; i < 16; i++) {
        const uint32_t flags = u16(at), part = u16(at + 2);
        const bool wide = flags & 1;
        at += 4;
        double dx = wide ? i16(at) : i8(at), dy = wide ? i16(at + 2) : i8(at + 1);
        at += wide ? 4 : 2;
        double a = 1, b = 0, c = 0, d = 1;
        if (flags & 0x08) {
            a = d = part_of(at);
            at += 2;
        } else if (flags & 0x40) {
            a = part_of(at), d = part_of(at + 2);
            at += 4;
        } else if (flags & 0x80) {
            a = part_of(at), b = part_of(at + 2), c = part_of(at + 4), d = part_of(at + 6);
            at += 8;
        }
        // Parts that are lined up by their corners instead of by a distance are rare, and left where they are.
        if (!(flags & 2)) dx = dy = 0;
        shape(part, {fit.a * a + fit.c * b, fit.b * a + fit.d * b, fit.a * c + fit.c * d, fit.b * c + fit.d * d,
                     fit.a * dx + fit.c * dy + fit.x, fit.b * dx + fit.d * dy + fit.y},
              depth + 1, out);
        if (!(flags & 0x20)) return;
    }
}

void Font::contours(size_t ends, uint32_t count, const Fit& fit, plutovg_path* out) const {
    const size_t n = u16(ends + count * 2 - 2) + 1;
    // Behind the ends of the contours are instructions for fitting the letter to a grid, which are not followed.
    size_t at = ends + count * 2 + 2 + u16(ends + count * 2);
    std::vector<uint8_t> flags;
    flags.reserve(n + 255);
    while (flags.size() < n) {
        const uint8_t flag = uint8_t(u8(at++));
        flags.push_back(flag);
        if (flag & 8) flags.insert(flags.end(), u8(at++), flag);
    }
    std::vector<Dot> dots(n);
    double x = 0, y = 0;
    for (size_t i = 0; i < n; i++) dots[i] = {x += step(at, flags[i] & 2, flags[i] & 16), 0, (flags[i] & 1) != 0};
    for (size_t i = 0; i < n; i++) {
        y += step(at, flags[i] & 4, flags[i] & 32);
        dots[i] = {fit.a * dots[i].x + fit.c * y + fit.x, fit.b * dots[i].x + fit.d * y + fit.y, dots[i].on};
    }
    size_t start = 0;
    for (size_t i = 0; i < count; i++) {
        const size_t end = std::min<size_t>(u16(ends + i * 2) + 1, n);
        if (end > start + 1) trace(std::span(dots).subspan(start, end - start), out);
        start = std::max(start, end);
    }
}

// The way to the next dot, which takes one byte, two, or none if it is 0.
double Font::step(size_t& at, bool brief, bool flag) const {
    if (brief) {
        const double d = u8(at++);
        return flag ? d : -d;
    }
    if (flag) return 0;
    at += 2;
    return i16(at - 2);
}

}  // namespace look

// The shapes of letters out of a TrueType font.
//
// Whatever a broken font says, reading past its end gives zeros, so the worst that it can do is look bad.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

struct plutovg_path;

namespace look {

struct BadFont : std::runtime_error {
    using runtime_error::runtime_error;
};

// The letters of a text in UTF-8. What is none stands as U+FFFD.
std::vector<char32_t> letters_of(std::string_view text);

class Font {
public:
    // Throws BadFont.
    explicit Font(std::vector<uint8_t> data);

    double width(std::string_view text, double size) const;
    // The text, or as much of its beginning as fits, with dots to show that there is more.
    std::string fit(std::string_view text, double size, double width) const;
    // The text in as many lines as it takes so that none is wider than this. They end between words, if they can.
    std::vector<std::string> wrap(std::string_view text, double size, double width) const;
    // Adds the outlines of a line of text that starts at (x, y), on the line that the letters stand on.
    void outline(std::string_view text, double x, double y, double size, plutovg_path* out) const;

private:
    // Where a letter goes, and how it is stretched and slanted.
    struct Fit {
        double a, b, c, d, x, y;
    };
    uint32_t u8(size_t at) const { return at < data_.size() ? data_[at] : 0; }
    uint32_t u16(size_t at) const { return u8(at) << 8 | u8(at + 1); }
    uint32_t u32(size_t at) const { return u16(at) << 16 | u16(at + 2); }
    double i16(size_t at) const { return int16_t(u16(at)); }
    double i8(size_t at) const { return int8_t(u8(at)); }
    double part_of(size_t at) const { return i16(at) / 16384; }  // a number with 14 bits behind the point

    size_t table(const char* name) const;
    size_t letter_table(size_t cmap) const;
    uint32_t glyph(char32_t letter) const;  // 0 is the box for letters that the font does not have
    double advance(uint32_t glyph) const;   // to the next letter, in the font's units
    void shape(uint32_t glyph, const Fit& fit, int depth, plutovg_path* out) const;
    void parts(size_t at, const Fit& fit, int depth, plutovg_path* out) const;
    void contours(size_t ends, uint32_t count, const Fit& fit, plutovg_path* out) const;
    double step(size_t& at, bool brief, bool flag) const;

    std::vector<uint8_t> data_;
    size_t glyf_ = 0, loca_ = 0, hmtx_ = 0, cmap_ = 0;
    bool wide_ = false;    // whether the places of the letters are 32-bit numbers and not 16-bit ones
    uint32_t widths_ = 0;  // so many letters have a width of their own; the rest are as wide as the last of them
    double em_ = 0;        // the font's units to the size of the text
};

}  // namespace look

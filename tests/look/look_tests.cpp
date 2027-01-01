// Colors and their places on the wheel, letters, and what boards do with pixels.
#include <plutovg.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

#include "doctest.h"
#include "look/color.hpp"
#include "look/icons.hpp"

using namespace look;

namespace {

constexpr Wheel WHEEL{100, 120, 86, 73, 70};
constexpr Hsv RED{0, 1, 1};

void put(std::vector<uint8_t>& to, uint32_t v, int bytes) {
    while (bytes-- > 0) to.push_back(uint8_t(v >> (bytes * 8)));
}

// A font with a box for missing letters and an `A` that is a block, 100 units to an em.
std::vector<uint8_t> tiny_font() {
    using Bytes = std::vector<uint8_t>;
    Bytes head(54, 0), hhea(36, 0);
    head[19] = 100;
    hhea[35] = 2;
    const Bytes hmtx{0, 50, 0, 0, 0, 60, 0, 0};
    // One run from A to A, and the last one that every table ends with.
    const Bytes cmap{0, 0, 0, 1, 0, 3, 0, 1, 0, 0, 0, 12, 0, 4, 0, 32, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0x41, 0xff, 0xff, 0, 0, 0, 0x41, 0xff, 0xff, 0xff, 0xc0, 0, 1, 0, 0, 0, 0};
    // Across: 10, +40, 0, -40. Up: 0, 0, +70, 0.
    const Bytes glyf{0, 1, 0, 10, 0, 0, 0, 50, 0, 70, 0, 3, 0, 0, 1, 1, 1, 1, 0, 10, 0, 40, 0, 0, 0xff, 0xd8, 0, 0, 0, 0, 0, 70, 0, 0};
    const Bytes loca{0, 0, 0, 0, 0, uint8_t(glyf.size() / 2)};
    const std::pair<const char*, const Bytes*> tables[] = {{"head", &head}, {"hhea", &hhea}, {"hmtx", &hmtx}, {"cmap", &cmap}, {"loca", &loca}, {"glyf", &glyf}};
    Bytes out{0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 0, 0};
    uint32_t at = 12 + 6 * 16;
    for (const auto& [name, data] : tables) {
        for (int i = 0; i < 4; i++) out.push_back(uint8_t(name[i]));
        put(out, 0, 4);
        put(out, at, 4);
        put(out, uint32_t(data->size()), 4);
        at += uint32_t(data->size());
    }
    for (const auto& t : tables)
        for (uint8_t b : *t.second) out.push_back(b);
    return out;
}

uint32_t lit(const Board& b, int x, int y) { return b.pixels[size_t(y * b.w + x)] >> 24; }

}  // namespace

TEST_CASE("a colour on the wheel is the same colour when it is read back") {
    int other = 0;
    for (uint32_t r = 0; r < 18; r++)
        for (uint32_t g = 0; g < 18; g++)
            for (uint32_t b = 0; b < 18; b++) {
                const uint32_t rgb = r * 15 << 16 | g * 15 << 8 | b * 15;
                other += Hsv::of(rgb, RED).rgb() != rgb;
            }
    CHECK(other == 0);
}

TEST_CASE("greys keep the hue that was chosen") {
    const Hsv blue{0.66, 0.5, 0.5};
    CHECK(Hsv::of(0x808080, blue).h == 0.66);
    CHECK(Hsv::of(0, blue) == Hsv{0.66, 0.5, 0});
}

TEST_CASE("every colour has its place in the triangle") {
    for (uint32_t i = 0; i < 216; i++) {
        const uint32_t rgb = i / 36 * 51 << 16 | i / 6 % 6 * 51 << 8 | i % 6 * 51;
        const Hsv c = Hsv::of(rgb, RED);
        const At p = WHEEL.place_of(c);
        CHECK(WHEEL.depth(p.x, p.y) > -0.001);
        CHECK(WHEEL.color_at(c.h, p.x, p.y).rgb() == rgb);
    }
}

TEST_CASE("the corners of the triangle are the hue, white and black") {
    // Far beyond a corner the corner itself is the nearest place.
    CHECK(WHEEL.color_at(0, 500, 120).rgb() == 0xff0000);
    CHECK(WHEEL.color_at(0, -200, -400).rgb() == 0xffffff);
    CHECK(WHEEL.color_at(0, -200, 640).rgb() == 0);
}

TEST_CASE("a hue is found again where the ring shows it") {
    for (int i = 0; i < 24; i++) {
        const At p = WHEEL.place_of_hue(i / 24.0);
        CHECK(std::abs(WHEEL.hue_at(p.x, p.y) - i / 24.0) < 0.000001);
    }
    // Yellow is below red on the right, and blue at the top left, the way painters' programs have it.
    CHECK(WHEEL.hue_at(180, 200) < 0.17);
    CHECK(WHEEL.hue_at(60, 50) > 0.6);
    CHECK(WHEEL.hue_at(60, 50) < 0.7);
}

TEST_CASE("a font that is no font is refused") {
    std::string why;
    try {
        const std::string text = "this is not a font at all";
        Font f(std::vector<uint8_t>(text.begin(), text.end()));
    } catch (const BadFont& e) {
        why = e.what();
    }
    CHECK(why == "is not a TrueType font");
}

TEST_CASE("a font that ends too soon is refused or draws nothing, but never crashes") {
    const auto whole = tiny_font();
    plutovg_path_t* path = plutovg_path_create();
    int read = 0;
    for (size_t n = 0; n < whole.size(); n++) {
        try {
            Font f(std::vector<uint8_t>(whole.begin(), whole.begin() + ptrdiff_t(n)));
            f.outline("AB é", 0, 0, 16, path);
            CHECK(std::isfinite(f.width("AB", 16)));
            read++;
        } catch (const BadFont&) {
        }
    }
    CHECK(read > 0);
    plutovg_path_destroy(path);
}

TEST_CASE("letters come out with the shapes and widths the font gives them") {
    const Font f(tiny_font());
    CHECK(f.width("A", 100) == 60);
    // Letters it does not have are as wide as the box that stands for them.
    CHECK(f.width("AZ", 100) == 110);
    Board b(20, 20, 1, 0);
    b.text(f, "A", 2, 15, 10, {0xffffff});
    // A block from (1, 0) to (5, 7) above the line, at a tenth of its size.
    CHECK(lit(b, 2, 15) == 0);
    CHECK(lit(b, 4, 14) == 255);
    CHECK(lit(b, 6, 9) == 255);
    CHECK(lit(b, 8, 12) == 0);
    CHECK(lit(b, 4, 6) == 0);
}

TEST_CASE("text that is too long ends in dots") {
    const Font f(tiny_font());
    CHECK(f.fit("AAAA", 10, 24) == "AAAA");
    const std::string cut = f.fit("AAAAAAAA", 10, 24);
    CHECK(cut.starts_with("AA"));
    CHECK(cut.ends_with("…"));
    CHECK(f.width(cut, 10) <= 24);
}

TEST_CASE("text that is too long for a line goes on in the next one") {
    const Font f(tiny_font());
    using Lines = std::vector<std::string>;
    CHECK(f.wrap("AA AA AA", 10, 30) == Lines{"AA AA", "AA"});
    CHECK(f.wrap("AA AA AA", 10, 100) == Lines{"AA AA AA"});
    CHECK(f.wrap("  AA \n  AA ", 10, 100) == Lines{"AA AA"});
    // A word that no line is long enough for is broken.
    CHECK(f.wrap("A AAAAAAAA A", 10, 30) == Lines{"A", "AAAAA", "AAA A"});
    CHECK(f.wrap("éééé", 10, 1) == Lines{"é", "é", "é", "é"});
    CHECK(f.wrap("", 10, 30) == Lines{""});
}

TEST_CASE("one pixel laid over another mixes with it") {
    CHECK(over(0xff0000ff, 0) == 0xff0000ff);
    CHECK(over(0xff0000ff, 0xff123456) == 0xff123456);
    CHECK(over(0xff000000, 0x80808080) == 0xff808080);  // half of white over black
    CHECK(premultiplied({0xff8000}) == 0xff0080ff);
}

TEST_CASE("text that is no UTF-8 is read all the same") {
    CHECK((letters_of("aé…😀") == std::vector<char32_t>{'a', 0xe9, 0x2026, 0x1f600}));
    CHECK((letters_of("a\xff\xc3") == std::vector<char32_t>{'a', 0xfffd, 0xfffd}));
    CHECK((letters_of("\xe2\x82z\xed\xa0\x80") == std::vector<char32_t>{0xfffd, 'z', 0xfffd}));
}

TEST_CASE("boxes are sharp at any scale, and have exactly their color") {
    for (double scale : {1.0, 1.25, 1.5, 2.0, 2.6}) {
        Board b(40, 30, scale, 12);
        b.rect(3, 4, 21, 13, 0, {0x336699});
        std::vector<uint32_t> seen(b.pixels);
        std::sort(seen.begin(), seen.end());
        seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
        CHECK((seen == std::vector<uint32_t>{0, 0xff996633}));
        CHECK(b.w == int(std::ceil(40 * scale) + 2 * std::round(12 * scale)));
        const auto count = std::count(b.pixels.begin(), b.pixels.end(), 0xff996633);
        CHECK(count == (std::round(24 * scale) - std::round(3 * scale)) * (std::round(17 * scale) - std::round(4 * scale)));
    }
}

TEST_CASE("a frame lies inside of its box, and a line is one pixel high") {
    Board b(20, 20, 1, 0);
    b.frame(2, 2, 10, 10, 0, 1, {0xffffff});
    CHECK(lit(b, 2, 6) == 255);
    CHECK(lit(b, 6, 11) == 255);
    CHECK(lit(b, 3, 3) == 0);
    CHECK(lit(b, 1, 5) == 0);
    CHECK(lit(b, 12, 5) == 0);
    b.rule(0, 15, 20, {0xffffff});
    CHECK(lit(b, 0, 15) == 255);
    CHECK(lit(b, 19, 15) == 255);
    CHECK(lit(b, 5, 14) == 0);
    CHECK(lit(b, 5, 16) == 0);
}

TEST_CASE("every icon is a path that draws something on its grid") {
    using namespace icons;
    for (const char* path : {BRUSH, HAIRS, ERASER, DROPPER, BULB, ZOOM, MIRROR, UNDO, REDO, NEW, OPEN, SAVE, EXPORT, CROSS, PLUS, TICK, LOCK, LAYERS, SHEET, EYE, PUPIL,
                             CLOSED_EYE, FREEHAND, LINE, RECTANGLE, ELLIPSE, TRIANGLE, PIN, BUCKET, DROP, LASSO}) {
        plutovg_path_t* p = plutovg_path_create();
        CHECK(plutovg_path_parse(p, path, -1));
        plutovg_path_destroy(p);
        Board b(24, 24, 1, 4);
        b.icon(path, 0, 0, 24, 1.8, {0xffffff});
        int on = 0, beside = 0;
        for (int y = 0; y < b.h; y++)
            for (int x = 0; x < b.w; x++) (x >= 4 && y >= 4 && x < 28 && y < 28 ? on : beside) += lit(b, x, y) > 0;
        CHECK(on > 20);
        CHECK(beside == 0);
    }
}

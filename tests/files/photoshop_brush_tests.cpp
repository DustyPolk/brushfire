// Brushes of Photoshop. These tests write their own files, the way Photoshop does, as nobody else's are kept here.
#include <doctest.h>
#include <zlib.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <random>

#include "files/brushes.hpp"
#include "samples.hpp"

using namespace files;
using doctest::Approx;
using paint::Cut;
using paint::Recipe;

using Lines = std::vector<std::string>;

namespace {

// Numbers have their biggest byte first.
void put(Bytes& to, uint64_t number, int bytes) {
    for (int i = bytes - 1; i >= 0; i--) to.push_back(uint8_t(number >> (8 * i)));
}
void put(Bytes& to, std::string_view letters) { to.insert(to.end(), letters.begin(), letters.end()); }
void put(Bytes& to, const Bytes& more) { to.insert(to.end(), more.begin(), more.end()); }

Bytes text(std::u16string_view s) {
    Bytes out;
    put(out, s.size() + 1, 4);
    for (const char16_t c : s) put(out, c, 2);
    put(out, 0, 2);
    return out;
}
// A word of four letters has a 0 before it instead of its length.
Bytes word(std::string_view s) {
    Bytes out;
    put(out, s.size() == 4 ? 0 : s.size(), 4);
    put(out, s);
    return out;
}
// With its length before it, and filled up to a multiple of four bytes.
Bytes part(const Bytes& body, bool filled = true) {
    Bytes out;
    put(out, body.size(), 4);
    put(out, body);
    while (filled && out.size() % 4 != 0) out.push_back(0);
    return out;
}

// Settings. If one is given twice, the later one counts.
class Tree {
public:
    Tree& percent(const std::string& name, double x) { return unit(name, "#Prc", x); }
    Tree& pixels(const std::string& name, double x) { return unit(name, "#Pxl", x); }
    Tree& degrees(const std::string& name, double x) { return unit(name, "#Ang", x); }
    Tree& on(const std::string& name, bool x = true) { return item(name, "bool", {uint8_t(x)}); }
    Tree& text(const std::string& name, std::u16string_view x) { return item(name, "TEXT", ::text(x)); }
    Tree& number(const std::string& name, int x) {
        Bytes b;
        put(b, uint32_t(x), 4);
        return item(name, "long", b);
    }
    Tree& real(const std::string& name, double x) {
        Bytes b;
        put(b, std::bit_cast<uint64_t>(x), 8);
        return item(name, "doub", b);
    }
    Tree& mode(const std::string& name, std::string_view x) {
        Bytes b = word("BlnM");
        put(b, word(x));
        return item(name, "enum", b);
    }
    Tree& branch(const std::string& name, std::string_view kind, const Tree& x) { return item(name, "Objc", x.written(kind)); }
    Tree& list(const std::string& name, std::string_view kind, const std::vector<Tree>& all) {
        Bytes b;
        put(b, all.size(), 4);
        for (const Tree& t : all) {
            put(b, "Objc");
            put(b, t.written(kind));
        }
        return item(name, "VlLs", b);
    }
    Tree& item(const std::string& name, std::string_view type, const Bytes& value) {
        std::erase_if(items_, [&](const auto& i) { return i.first == name; });
        Bytes b = word(name);
        put(b, type);
        put(b, value);
        items_.emplace_back(name, std::move(b));
        return *this;
    }
    Bytes written(std::string_view kind) const {
        Bytes out = ::text(u"");
        put(out, word(kind));
        put(out, items_.size(), 4);
        for (const auto& i : items_) put(out, i.second);
        return out;
    }

private:
    Tree& unit(const std::string& name, std::string_view kind, double x) {
        Bytes b;
        put(b, kind);
        put(b, std::bit_cast<uint64_t>(x), 8);
        return item(name, "UntF", b);
    }
    std::vector<std::pair<std::string, Bytes>> items_;
};

// What something goes by, how much of it is chance, what is left at the least, and after how many stamps it is through.
enum { OFF, FADE, PRESSURE, TILT, WHEEL, TURN, FIRST_DIRECTION, DIRECTION, UNKNOWN };
Tree by(int control, double jitter = 0, double least = 0, int steps = 25) {
    return Tree().number("bVTy", control).number("fStp", steps).percent("jitter", jitter).percent("Mnm ", least);
}

// How a picture is stored. In steps each number says by how much it is more than the one on its left.
enum Packing { RAW, ROWS, ZIPPED, ZIPPED_STEPS };
struct Way {
    int bytes = 1;
    Packing packing = ROWS;
};
// Where it was cut out of a bigger one, which is not of interest here.
Bytes frame(int w, int h) {
    Bytes out;
    for (const int x : {7, -3, 7 + h, -3 + w}) put(out, uint32_t(x), 4);
    return out;
}
// PackBits: the same byte a few times, or some that differ.
Bytes packed(const Bytes& row) {
    Bytes out;
    auto same = [&](size_t at) {
        size_t n = 1;
        while (n < 128 && at + n < row.size() && row[at + n] == row[at]) n++;
        return n;
    };
    for (size_t x = 0; x < row.size();) {
        if (const size_t n = same(x); n > 2) {
            out.push_back(uint8_t(257 - n));
            out.push_back(row[x]);
            x += n;
            continue;
        }
        size_t end = x + 1;
        while (end < row.size() && end - x < 128 && same(end) < 3) end++;
        out.push_back(uint8_t(end - x - 1));
        out.insert(out.end(), row.begin() + long(x), row.begin() + long(end));
        x = end;
    }
    return out;
}
Bytes stored(int w, const Bytes& gray, Way way) {
    Bytes out, rows;
    put(out, uint64_t(way.bytes * 8), 2);
    out.push_back(uint8_t(way.packing));
    for (auto at = gray.begin(); at != gray.end();) {
        Bytes row;
        unsigned last = 0;
        for (const auto end = at + std::min<long>(std::max(w, 1), gray.end() - at); at != end; at++) {
            const unsigned value = way.bytes == 1 ? *at : *at * 256u + 0x5a;
            put(row, value - (way.packing == ZIPPED_STEPS ? last : 0), way.bytes);
            last = value;
        }
        if (way.packing == ROWS) {
            row = packed(row);
            put(out, row.size(), 2);
        }
        put(rows, row);
    }
    if (way.packing >= ZIPPED) {
        uLongf size = compressBound(rows.size());
        Bytes smaller(size);
        REQUIRE(compress(smaller.data(), &size, rows.data(), rows.size()) == Z_OK);
        rows.assign(smaller.begin(), smaller.begin() + long(size));
    }
    put(out, rows);
    return out;
}

struct Tip {
    int number, w, h;
    Bytes gray;
    Way way = {};
};
struct Pattern {
    int number, w, h, mode;  // 1 gray, 2 indexed, 3 RGB, 4 CMYK
    std::vector<Bytes> planes;
};
struct File {
    int version = 6, kind = 2;
    std::vector<Tip> tips = {};
    std::vector<Pattern> patterns = {};
    std::vector<Tree> presets = {};
};

std::string id(int number) { return "a2c3f0de-0000-4000-8000-00000000000" + std::to_string(number); }
Bytes short_text(const std::string& s) {
    Bytes out{uint8_t(s.size())};
    put(out, s);
    return out;
}

Bytes tips_of(const File& f) {
    Bytes all;
    for (const Tip& t : f.tips) {
        Bytes b = short_text(id(t.number));
        b.resize(b.size() + (f.kind == 1 ? 10 : 264));
        put(b, frame(t.w, t.h));
        put(b, stored(t.w, t.gray, t.way));
        put(all, part(b));
    }
    return all;
}
Bytes patterns_of(const File& f) {
    Bytes all;
    for (const Pattern& p : f.patterns) {
        Bytes list = frame(p.w, p.h);
        put(list, 24, 4);
        for (const Bytes& plane : p.planes) {
            Bytes one;
            put(one, 8, 4);
            put(one, frame(p.w, int(plane.size()) / p.w));
            put(one, stored(p.w, plane, {}));
            put(list, 1, 4);
            put(list, part(one, false));
        }
        for (size_t i = p.planes.size(); i < 26; i++) put(list, 0, 4);
        Bytes b;
        put(b, 1, 4);
        put(b, uint64_t(p.mode), 4);
        put(b, uint64_t(p.h), 2);
        put(b, uint64_t(p.w), 2);
        put(b, text(u"Paper"));
        put(b, short_text(id(p.number)));
        if (p.mode == 2) {
            for (int i = 0; i < 256; i++) put(b, Bytes{uint8_t(i), 0, 255});
            put(b, 0, 4);
        }
        put(b, 3, 4);
        put(b, part(list, false));
        put(all, part(b));
    }
    return all;
}
Bytes settings_of(const File& f) {
    Bytes out;
    put(out, 16, 4);
    put(out, Tree().list("Brsh", "brushPreset", f.presets).written("null"));
    return out;
}

using Blocks = std::vector<std::pair<std::string, Bytes>>;
Bytes written(int version, int kind, const Blocks& blocks, bool filled = true) {
    Bytes out;
    put(out, uint64_t(version), 2);
    put(out, uint64_t(kind), 2);
    for (const auto& [key, body] : blocks) {
        put(out, "8BIM" + key);
        put(out, part(body, filled));
    }
    return out;
}
Bytes written(const File& f) {
    return written(f.version, f.kind, {{"samp", tips_of(f)}, {"patt", patterns_of(f)}, {"desc", settings_of(f)}, {"phry", {1, 2, 3}}});
}

Tree round_tip() {
    return Tree().pixels("Dmtr", 40).percent("Hrdn", 100).degrees("Angl", 0).percent("Rndn", 100).percent("Spcn", 25).on("Intr");
}
Tree picture_tip(int number = 1) {
    const std::string name = id(number);
    return Tree().pixels("Dmtr", 40).degrees("Angl", 0).percent("Rndn", 100).percent("Spcn", 25).on("Intr")
        .text("sampledData", std::u16string(name.begin(), name.end()));
}
// Plain brushes. A test adds what it is about.
Tree preset(std::u16string_view name = u"Dot", const Tree& tip = round_tip()) {
    return Tree().text("Nm  ", name).branch("Brsh", "computedBrush", tip);
}
Tree sampled(std::u16string_view name, const Tree& tip = picture_tip()) { return Tree().text("Nm  ", name).branch("Brsh", "sampledBrush", tip); }

// An L, which looks different however it is turned or mirrored.
const Tip L{1, 3, 2, {255, 0, 0, 200, 100, 50}};

Box read(const File& f) { return from_photoshop(written(f), "My set"); }
// The only brush of a file, and what it has lost.
Recipe only(const Tree& t, File f = {}) {
    f.presets = {t};
    const Box box = read(f);
    REQUIRE(box.brushes.size() == 1);
    return box.brushes[0].recipe;
}
Lines lost(const Tree& t, File f = {}) {
    f.presets = {t};
    return read(f).left_out;
}

}  // namespace

TEST_CASE("brush files of Photoshop are told by how they begin") {
    for (const int version : {6, 7, 9, 10}) for (const int kind : {1, 2}) CHECK(is_photoshop(written({version, kind})));
    CHECK(!is_photoshop(written({5, 2})));
    CHECK(!is_photoshop(written({11, 2})));
    CHECK(!is_photoshop(written({6, 3})));
    CHECK(!is_photoshop({}));
    CHECK(!is_photoshop(samples::tiny_png(1, 2, 3, 4)));
    CHECK(!is_photoshop(Bytes{0, 6, 0, 2, 'S', 'o', 'm', 'e', 't', 'h', 'i', 'n', 'g'}));
    CHECK(!is_photoshop(Bytes{0, 1, 0, 1}));
    CHECK(!is_photoshop(Bytes{0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0}));
    CHECK(!is_photoshop(Bytes{0, 1, 0, 1, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0}));
}

TEST_CASE("a tip comes in as it is, however it is stored") {
    for (const int kind : {1, 2}) for (const int bytes : {1, 2}) for (const Packing p : {RAW, ROWS, ZIPPED, ZIPPED_STEPS}) {
        File f{6, kind, {L}};
        f.tips[0].way = {bytes, p};
        f.presets = {sampled(u"Mark")};
        const Box box = read(f);
        REQUIRE(box.brushes.size() == 1);
        const paint::Picture tip = box.brushes[0].recipe.tip;
        REQUIRE(tip);
        CHECK(tip->w() == 3);
        CHECK(tip->h() == 2);
        CHECK(tip->pixels() == L.gray);
        CHECK(tip->name() == "Mark");
        CHECK(box.left_out.empty());
    }
}

TEST_CASE("the parts of a file may follow each other without being filled up") {
    const File f{6, 2, {L}, {}, {sampled(u"Mark")}};
    const Bytes file = written(6, 2, {{"phry", {1, 2, 3}}, {"samp", tips_of(f)}, {"desc", settings_of(f)}}, false);
    CHECK(from_photoshop(file, "").brushes[0].recipe.tip->pixels() == L.gray);
}

TEST_CASE("wide rows come in right, where they are even and where they are not") {
    std::mt19937 random(2);
    Tip t{1, 700, 40, {}};
    for (int i = 0; i < t.w * t.h; i++) t.gray.push_back(i % t.w < 400 ? uint8_t(i / 390) : uint8_t(random()));
    for (const int bytes : {1, 2}) for (const Packing p : {ROWS, ZIPPED_STEPS}) {
        t.way = {bytes, p};
        CHECK(only(sampled(u"Rows"), {6, 2, {t}}).tip->pixels() == t.gray);
    }
}

TEST_CASE("a tip that is mirrored in Photoshop is mirrored") {
    const File f{6, 2, {L}};
    CHECK(only(sampled(u"A", picture_tip().on("flipX")), f).tip->pixels() == Bytes{0, 0, 255, 50, 100, 200});
    CHECK(only(sampled(u"A", picture_tip().on("flipY")), f).tip->pixels() == Bytes{200, 100, 50, 255, 0, 0});
    CHECK(only(sampled(u"A", picture_tip().on("flipX").on("flipY")), f).tip->pixels() == Bytes{50, 100, 200, 0, 0, 255});
}

TEST_CASE("a brush without a picture has a round tip") {
    const Tree oval = round_tip().pixels("Dmtr", 62).percent("Hrdn", 35).degrees("Angl", 30).percent("Rndn", 45).percent("Spcn", 18);
    const Recipe r = only(preset(u"Oval", oval));
    CHECK(!r.tip);
    CHECK(r.name == "Oval");
    CHECK(r.size == 62);
    CHECK(r.hard == Approx(0.35));
    CHECK(r.roundness == Approx(0.45));
    CHECK(r.spacing == Approx(0.18));
    CHECK(r.angle == -30);  // Photoshop counts against the clock
    CHECK(r.speed_spacing == 0);
    // What is not said is as in every new brush of Photoshop.
    CHECK(only(preset(u"Dot", Tree().pixels("Dmtr", 40))) == only(preset()));
}

TEST_CASE("without a spacing the gaps get wider the faster the hand is") {
    CHECK(only(preset(u"Loose", round_tip().on("Intr", false))).speed_spacing == 1);
}

TEST_CASE("names keep their letters and lose what Photoshop translates them by") {
    CHECK(only(preset(u"Weiß 線 \U0001F58C")).name == "Weiß 線 \U0001F58C");
    CHECK(only(preset(u"$$$/Presets/Brushes/Soft=Soft Dot")).name == "Soft Dot");
    CHECK(only(preset(u"Half \xd800 letter")).name == "Half \ufffd letter");
    CHECK(only(preset(u"")).name == "My set");
}

TEST_CASE("pen and chance change the shape, but not beyond the least diameter and roundness") {
    auto shape = [](const Tree& size, const Tree& angle, const Tree& round) {
        return preset().on("useTipDynamics").on("flipX").percent("minimumDiameter", 20).percent("minimumRoundness", 25).percent("tiltScale", 200)
            .branch("szVr", "brVr", size).branch("angleDynamics", "brVr", angle).branch("roundnessDynamics", "brVr", round);
    };
    const Recipe chance = only(shape(by(OFF, 50), by(OFF, 30), by(OFF, 40)));
    CHECK(chance.size_jitter == Approx(0.4));
    CHECK(chance.angle_jitter == Approx(0.3));
    CHECK(chance.roundness_jitter == Approx(0.3));
    CHECK(chance.flip_x);
    CHECK(!chance.flip_y);
    CHECK(chance.pressure_size == 0);
    CHECK(chance.rotation == 0);

    const Tree pressed = shape(by(PRESSURE), by(DIRECTION), by(PRESSURE));
    CHECK(only(pressed).pressure_size == Approx(0.8));
    CHECK(only(pressed).pressure_roundness == Approx(0.75));
    CHECK(only(pressed).rotation == 1);
    CHECK(lost(pressed).empty());

    const Recipe tilted = only(shape(by(TILT), by(TILT), by(TILT)));
    CHECK(tilted.tilt_size == Approx(1.6));
    CHECK(tilted.tilt_roundness == Approx(0.75));
    CHECK(tilted.turned_by == paint::Turner::Lean);
    CHECK(only(shape(by(OFF), by(TURN), by(OFF))).turned_by == paint::Turner::Twist);

    const Recipe fading = only(shape(by(FADE, 0, 0, 40), by(OFF), by(OFF)));
    CHECK(fading.taper_end == Approx(10));  // 40 stamps, each a quarter of a width after the last one
    CHECK(fading.taper_size == Approx(0.8));

    const Lines all{"Size by the stylus wheel was left out", "Angle by pen pressure was left out", "Roundness by a fade was left out"};
    CHECK(lost(shape(by(WHEEL), by(PRESSURE), by(FADE))) == all);
    // None of it counts while its switch is off.
    CHECK(only(shape(by(PRESSURE, 50), by(DIRECTION), by(TILT)).on("useTipDynamics", false)) == only(preset()));
}

TEST_CASE("a brush of Photoshop that goes by the pressure feels a mouse as well") {
    auto felt = [](int control) {
        File f;
        f.presets = {preset().on("useTipDynamics").branch("szVr", "brVr", by(control))};
        return open_brushes(written(f), "My set").brushes.at(0).recipe.mouse_pressure;
    };
    CHECK(felt(PRESSURE) == 1);
    CHECK(felt(TILT) == 0);
    CHECK(felt(OFF) == 0);
}

TEST_CASE("stamps are scattered as far as in Photoshop, up to twice the width") {
    auto scattered = [](double far, bool both) {
        return preset().on("useScatter").real("Cnt ", 4).on("bothAxes", both).branch("countDynamics", "brVr", by(OFF, 50))
            .branch("scatterDynamics", "brVr", by(OFF, far));
    };
    const Recipe r = only(scattered(60, false));
    CHECK(r.lateral_jitter == Approx(0.6));
    CHECK(r.linear_jitter == 0);
    CHECK(r.count == 4);
    CHECK(r.count_jitter == Approx(0.5));
    CHECK(only(scattered(60, true)).linear_jitter == Approx(0.6));
    CHECK(lost(scattered(200, true)).empty());
    CHECK(only(scattered(900, false)).lateral_jitter == 2);
    CHECK(lost(scattered(900, false)) == Lines{"Scattering by more than 200% was left out"});
}

TEST_CASE("opacity and flow go by pressure, chance and fade") {
    auto transfer = [](const Tree& opacity, const Tree& flow) {
        return preset().on("usePaintDynamics").branch("opVr", "brVr", opacity).branch("prVr", "brVr", flow);
    };
    const Recipe pressed = only(transfer(by(PRESSURE, 0, 30), by(PRESSURE)));
    CHECK(pressed.pressure_opacity == Approx(0.7));
    CHECK(pressed.pressure_flow == 1);
    CHECK(pressed.opacity_jitter == 0);
    CHECK(only(transfer(by(OFF, 50), by(OFF, 20))).opacity_jitter == Approx(0.6));
    // Nothing is left after 100 stamps, which are 25 widths. docs/brush-suite.md says how long our strokes last.
    const float fall = only(transfer(by(FADE, 0, 0, 100), by(OFF))).fall_off;
    CHECK(0.5 + 60 * (1 - fall) * (1 - fall) == Approx(25));
    CHECK(lost(transfer(by(FADE), by(FADE))).empty());
    CHECK(lost(transfer(by(FADE, 0, 50), by(TILT))) == Lines{"Opacity by a fade was left out", "Flow by pen tilt was left out"});
    // 75 widths are more than our strokes can take to fade.
    CHECK(only(transfer(by(FADE, 0, 0, 300), by(OFF))).fall_off == 0);
    CHECK(lost(transfer(by(FADE, 0, 0, 300), by(OFF))) == Lines{"Opacity by a fade was left out"});
}

TEST_CASE("colors vary with each stamp or with each stroke") {
    auto colors = [](const Tree& second, bool each) {
        return preset().on("useColorDynamics").on("colorDynamicsPerTip", each).branch("clVr", "brVr", second)
            .percent("H   ", 10).percent("Strt", 20).percent("Brgh", 30).percent("purity", 0);
    };
    const Recipe stamps = only(colors(by(PRESSURE, 40), true));
    CHECK(stamps.stamp_hue == Approx(0.1));
    CHECK(stamps.stamp_saturation == Approx(0.2));
    CHECK(stamps.stamp_lightness == Approx(0.15));
    CHECK(stamps.stamp_darkness == Approx(0.15));
    CHECK(stamps.stamp_second == Approx(0.4));
    CHECK(stamps.pressure_second == -1);
    CHECK(stamps.stroke_hue == 0);
    const Recipe strokes = only(colors(by(OFF, 40), false));
    CHECK(strokes.stroke_hue == Approx(0.1));
    CHECK(strokes.stroke_second == Approx(0.4));
    CHECK(strokes.stamp_hue == 0);
    CHECK(lost(colors(by(OFF), true).percent("purity", -20)) == Lines{"The purity of its color was left out"});
}

TEST_CASE("a brush comes with the opacity, flow, mode and tool that it was saved with") {
    auto saved = [](std::string_view tool, const Tree& options) { return preset().branch("toolOptions", tool, options); };
    const Recipe r = only(saved("PbTl", Tree().number("Opct", 80).number("flow", 35).number("Smoo", 12).on("smoothing").mode("Md  ", "Mltp")));
    CHECK(r.opacity == Approx(0.8));
    CHECK(r.flow == Approx(0.35));
    CHECK(r.smooth == Approx(0.12));
    CHECK(r.tone == paint::Tone::Multiply);
    CHECK(r.does == paint::Does::Paint);
    CHECK(only(saved("PbTl", Tree().mode("Md  ", "linearDodge"))).tone == paint::Tone::Add);
    CHECK(only(saved("PbTl", Tree().mode("Md  ", "colorBurn"))).tone == paint::Tone::ColorBurn);
    CHECK(only(saved("PbTl", Tree().number("Smoo", 50).on("smoothing", false))).smooth == 0);
    CHECK(only(saved("PbTl", Tree().mode("Md  ", "Clar"))).does == paint::Does::Erase);
    CHECK(only(saved("ErTl", {})).does == paint::Does::Erase);
    CHECK(only(saved("SmTl", {})).does == paint::Does::Blend);
    const Recipe pressed = only(saved("PbTl", Tree().on("usePressureOverridesSize").on("usePressureOverridesOpacity")));
    CHECK(pressed.pressure_size == 1);
    CHECK(pressed.pressure_opacity == 1);
    CHECK(lost(saved("PbTl", Tree().mode("Md  ", "Dslv"))) == Lines{"Its blend mode: it paints in Normal instead"});
    CHECK(lost(saved("MixB", {})) == Lines{"The way it mixes with wet paint: it paints as a plain brush instead"});
    CHECK(lost(saved("PcTl", {})) == Lines{"The jagged edge of the pencil tool: it is smooth instead"});
    CHECK(lost(saved("PbTl", {})).empty());
}

TEST_CASE("wet edges are clear in the middle and darker at the rim") {
    const Recipe r = only(preset().on("Wtdg"));
    CHECK(r.opacity == Approx(0.59).epsilon(0.03));
    // At its rim the paint is laid over itself.
    CHECK(r.burnt_tone == paint::Tone::Normal);
    CHECK(r.opacity + (1 - r.opacity) * r.burnt_edges * r.opacity == Approx(0.75).epsilon(0.03));
    CHECK(r.wet_edges == 0);  // these make a rim clearer here
}

TEST_CASE("an airbrush goes on while it rests") {
    CHECK(only(preset().on("Rpt ")).sprays);
    CHECK(!only(preset().on("Rpt ", false)).sprays);
}

TEST_CASE("noise breaks the faint parts of a tip into dots") {
    const Recipe r = only(preset().on("Nose"));
    REQUIRE(r.grain);
    CHECK(r.grain_cut == Cut::HardMix);
    // Of what is covered by a third there have to be dots on a third of the places.
    const auto& px = r.grain->pixels();
    CHECK(double(std::count_if(px.begin(), px.end(), [](uint8_t v) { return v >= 170; })) / double(px.size()) == Approx(1 / 3.0).epsilon(0.03));
    CHECK(lost(preset().on("Nose")).empty());
}

TEST_CASE("a pose that sets the pressure settles all that goes by pressure") {
    auto posed = [](bool on) {
        return preset().on("useTipDynamics").percent("minimumDiameter", 50).branch("szVr", "brVr", by(PRESSURE)).on("usePaintDynamics")
            .branch("prVr", "brVr", by(PRESSURE)).on("useBrushPose", on).on("overridePosePressure").percent("brushPosePressure", 20);
    };
    const Recipe r = only(posed(true));
    CHECK(r.size == Approx(40 * 0.6));
    CHECK(r.pressure_size == 0);
    CHECK(r.flow == Approx(0.2));
    CHECK(r.pressure_flow == 0);
    CHECK(only(posed(false)).size == 40);
}

namespace {

const Pattern PAPER{5, 2, 2, 1, {{0, 255, 128, 64}}};
const File WITH_PAPER{6, 2, {}, {PAPER}};
Tree textured(std::string_view mode, double depth) {
    const std::string which = id(PAPER.number);
    return preset().on("useTexture").on("TxtC").mode("textureBlendMode", mode).percent("textureDepth", depth).percent("textureScale", 150)
        .branch("Txtr", "Ptrn", Tree().text("Nm  ", u"$$$/Patterns/Paper=Rough paper").text("Idnt", std::u16string(which.begin(), which.end())));
}

// What is left of a coverage `a` at a pixel of the grain, by the formulas in docs/brush-suite.md.
double left_of(const Recipe& r, double a, size_t pixel) {
    const double c = r.grain_contrast, d = r.grain_depth;
    const double g = std::clamp((r.grain->pixels()[pixel] / 255.0 - 0.5) * (1 + c) / (1.02 - c) + 0.5 + r.grain_brightness, 0.0, 1.0);
    const double m = r.grain_inverted ? 1 - g : g;
    if (r.grain_cut == Cut::Multiply) return a + (a * m - a) * d;
    if (r.grain_cut == Cut::Subtract) return std::max(a - m * d, 0.0);
    REQUIRE(r.grain_cut == Cut::Height);
    return std::clamp((a - d * (1 - m)) / (1 - 0.9 * d), 0.0, 1.0);
}

}  // namespace

TEST_CASE("a texture comes with its pattern, size and depth") {
    const Recipe r = only(textured("Mltp", 70), WITH_PAPER);
    REQUIRE(r.grain);
    CHECK(r.grain->pixels() == PAPER.planes[0]);
    CHECK(r.grain->name() == "Rough paper");
    CHECK(r.grain_scale == Approx(1.5));
    CHECK(r.grain_cut == Cut::Multiply);
    CHECK(r.grain_depth == Approx(0.7));
    CHECK(!r.grain_inverted);
    // It cuts each tip, but lies as if it were fixed to the canvas.
    CHECK(r.grain_moves);
    CHECK(r.grain_movement == 1);
    CHECK(!r.grain_offset);
    CHECK(lost(textured("Mltp", 70), WITH_PAPER).empty());
    CHECK(!only(textured("Mltp", 70).on("TxtC", false), WITH_PAPER).grain_moves);
    CHECK(!only(textured("Mltp", 70).on("useTexture", false), WITH_PAPER).grain);
}

TEST_CASE("a texture without depth is not seen") {
    CHECK(!only(textured("Mltp", 0), WITH_PAPER).grain);
    CHECK(!only(textured("linearHeight", 0), WITH_PAPER).grain);
}

TEST_CASE("paint gets as far into a texture as in Photoshop") {
    // As it was measured there, `m` being the pattern with its brightness, contrast and inversion.
    auto photoshop = [](std::string_view mode, double depth, double a, double m) {
        if (mode == "Mltp") return a * (1 - depth + depth * m);
        if (mode == "Sbtr") return std::max(a - depth * m, 0.0);
        const double reach = 12 * depth * a;
        return std::clamp(mode == "linearHeight" && reach < 1 ? reach * (1 - m) : reach - m, 0.0, 1.0);
    };
    Pattern slope{PAPER.number, 256, 1, 1, {{}}};
    for (int i = 0; i < 256; i++) slope.planes[0].push_back(uint8_t(i));
    for (const std::string_view mode : {"Mltp", "Sbtr", "Hght", "linearHeight"}) for (const double depth : {4.0, 7.0, 10.0, 12.0, 16.0, 30.0, 80.0}) {
        for (const bool inverted : {false, true}) for (const auto& [bright, contrast] : {std::pair{0, 0}, {30, 0}, {-20, 40}, {10, -30}, {100, 80}}) {
            CAPTURE(mode);
            CAPTURE(depth);
            CAPTURE(inverted);
            CAPTURE(bright);
            CAPTURE(contrast);
            const Tree t = textured(mode, depth).on("InvT", inverted).number("textureBrightness", bright).number("textureContrast", contrast);
            const Recipe r = only(t, {6, 2, {}, {slope}});
            double worst = 0;
            for (size_t i = 0; i < 256; i++) {
                const double p = double(i) / 255 - 0.5, b = bright / 255.0, c = contrast / 100.0;
                const double m = std::clamp(c > 0 ? (p + b) / (1 - c) + 0.5 : p * (1 + c) + 0.5 + b, 0.0, 1.0);
                for (const double a : {0.2, 0.6, 1.0}) {
                    // In the height modes faint paint is not the same if the relief is flat, or if it does not fill a linear one.
                    if (a < 1 && depth < 16 && (mode == "Hght" || mode == "linearHeight")) continue;
                    if (mode == "linearHeight" && a < 1 && 0.12 * depth * a < 1) continue;
                    worst = std::max(worst, std::abs(left_of(r, a, i) - photoshop(mode, depth / 100, a, inverted ? 1 - m : m)));
                }
            }
            CHECK(worst < 0.05);
        }
    }
}

TEST_CASE("the depth of a texture goes by pressure and chance, but not below its least") {
    const Tree t = textured("Mltp", 80).percent("minimumDepth", 20).branch("textureDepthDynamics", "brVr", by(PRESSURE, 50));
    const Recipe r = only(t, WITH_PAPER);
    CHECK(r.grain_depth == Approx(0.8));
    CHECK(r.grain_depth * (1 - r.grain_depth_pressure) == Approx(0.2));  // without pressure
    CHECK(r.grain_depth_jitter == Approx(0.375));
    const Tree relief = textured("Hght", 80).branch("textureDepthDynamics", "brVr", by(PRESSURE));
    CHECK(lost(relief, WITH_PAPER) == Lines{"The depth of its texture by pen pressure was left out"});
}

TEST_CASE("of a colored pattern only counts how bright it is") {
    auto grain = [](int mode, const std::vector<Bytes>& planes) {
        return only(textured("Mltp", 100), {6, 2, {}, {{PAPER.number, int(planes[0].size()), 1, mode, planes}}}).grain->pixels();
    };
    // Red, green, blue and white.
    CHECK(grain(3, {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}}) == Bytes{76, 150, 27, 255});
    // Paper and black. Ink is stored the other way round.
    CHECK(grain(4, {{255, 255}, {255, 255}, {255, 255}, {255, 0}}) == Bytes{255, 0});
    // Blue and magenta, from a list of colors.
    CHECK(grain(2, {{0, 255}}) == Bytes{27, 104});
}

TEST_CASE("a pattern that has to get smaller keeps its size on the canvas") {
    const Recipe r = only(textured("Mltp", 100), {6, 2, {}, {{PAPER.number, 4096, 1, 1, {Bytes(4096, 9)}}}});
    CHECK(r.grain->w() == 2048);
    CHECK(r.grain_scale == Approx(3));
}

TEST_CASE("a brush without its texture still paints") {
    CHECK(!only(textured("Mltp", 100)).grain);
    CHECK(lost(textured("Mltp", 100)) == Lines{"Its texture: it is not in the file"});
    // Here the green one is smaller than the others.
    const File f{6, 2, {}, {{PAPER.number, 2, 2, 3, {{1, 2, 3, 4}, {1, 2}, {1, 2, 3, 4}}}}};
    CHECK(!only(textured("Mltp", 100), f).grain);
    CHECK(lost(textured("Mltp", 100), f) == Lines{"Its texture: it is damaged"});
}

TEST_CASE("a dual brush comes with both of its tips") {
    auto dual = [](std::string_view mode, int tip) {
        return preset().branch("dualBrush", "dualBrush", Tree().on("useDualBrush").on("Flip").mode("BlnM", mode)
            .branch("Brsh", "sampledBrush", picture_tip(tip).pixels("Dmtr", 60)).on("useScatter").real("Cnt ", 3).on("bothAxes")
            .branch("scatterDynamics", "brVr", by(OFF, 25)));
    };
    const File f{6, 2, {L}};
    const Recipe r = only(dual("CBrn", 1), f);
    REQUIRE(r.second);
    CHECK(r.second->tip->pixels() == L.gray);
    CHECK(r.second_size == 1.5f);
    CHECK(r.second_cut == Cut::ColorBurn);
    CHECK(r.second->count == 3);
    CHECK(r.second->lateral_jitter == Approx(0.25));
    CHECK(r.second->linear_jitter == Approx(0.25));
    CHECK(r.second->flip_x);
    CHECK(!r.flip_x);
    CHECK(only(dual("hardMix", 1), f).second_cut == Cut::HardMix);
    CHECK(!only(dual("CBrn", 2), f).second);
    CHECK(lost(dual("CBrn", 2), f) == Lines{"Its second brush: its tip is missing"});
    CHECK(!only(preset().branch("dualBrush", "dualBrush", Tree().on("useDualBrush", false))).second);
}

TEST_CASE("a set is called like its file, and a single brush is no set") {
    File f;
    f.presets = {preset(u"One")};
    CHECK(read(f).name.empty());
    f.presets.push_back(preset(u"Two"));
    const Box box = read(f);
    CHECK(box.name == "My set");
    REQUIRE(box.brushes.size() == 2);
    CHECK(box.brushes[0].recipe.name == "One");
    CHECK(box.brushes[1].recipe.name == "Two");
    f.presets = {preset(u""), preset(u"Two"), preset(u"")};
    CHECK(read(f).brushes[0].recipe.name == "My set 1");
    CHECK(read(f).brushes[2].recipe.name == "My set 3");
}

TEST_CASE("the same brush is there once, and brushes that only share a name are all there") {
    File f;
    f.presets = {preset(u"One"), preset(u"One"), preset(u"One", round_tip().pixels("Dmtr", 41)), preset(u"Other")};
    CHECK(read(f).brushes.size() == 3);
}

TEST_CASE("a set says what is left out once, and of which brushes") {
    auto spun = [](std::u16string_view name) { return preset(name).on("useTipDynamics").branch("angleDynamics", "brVr", by(WHEEL)); };
    File f;
    f.presets = {spun(u"A"), preset(u"B"), spun(u"C").on("brushProjection")};
    CHECK(read(f).left_out == Lines{"Angle by the stylus wheel was left out (“A”, “C”)", "The projection of its tip when the pen is tilted was left out (“C”)"});
    for (const char16_t* name : {u"D", u"E", u"F"}) f.presets.push_back(spun(name));
    CHECK(read(f).left_out[0] == "Angle by the stylus wheel was left out (“A”, “C”, “D” and 2 more)");

    // Both tips of a dual brush lose the same.
    Tree wheel = Tree().on("useScatter").branch("countDynamics", "brVr", by(WHEEL)).branch("scatterDynamics", "brVr", by(OFF));
    Tree twice = preset(u"Twice").on("useScatter").branch("countDynamics", "brVr", by(WHEEL));
    twice.branch("dualBrush", "dualBrush", wheel.on("useDualBrush").mode("BlnM", "Mltp").branch("Brsh", "computedBrush", round_tip()));
    f.presets = {twice, preset(u"B")};
    CHECK(read(f).left_out == Lines{"Count by the stylus wheel was left out (“Twice”)"});
}

TEST_CASE("whatever a recipe cannot say is told to people") {
    auto shape = [](const char* part, int control) { return preset().on("useTipDynamics").branch(part, "brVr", by(control)); };
    const Tree second = Tree().on("useDualBrush").mode("BlnM", "Dslv").branch("Brsh", "computedBrush", round_tip());
    const std::pair<Tree, const char*> all[] = {
        {preset(u"Dot", round_tip().percent("Spcn", 400)), "Gaps of more than 300% were left out"},
        {shape("szVr", FADE), "The fade of its size: strokes get thin at their end instead"},
        {shape("angleDynamics", FIRST_DIRECTION), "An angle that stays as the stroke began: the tip keeps turning with the stroke instead"},
        {shape("angleDynamics", TILT), "A quarter turn of its tip while the pen is tilted was left out"},
        {shape("roundnessDynamics", UNKNOWN), "Roundness by a control that is not known here was left out"},
        {preset().on("useScatter").branch("scatterDynamics", "brVr", by(TURN)), "Scattering by the turn of the pen was left out"},
        {preset().on("useColorDynamics").branch("clVr", "brVr", by(FADE)), "The second color by a fade was left out"},
        {preset().on("useBrushPose").on("overridePoseAngle"), "The tilt and turn that its pose gives to the pen were left out"},
        {preset().branch("dualBrush", "dualBrush", second), "The mode of its second brush: it is multiplied instead"},
        {textured("Dslv", 50), "The mode of its texture: it is multiplied instead"},
        {textured("Hght", 50).branch("textureDepthDynamics", "brVr", by(OFF, 20)), "Chance in the depth of its texture was left out"},
        {textured("Mltp", 50).on("Nose"), "Its noise was left out, as it has a texture already"},
    };
    for (const auto& [tree, line] : all) CHECK(lost(tree, WITH_PAPER) == Lines{line});
}

TEST_CASE("bristles and tips that wear down become plain tips") {
    auto special = [](std::string_view kind) { return Tree().text("Nm  ", u"Special").branch("Brsh", kind, round_tip().number("Shp ", 6)); };
    CHECK(only(special("dBrush")).size == 40);
    CHECK(only(special("dBrush")).roundness < 0.5);  // these bristles lie side by side
    CHECK(lost(special("dBrush")) == Lines{"Its bristles: a plain tip takes their place"});
    CHECK(lost(special("dTips")) == Lines{"Its tip that wears down or sprays: a round one takes its place"});
}

TEST_CASE("a brush that is too wide gets as wide as brushes can be") {
    const Tree huge = preset(u"Huge", round_tip().pixels("Dmtr", 2500));
    CHECK(only(huge).size == 500);
    CHECK(lost(huge) == Lines{"Sizes above 500 px were left out"});
}

TEST_CASE("numbers without sense are taken to the limits") {
    const double most = paint::setting("count")->most, least = paint::setting("spacing")->least;
    CHECK(only(preset().on("useScatter").real("Cnt ", 1e300)).count == most);
    CHECK(only(preset().on("useScatter").real("Cnt ", -1e300)).count == 1);
    CHECK(only(preset(u"Dot", round_tip().percent("Spcn", std::nan("")))).spacing == Approx(least));
    CHECK(only(preset(u"Dot", round_tip().pixels("Dmtr", INFINITY))).size >= 1);
}

TEST_CASE("of a very big set come the first 512 brushes") {
    File f;
    for (int i = 0; i < 515; i++) f.presets.push_back(preset(u"Dot", round_tip().pixels("Dmtr", 1 + i * 0.5)));
    const Box box = read(f);
    CHECK(box.brushes.size() == 512);
    CHECK(box.left_out == Lines{"3 more brushes were left out, as a set has room for 512"});
}

TEST_CASE("if settings cannot be read, the tips still come") {
    File f{6, 2, {L, {2, 1, 1, {77}}, {3, 1, 2, {88, 99}}}};
    f.presets = {sampled(u"Good"), sampled(u"Bad", picture_tip(2)).item("new", "Zzzz", {1, 2, 3}), sampled(u"Later", picture_tip(3))};
    const Box box = read(f);
    REQUIRE(box.brushes.size() == 3);
    CHECK(box.brushes[0].recipe.name == "Good");
    CHECK(box.brushes[0].recipe.tip->pixels() == L.gray);
    CHECK(box.brushes[1].recipe.tip->pixels() == Bytes{77});
    CHECK(box.brushes[2].recipe.tip->pixels() == Bytes{88, 99});
    CHECK(box.brushes[2].recipe.size == 2);
    CHECK(box.left_out == Lines{"Its settings: they cannot be read, so only its tip is as it was (“My set 1”, “My set 2”)"});
    CHECK(from_photoshop(written(6, 2, {{"samp", tips_of(f)}}), "Bare").brushes.size() == 3);
}

TEST_CASE("settings are not read any further when there are too many to be true") {
    Bytes many;
    put(many, 600'000, 4);
    for (int i = 0; i < 600'000; i++) {
        put(many, "long");
        put(many, 1, 4);
    }
    File f{6, 2, {L}};
    f.presets = {preset(u"Good"), preset(u"Bad").item("many", "VlLs", many)};
    const Box box = read(f);
    REQUIRE(box.brushes.size() == 2);
    CHECK(box.brushes[0].recipe.name == "Good");
    CHECK(box.brushes[1].recipe.tip->pixels() == L.gray);
}

TEST_CASE("settings inside of settings without end are not followed") {
    const File f{6, 2, {L}};
    Bytes branches, lists;
    put(branches, 16, 4);
    for (int i = 0; i < 200'000; i++) {
        put(branches, text(u""));
        put(branches, word("null"));
        put(branches, 1, 4);
        put(branches, word("Brsh"));
        put(branches, "Objc");
    }
    put(lists, 16, 4);
    put(lists, text(u""));
    put(lists, word("null"));
    put(lists, 1, 4);
    put(lists, word("Brsh"));
    for (int i = 0; i < 200'000; i++) {
        put(lists, "VlLs");
        put(lists, 1, 4);
    }
    for (const Bytes& nested : {branches, lists}) {
        const Box box = from_photoshop(written(6, 2, {{"samp", tips_of(f)}, {"desc", nested}}), "Deep");
        REQUIRE(box.brushes.size() == 1);
        CHECK(box.brushes[0].recipe.tip->pixels() == L.gray);
        CHECK(samples::fault([&] { from_photoshop(written(6, 2, {{"desc", nested}}), "Deep"); }) == "there is no brush in it");
    }
}

TEST_CASE("a damaged tip costs its brush, and the others come") {
    File f{6, 2, {L, {2, 3, 2, {1, 2, 3}}}};  // the second one has only one of its two rows
    f.presets = {sampled(u"Good"), sampled(u"Broken", picture_tip(2)), sampled(u"Gone", picture_tip(9))};
    const Box box = read(f);
    CHECK(box.brushes.size() == 1);
    CHECK(box.left_out == Lines{"The whole brush: it is damaged", "The whole brush: its tip is missing"});
    f.presets = {sampled(u"Gone", picture_tip(9))};
    CHECK(samples::fault([&] { read(f); }) == "its tip is missing");
}

TEST_CASE("a row with more pixels than its picture is wide is refused") {
    Bytes file = written({6, 2, {{1, 3, 1, {9, 9, 9}}}});
    const Bytes three_nines = {254, 9};
    const auto at = std::search(file.begin(), file.end(), three_nines.begin(), three_nines.end());
    REQUIRE(at != file.end());
    *at = 200;  // now there are 57
    CHECK(samples::fault([&] { from_photoshop(file, ""); }) == "it is damaged");
}

TEST_CASE("a file without a brush is refused, and it says why") {
    CHECK(samples::fault([] { read({}); }) == "there is no brush in it");
    CHECK(samples::fault([] { from_photoshop(written(6, 2, {}), ""); }) == "there is no brush in it");
    for (const int version : {0, 4, 5, 11})
        CHECK(samples::fault([&] { from_photoshop(written(version, 1, {}), ""); }) == "it is of a version of Photoshop that is not known here");
    CHECK(samples::fault([] { from_photoshop({}, ""); }) == "it is damaged");
}

TEST_CASE("pictures of a wrong size are refused before they take memory") {
    auto fault = [](int w, int h, Way way) { return samples::fault([&] { read({6, 2, {{1, w, h, Bytes(100), way}}}); }); };
    for (const Packing p : {RAW, ROWS, ZIPPED}) {
        CHECK(fault(30'000, 30'000, {1, p}) == "a picture in it is too big");
        for (const auto& [w, h] : {std::pair{8'000, 8'000}, {2'000'000'000, 2'000'000'000}, {0, 5}, {5, -5}})
            CHECK(fault(w, h, {1, p}) == "it is damaged");
    }
}

TEST_CASE("many big tips fit into the memory, as they get smaller, and too many of them cost the last brushes") {
    File f{6, 2, {{1, 3000, 2000, Bytes(6'000'000, 9)}}};
    // Each has a tip of its own, as it turns it over.
    for (int i = 0; i < 400; i++) f.presets.push_back(sampled(u"Big", picture_tip().pixels("Dmtr", 100 + i).on("flipX")));
    const Box box = read(f);
    CHECK(box.brushes.size() > 300);
    CHECK(box.left_out == Lines{"The whole brush: its pictures need too much memory (“Big”)"});
    CHECK(box.brushes[7].recipe.size == 107);
    const paint::Picture& tip = box.brushes[7].recipe.tip;
    CHECK(tip->w() == 1024);
    CHECK(tip->h() == 682);
    CHECK(tip->pixels()[5000] == 9);
}

TEST_CASE("lengths and counts that lie are found out") {
    for (const uint64_t length : {uint64_t(0xffffffff), uint64_t(0x7fffffff), uint64_t(5000)}) {
        Bytes tip;
        put(tip, length, 4);
        put(tip, Bytes(100));
        CHECK(samples::fault([&] { from_photoshop(written(6, 2, {{"samp", tip}}), ""); }) == "it is damaged");
        Bytes file = written(6, 2, {});
        put(file, "8BIMsamp");
        put(file, tip);
        CHECK(samples::fault([&] { from_photoshop(file, ""); }) == "it is damaged");
    }
    Bytes many;
    put(many, 16, 4);
    put(many, Tree().item("Brsh", "VlLs", {0xff, 0xff, 0xff, 0xff}).written("null"));
    CHECK(samples::fault([&] { from_photoshop(written(6, 2, {{"desc", many}}), ""); }) == "there is no brush in it");
}

TEST_CASE("a file that was cut off or changed gives brushes within their limits, or a reason") {
    File f{6, 2, {L, {2, 40, 30, Bytes(1200, 128)}}, {PAPER}};
    f.presets = {
        sampled(u"One").on("useTipDynamics").percent("minimumDiameter", 20).branch("szVr", "brVr", by(PRESSURE, 30)).on("useScatter")
            .branch("scatterDynamics", "brVr", by(OFF, 120)),
        textured("linearHeight", 7).on("usePaintDynamics").branch("opVr", "brVr", by(FADE, 10)).on("Wtdg").on("Nose"),
        preset(u"Two").branch("dualBrush", "dualBrush", Tree().on("useDualBrush").mode("BlnM", "Mltp")
            .branch("Brsh", "sampledBrush", picture_tip(2))),
    };
    const Bytes whole = written(f);
    REQUIRE(from_photoshop(whole, "").brushes.size() == 3);
    size_t came = 0;
    auto open = [&](const Bytes& bytes) {
        is_photoshop(bytes);
        try {
            for (const Kept& k : from_photoshop(bytes, "").brushes) {
                came++;
                for (const Recipe* r : {&k.recipe, k.recipe.second.get()}) for (const paint::Setting& s : paint::settings()) {
                    if (r && !(s.get(*r) >= s.least && s.get(*r) <= s.most)) FAIL_CHECK(s.key << " is " << s.get(*r));
                }
            }
        } catch (const BadFile&) {}
    };
    for (size_t n = 0; n < whole.size(); n += 3) open({whole.begin(), whole.begin() + long(n)});
    std::mt19937 random(7);
    for (int i = 0; i < 4000; i++) {
        Bytes bad = whole;
        for (int k = 0; k <= i % 4; k++) {
            const size_t at = random() % bad.size();
            switch (random() % 3) {
                case 0: bad[at] = uint8_t(random()); break;
                case 1: bad[at] ^= uint8_t(1u << random() % 8); break;
                case 2: for (size_t j = at; j < std::min(bad.size(), at + 4); j++) bad[j] = 0xff; break;
            }
        }
        open(bad);
    }
    CHECK(came > 1000);
}

namespace {

// The two kinds of brushes in files of version 1 and 2.
Bytes old_round(int spacing, int wide, int roundness, int angle, int hard) {
    Bytes b;
    put(b, 0, 4);
    for (const int x : {spacing, wide, roundness, angle, hard}) put(b, uint16_t(x), 2);
    Bytes out;
    put(out, 1, 2);
    put(out, part(b, false));
    return out;
}
Bytes old_picture(int version, int spacing, const Tip& t) {
    Bytes b;
    put(b, 0, 4);
    put(b, uint64_t(spacing), 2);
    if (version == 2) put(b, text(u"Stamp"));
    b.push_back(1);
    for (const int x : {7, -3, 7 + t.h, -3 + t.w}) put(b, uint16_t(x), 2);
    put(b, frame(t.w, t.h));
    put(b, stored(t.w, t.gray, t.way));
    Bytes out;
    put(out, 2, 2);
    put(out, part(b, false));
    return out;
}
Bytes old_file(int version, const std::vector<Bytes>& brushes) {
    Bytes out;
    put(out, uint64_t(version), 2);
    put(out, brushes.size(), 2);
    for (const Bytes& b : brushes) put(out, b);
    return out;
}

}  // namespace

TEST_CASE("files of version 1 and 2 have round brushes and pictures") {
    for (const int version : {1, 2}) {
        const Bytes file = old_file(version, {old_round(25, 60, 50, 45, 80), old_picture(version, 40, L), old_round(0, 9, 100, 0, 100)});
        CHECK(is_photoshop(file));
        const Box box = from_photoshop(file, "Old");
        CHECK(box.name == "Old");
        CHECK(box.left_out.empty());
        REQUIRE(box.brushes.size() == 3);
        const Recipe &oval = box.brushes[0].recipe, &stamp = box.brushes[1].recipe;
        CHECK(oval.name == "Old 1");
        CHECK(oval.size == 60);
        CHECK(oval.roundness == 0.5f);
        CHECK(oval.angle == -45);
        CHECK(oval.hard == Approx(0.8));
        CHECK(oval.spacing == 0.25f);
        CHECK(oval.speed_spacing == 0);
        CHECK(stamp.name == (version == 2 ? "Stamp" : "Old 2"));
        CHECK(stamp.size == 3);
        CHECK(stamp.spacing == Approx(0.4));
        CHECK(stamp.tip->pixels() == L.gray);
        CHECK(box.brushes[2].recipe.spacing == 0.25f);
        CHECK(box.brushes[2].recipe.speed_spacing == 1);  // these files have a 0 if there is no spacing
        for (size_t n = 0; n < file.size(); n++) CHECK_THROWS_AS(from_photoshop({file.data(), n}, ""), BadFile);
    }
    CHECK(is_photoshop(old_file(1, {old_picture(1, 25, L)})));
    CHECK(from_photoshop(old_file(1, {old_round(25, 60, 50, 45, 80)}), "Single").brushes[0].recipe.name == "Single");
}

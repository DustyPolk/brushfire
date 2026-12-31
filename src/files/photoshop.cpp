// Brushes of Photoshop, in .abr files.
//
// Files of version 1 and 2 are a list of brushes with a handful of numbers each. Since version 6 there are blocks: `samp`
// has the tips, `patt` the patterns, and `desc` a tree of names and values with all the settings. Adobe has published how
// blocks, pictures and trees are stored, but not what the settings are called. That was seen in files of Photoshop. Where
// a comment says that something was measured, somebody painted with Photoshop and looked at the numbers of the pixels.
//
// What is broken inside of one brush costs only that brush. What is broken around them costs the file.
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <random>

#include "files/big_endian.hpp"
#include "files/brushes.hpp"

namespace files {

using namespace paint;

namespace {

constexpr size_t MOST_BRUSHES = 512, MOST_PICTURES = 20'000, MOST_VALUES = 500'000;
constexpr size_t LONGEST_TEXT = 200;      // bytes. It only has to do for names
constexpr int64_t LONGEST_SIDE = 30'000;  // of a picture, as everywhere in Photoshop
constexpr size_t BIGGEST = 64u << 20;     // bytes of a picture, or of each color of one, before it is made smaller
constexpr int DEEPEST = 32;               // how far lists and branches go into each other. Brushes need six

[[noreturn]] void damaged() { throw BadFile("it is damaged"); }

std::string letters(std::span<const uint8_t> s) { return {s.begin(), s.end()}; }

void put_letter(std::string& to, uint32_t c) {
    auto more = [&](int bits) { to += char(0x80 | (c >> bits & 0x3f)); };
    if (c < 0x80) {
        to += char(c);
    } else if (c < 0x800) {
        to += char(0xc0 | c >> 6);
        more(0);
    } else if (c < 0x10000) {
        to += char(0xe0 | c >> 12);
        more(6);
        more(0);
    } else {
        to += char(0xf0 | c >> 18);
        more(12);
        more(6);
        more(0);
    }
}

// Text in UTF-16. A zero ends it.
std::string text_in(BigEndian& in) {
    BigEndian units(in.take(uint64_t(in.u32()) * 2));
    std::string out;
    while (units.left() > 0 && out.size() < LONGEST_TEXT) {
        uint32_t c = units.u16();
        if (c == 0) break;
        if (c >= 0xd800 && c < 0xe000) {  // half of a letter. The other half comes next, or else it is none
            const uint32_t next = c < 0xdc00 && units.left() > 0 ? BigEndian(units).u16() : 0;
            const bool whole = next >= 0xdc00 && next < 0xe000;
            c = whole ? 0x10000 + ((c - 0xd800) << 10 | (next - 0xdc00)) : 0xfffd;
            if (whole) units.take(2);
        }
        put_letter(out, c < ' ' ? ' ' : c);
    }
    return out;
}
// Names that Photoshop translates look like "$$$/Presets/Brushes/Dot=Soft Dot".
std::string plain_name(const std::string& name) { return name.starts_with("$$$") ? name.substr(name.find('=') + 1) : name; }

// Pictures

// They take far less room in a file than in memory. Each is made smaller before the next one comes. So what counts for the memory is what
// stays, and what is unpacked only counts for the time that it takes.
class Room {
public:
    void unpack(uint64_t bytes) {
        if (bytes > BIGGEST) throw BadFile("a picture in it is too big");
        take(to_unpack_, bytes);
    }
    Picture keep(Picture p) {
        take(to_keep_, p->pixels().size());
        return p;
    }

private:
    static void take(uint64_t& left, uint64_t bytes) {
        if (bytes > left) throw BadFile("its pictures need too much memory");
        left -= bytes;
    }
    uint64_t to_unpack_ = 4ull << 30, to_keep_ = 256ull << 20;
};

struct Extent {
    size_t w, h;
    bool operator==(const Extent&) const = default;
};
Extent extent_in(BigEndian& in) {
    const int64_t top = in.i32(), left = in.i32(), bottom = in.i32(), right = in.i32();
    const int64_t w = right - left, h = bottom - top;
    if (w < 1 || h < 1 || w > LONGEST_SIDE || h > LONGEST_SIDE) damaged();
    return {size_t(w), size_t(h)};
}

// One row of PackBits. A byte below 128 says how many come after it, less one. One above 128 says how often the next one
// counts: 257 less that.
void unpack_row(BigEndian in, size_t bytes, std::vector<uint8_t>& out) {
    while (bytes > 0) {
        const unsigned says = in.u8();
        if (says == 128) continue;
        const size_t n = says < 128 ? says + 1 : 257 - says;
        if (n > bytes) damaged();
        if (says < 128) {
            const auto some = in.take(n);
            out.insert(out.end(), some.begin(), some.end());
        } else {
            out.insert(out.end(), n, in.u8());
        }
        bytes -= n;
    }
}

// What zlib has packed. Room is taken as it is needed, as the size may be a lie.
std::vector<uint8_t> unzipped(std::span<const uint8_t> packed, size_t size) {
    z_stream z{};
    if (inflateInit(&z) != Z_OK) damaged();
    z.next_in = const_cast<uint8_t*>(packed.data());
    z.avail_in = uInt(packed.size());
    std::vector<uint8_t> out;
    for (int state = Z_OK; state == Z_OK && out.size() < size;) {
        const size_t had = out.size();
        out.resize(std::min(size, had + std::max<size_t>(had, 1 << 16)));
        z.next_out = out.data() + had;
        z.avail_out = uInt(out.size() - had);
        state = inflate(&z, Z_NO_FLUSH);
        out.resize(out.size() - z.avail_out);
    }
    inflateEnd(&z);
    if (out.size() < size) damaged();
    return out;
}

// Numbers of one or two bytes, row by row. They come out with one byte each. `out` only grows with what is really there.
std::vector<uint8_t> pixels_in(BigEndian& in, Extent e, Room& room) {
    // The four kinds that Adobe describes. In the last one each number says by how much it is more than the one on its left.
    enum { RAW, ROWS, ZIPPED, ZIPPED_STEPS };
    const int bits = in.u16(), packing = in.u8();
    if ((bits != 8 && bits != 16) || packing > ZIPPED_STEPS) throw BadFile("it has a picture of a kind that is not known here");
    const size_t each = size_t(bits / 8), row = e.w * each;
    room.unpack(row * e.h);
    std::vector<uint8_t> out;
    if (packing == RAW) {
        const auto raw = in.take(row * e.h);
        out.assign(raw.begin(), raw.end());
    } else if (packing == ROWS) {
        BigEndian lengths(in.take(e.h * 2));
        out.reserve(row * e.h);
        for (size_t y = 0; y < e.h; y++) unpack_row(BigEndian(in.take(lengths.u16())), row, out);
    } else {
        out = unzipped(in.take(in.left()), row * e.h);
    }
    if (each == 1 && packing != ZIPPED_STEPS) return out;
    for (size_t y = 0; y < e.h; y++) {
        uint32_t value = 0;
        for (size_t x = 0; x < e.w; x++) {
            const uint8_t* at = &out[(y * e.w + x) * each];
            value = (packing == ZIPPED_STEPS ? value : 0) + (each == 1 ? at[0] : uint32_t(at[0]) << 8 | at[1]);
            out[y * e.w + x] = uint8_t(each == 1 ? value : value >> 8);
        }
    }
    out.resize(e.w * e.h);
    return out;
}

// Of a pattern only counts how bright it is, as a texture has no colors.
Picture brightness_in(BigEndian& in, uint32_t mode, Extent& e, Room& room, const std::string& name) {
    constexpr uint32_t INDEXED = 2, RGB = 3, CMYK = 4;
    std::span<const uint8_t> palette;
    if (mode == INDEXED) {
        palette = in.take(256 * 3);
        // Four bytes that nobody has explained may come before the list, which begins with a 3.
        if (BigEndian(in).u32() != 3) in.take(4);
    }
    in.take(8);  // the version of the list, and how long it is
    e = extent_in(in);
    in.take(4);  // how many planes there could be
    auto light = [](int r, int g, int b) { return uint8_t((77 * r + 151 * g + 28 * b) >> 8); };  // the weights of BT.601
    std::array<Picture, 4> planes;
    const size_t colors = mode == RGB ? 3 : mode == CMYK ? 4 : 1;
    for (size_t i = 0; i < colors; i++) {
        if (in.u32() == 0) damaged();  // there is nothing in this one
        BigEndian plane(in.take(in.u32()));
        plane.take(4);  // how many bits, which comes again
        if (extent_in(plane) != e) damaged();
        std::vector<uint8_t> pixels = pixels_in(plane, e, room);
        if (mode == INDEXED) for (uint8_t& p : pixels) p = light(palette[p * 3u], palette[p * 3u + 1], palette[p * 3u + 2]);
        planes[i] = picture_of(e.w, e.h, std::move(pixels), name);
    }
    if (colors == 1) return planes[0];  // which is how bright it is already
    std::vector<uint8_t> out = planes[0]->pixels();
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = light(out[i], planes[1]->pixels()[i], planes[2]->pixels()[i]);
        if (mode == CMYK) out[i] = uint8_t(out[i] * planes[3]->pixels()[i] / 255);  // ink is stored the other way round: 0 is most
    }
    return std::make_shared<const Gray>(planes[0]->w(), planes[0]->h(), std::move(out), name);
}

Picture mirrored(const Picture& p, bool across, bool along) {
    const size_t w = size_t(p->w()), h = size_t(p->h());
    std::vector<uint8_t> out(w * h);
    for (size_t y = 0; y < h; y++) {
        const uint8_t* row = &p->pixels()[(along ? h - 1 - y : y) * w];
        for (size_t x = 0; x < w; x++) out[y * w + x] = row[across ? w - 1 - x : x];
    }
    return std::make_shared<const Gray>(int(w), int(h), std::move(out), p->name());
}

// What brightness and contrast make of a value of a picture: (value - ½) slope + ½ + shift, but nothing below 0 or above 1.
struct Levels {
    float slope, shift;
};
Picture leveled(const Picture& p, Levels to) {
    std::vector<uint8_t> out = p->pixels();
    for (uint8_t& v : out) v = uint8_t(std::clamp((float(v) / 255 - 0.5f) * to.slope + 0.5f + to.shift, 0.f, 1.f) * 255 + 0.5f);
    return std::make_shared<const Gray>(p->w(), p->h(), std::move(out), p->name());
}

// Tips and patterns. They stay packed until a brush asks for them, as a file may have many that none of its brushes uses.
class Pictures {
public:
    struct Pattern {
        Picture picture;
        float shrunk;  // so many of its pixels became one, if it was too big
    };

    // `head` is how many bytes lie between the id of a tip and its picture. They say where it was cut out.
    void add_tips(std::span<const uint8_t> block, size_t head) {
        add(tips_, block, [&](BigEndian& in) {
            const std::string id = letters(in.take(in.u8()));
            in.take(head);
            return id;
        });
    }
    void add_patterns(std::span<const uint8_t> block) {
        add(patterns_, block, [](BigEndian in) {
            in.take(12);  // version, mode and size
            text_in(in);  // its name
            return letters(in.take(in.u8()));
        });
    }

    // These throw BadFile. A tip is called like the first brush that uses it.
    Picture tip(const std::string& id, const std::string& name) {
        Packed& p = find(tips_, id, "its tip is missing");
        if (!p.picture) {
            BigEndian in = p.data;
            const Extent e = extent_in(in);
            p.picture = room_.keep(picture_of(e.w, e.h, pixels_in(in, e, room_), name, BIGGEST_TIP));
        }
        return p.picture;
    }
    Pattern pattern(const std::string& id, const std::string& name) {
        Packed& p = find(patterns_, id, "it is not in the file");
        if (!p.picture) {
            BigEndian in = p.data;
            in.take(4);
            const uint32_t mode = in.u32();
            in.take(4);
            text_in(in);
            in.take(in.u8());
            Extent e;
            p.picture = room_.keep(brightness_in(in, mode, e, room_, name));
            p.shrunk = float(std::max(e.w, e.h)) / float(std::max(p.picture->w(), p.picture->h()));
        }
        return {p.picture, p.shrunk};
    }
    // One that was made from another one, which takes as much memory again.
    Picture changed(Picture p) { return room_.keep(std::move(p)); }

    std::vector<std::string> unused_tips() const {
        std::vector<std::string> out;
        for (const Packed& p : tips_.all) if (!p.picture) out.push_back(p.id);
        return out;
    }

private:
    struct Packed {
        std::string id;
        BigEndian data;
        Picture picture;
        float shrunk = 1;
    };
    // In the order of the file, and the place of each id.
    struct Shelf {
        std::vector<Packed> all;
        std::map<std::string, size_t> places;
    };

    // A block is a row of parts. Before each one is its length, and after it come up to three bytes to make it a multiple of four.
    template <class F> static void add(Shelf& to, std::span<const uint8_t> block, F id_of) {
        for (BigEndian in(block); in.left() > 3;) {
            const uint32_t length = in.u32();
            BigEndian part(in.take(length));
            in.take(std::min<size_t>(in.left(), -length % 4));
            if (to.all.size() == MOST_PICTURES) throw BadFile("it has too many pictures");
            try {
                const std::string id = id_of(part);
                to.places.try_emplace(id, to.all.size());
                to.all.push_back({id, part, nullptr});
            } catch (const BadFile&) {}  // without an id nobody can ask for it
        }
    }
    static Packed& find(Shelf& in, const std::string& id, const char* fault) {
        const auto it = in.places.find(id);
        if (it == in.places.end()) throw BadFile(fault);
        return in.all[it->second];
    }

    Shelf tips_, patterns_;
    Room room_;
};

// The tree of settings

// One thing in it: a number, a word, or a branch or list with more of them.
struct Node {
    std::string key, word;  // what it is called, and what it says. Of a branch, what kind of thing it describes
    float number = 0;       // 1 for a switch that is on
    std::vector<Node> parts;
    bool whole = false;     // a branch that could be read to its end

    // What is called so in a branch, or an empty one.
    const Node& operator[](std::string_view name) const {
        static const Node nothing;
        const auto it = std::find_if(parts.begin(), parts.end(), [&](const Node& n) { return n.key == name; });
        return it == parts.end() ? nothing : *it;
    }
    float value(std::string_view name, float otherwise = 0) const {
        const Node& n = (*this)[name];
        return n.key.empty() ? otherwise : n.number;
    }
    float percent(std::string_view name, float otherwise = 0) const { return value(name, otherwise * 100) / 100; }
    bool on(std::string_view name) const { return value(name) != 0; }
};

class TreeReader {
public:
    explicit TreeReader(BigEndian in) : in_(in) {}

    // If this throws, `to` still has all that came before.
    void branch(Node& to, int depth = 0) {
        text_in(in_);  // a name that is always empty
        to.word = word();
        for (uint32_t n = in_.u32(); n > 0; n--) {
            Node& next = grow(to);
            next.key = word();
            value(next, depth + 1);
        }
        to.whole = true;
    }

private:
    Node& grow(Node& to) {
        if (values_++ == MOST_VALUES) throw BadFile("it has too many settings");
        return to.parts.emplace_back();
    }
    std::string word() {
        const uint32_t n = in_.u32();
        return letters(in_.take(n == 0 ? 4 : n));
    }
    static float limited(double x) { return std::isfinite(x) ? float(std::clamp(x, -1e6, 1e6)) : 0; }

    void value(Node& to, int depth) {
        if (depth > DEEPEST) damaged();
        const std::string type = letters(in_.take(4));
        if (type == "Objc" || type == "GlbO") {
            branch(to, depth);
        } else if (type == "VlLs") {
            for (uint32_t n = in_.u32(); n > 0; n--) value(grow(to), depth + 1);
        } else if (type == "UntF") {
            in_.take(4);  // pixels, percent or degrees. That is always the same for the same setting
            to.number = limited(in_.f64());
        } else if (type == "doub") {
            to.number = limited(in_.f64());
        } else if (type == "long") {
            to.number = limited(in_.i32());
        } else if (type == "bool") {
            to.number = in_.u8() != 0;
        } else if (type == "TEXT") {
            to.word = text_in(in_);
        } else if (type == "enum") {
            word();  // what it is a choice of
            to.word = word();
        } else if (type == "type" || type == "GlbC") {
            text_in(in_);
            to.word = word();
        } else if (type == "comp") {
            in_.take(8);
        } else if (type == "alis" || type == "tdta") {
            in_.take(in_.u32());
        } else {
            damaged();  // nobody knows where this one ends
        }
    }

    BigEndian in_;
    size_t values_ = 0;
};

// What cannot be taken over

struct Lost {
    std::string brush;  // the one that is read right now
    std::vector<std::pair<std::string, std::vector<std::string>>> things;  // and which brushes have lost each of them

    void add(const std::string& thing) {
        auto it = std::find_if(things.begin(), things.end(), [&](const auto& t) { return t.first == thing; });
        if (it == things.end()) it = things.insert(it, {thing, {}});
        if (it->second.empty() || it->second.back() != brush) it->second.push_back(brush);
    }
    // For people: a line for each thing. If there are several brushes, it says which ones.
    std::vector<std::string> lines(bool several) const {
        constexpr size_t NAMED = 3;
        std::vector<std::string> out;
        for (const auto& [thing, brushes] : things) {
            std::string line = thing;
            if (several) {
                for (size_t i = 0; i < std::min(brushes.size(), NAMED); i++) line += (i == 0 ? " (“" : ", “") + brushes[i] + "”";
                line += brushes.size() > NAMED ? " and " + std::to_string(brushes.size() - NAMED) + " more)" : ")";
            }
            out.push_back(line);
        }
        return out;
    }
};

// From settings to recipes

// What a setting goes by, as files number it: in the order of the menu in the handbook of Photoshop. Some other readers of such
// files take 5 for the first direction and 6 for the direction. If they are right, a 6 still turns the tip with the stroke.
enum class Control { Off, Fade, Pressure, Tilt, Wheel, Turn, FirstDirection, Direction, Other };
Control control_of(const Node& dynamics) {
    const float n = dynamics.value("bVTy");
    return n > 0 ? Control(int(std::min(n, float(Control::Other)))) : Control::Off;
}
// For whatever nothing here can go by.
void lose(Lost& lost, const std::string& what, const Node& dynamics) {
    static const char* const NAMES[] = {"", "a fade", "pen pressure", "pen tilt", "the stylus wheel", "the turn of the pen",
                                        "the first direction of the stroke", "the direction of the stroke", "a control that is not known here"};
    const Control c = control_of(dynamics);
    if (c != Control::Off) lost.add(what + " by " + NAMES[int(c)]);
}
// How far a fade goes on, in widths of the brush. Files count the stamps.
float fade_length(const Node& dynamics, const Recipe& r) { return dynamics.value("fStp") * r.spacing; }

// How much two things take away together, one after the other.
float both(float a, float b) { return 1 - (1 - a) * (1 - b); }

// The names of the blend modes are short or long, depending on the version of Photoshop.
template <class T> using Names = std::pair<std::string_view, T>;
constexpr Names<Tone> TONES[] = {
    {"Nrml", Tone::Normal}, {"normal", Tone::Normal}, {"Mltp", Tone::Multiply}, {"multiply", Tone::Multiply}, {"Drkn", Tone::Darken},
    {"darken", Tone::Darken}, {"CBrn", Tone::ColorBurn}, {"colorBurn", Tone::ColorBurn}, {"linearBurn", Tone::LinearBurn},
    {"darkerColor", Tone::DarkerColor}, {"Lghn", Tone::Lighten}, {"lighten", Tone::Lighten}, {"Scrn", Tone::Screen}, {"screen", Tone::Screen},
    {"CDdg", Tone::ColorDodge}, {"colorDodge", Tone::ColorDodge}, {"linearDodge", Tone::Add}, {"lighterColor", Tone::LighterColor},
    {"Ovrl", Tone::Overlay}, {"overlay", Tone::Overlay}, {"SftL", Tone::SoftLight}, {"softLight", Tone::SoftLight}, {"HrdL", Tone::HardLight},
    {"hardLight", Tone::HardLight}, {"vividLight", Tone::VividLight}, {"linearLight", Tone::LinearLight}, {"pinLight", Tone::PinLight},
    {"hardMix", Tone::HardMix}, {"Dfrn", Tone::Difference}, {"difference", Tone::Difference}, {"Xclu", Tone::Exclusion},
    {"exclusion", Tone::Exclusion}, {"blendSubtraction", Tone::Subtract}, {"blendDivide", Tone::Divide}, {"H   ", Tone::Hue}, {"hue", Tone::Hue},
    {"Strt", Tone::Saturation}, {"saturation", Tone::Saturation}, {"Clr ", Tone::Color}, {"color", Tone::Color}, {"Lmns", Tone::Luminosity},
    {"luminosity", Tone::Luminosity},
};
constexpr Names<Cut> CUTS[] = {
    {"Mltp", Cut::Multiply}, {"multiply", Cut::Multiply}, {"Drkn", Cut::Darken}, {"darken", Cut::Darken}, {"CBrn", Cut::ColorBurn},
    {"colorBurn", Cut::ColorBurn}, {"linearBurn", Cut::LinearBurn}, {"Sbtr", Cut::Subtract}, {"subtract", Cut::Subtract},
    {"blendSubtraction", Cut::Subtract}, {"Hght", Cut::Height}, {"height", Cut::Height}, {"linearHeight", Cut::LinearHeight},
    {"hardMix", Cut::HardMix}, {"Ovrl", Cut::Overlay}, {"overlay", Cut::Overlay}, {"CDdg", Cut::ColorDodge}, {"colorDodge", Cut::ColorDodge},
};
template <class T, size_t N> const T* find(const Names<T> (&table)[N], std::string_view word) {
    const auto it = std::find_if(std::begin(table), std::end(table), [&](const auto& row) { return row.first == word; });
    return it == std::end(table) ? nullptr : &it->second;
}

// The part of a brush that is called "Brush Tip Shape" in Photoshop. The second brush has one as well.
void put_tip(Recipe& r, const Node& tip, Pictures& pictures, Lost& lost) {
    r.size = tip.value("Dmtr", 30);
    r.hard = tip.percent("Hrdn", 1);  // means the same, as our round tip is a measured one
    r.spacing = tip.percent("Spcn", 0.25f);
    r.roundness = tip.percent("Rndn", 1);
    r.angle = -tip.value("Angl");     // Photoshop turns it the other way
    if (r.spacing > 3) lost.add("Gaps of more than 300%");
    // Without a spacing there is a stamp for each report of the hand, so the gaps get wider the faster it is.
    if (tip.value("Intr", 1) == 0) r.speed_spacing = 1;
    if (tip.word == "sampledBrush") {
        r.tip = pictures.tip(tip["sampledData"].word, lost.brush);
        if (tip.on("flipX") || tip.on("flipY")) r.tip = pictures.changed(mirrored(r.tip, tip.on("flipX"), tip.on("flipY")));
    } else if (tip.word == "dBrush") {
        lost.add("Its bristles: a plain tip takes their place");
        if (tip.value("Shp ") >= 5) r.roundness = 0.25f;  // after five round kinds of bristles come five flat ones
    } else if (tip.word == "dTips") {
        lost.add("Its tip that wears down or sprays: a round one takes its place");
    }
}

void put_shape(Recipe& r, const Node& p, Lost& lost) {
    if (!p.on("useTipDynamics")) return;
    r.flip_x = p.on("flipX");
    r.flip_y = p.on("flipY");
    // The least diameter and roundness are what is left under the lightest hand and with the worst luck, as was measured. So
    // chance and pen can take away the rest, and no more.
    const float smaller = 1 - p.percent("minimumDiameter"), flatter = 1 - p.percent("minimumRoundness");

    const Node& size = p["szVr"];
    r.size_jitter = size.percent("jitter") * smaller;
    switch (control_of(size)) {
        case Control::Pressure: r.pressure_size = smaller; break;
        // Measured: a pen that lies flat makes the tip longer by the tilt scale, and half the tilt by half of that. Ours
        // begins at 30° and is through at 60°. Over all angles it is closest with 0.8 times as much.
        case Control::Tilt: r.tilt_size = 0.8f * p.percent("tiltScale"); break;
        case Control::Fade:
            r.taper_end = fade_length(size, r);
            r.taper_size = smaller;
            r.taper_tip = 0;  // as evenly as a taper goes here
            lost.add("The fade of its size: strokes get thin at their end instead");
            break;
        default: lose(lost, "Size", size);
    }

    const Node& angle = p["angleDynamics"];
    r.angle_jitter = angle.percent("jitter");  // 100 % is up to half a turn either way, here and there
    switch (control_of(angle)) {
        case Control::Direction: r.rotation = 1; break;
        case Control::FirstDirection:
            r.rotation = 1;
            lost.add("An angle that stays as the stroke began: the tip keeps turning with the stroke instead");
            break;
        case Control::Turn: r.turned_by = Turner::Twist; break;
        // Measured: the tip lies across the way that the pen leans. Here it lies along it. An angle of 90° more would set that
        // right, but it would also turn the tip under a mouse, which never leans.
        case Control::Tilt:
            r.turned_by = Turner::Lean;
            lost.add("A quarter turn of its tip while the pen is tilted");
            break;
        default: lose(lost, "Angle", angle);
    }

    const Node& round = p["roundnessDynamics"];
    r.roundness_jitter = round.percent("jitter") * flatter;
    switch (control_of(round)) {
        case Control::Pressure: r.pressure_roundness = flatter; break;
        case Control::Tilt: r.tilt_roundness = flatter; break;  // measured: full with an upright pen, as here
        default: lose(lost, "Roundness", round);
    }
    if (p.on("brushProjection")) lost.add("The projection of its tip when the pen is tilted");
}

// The second brush has this as well.
void put_scatter(Recipe& r, const Node& p, Lost& lost) {
    if (!p.on("useScatter")) return;
    const Node &scatter = p["scatterDynamics"], &count = p["countDynamics"];
    r.lateral_jitter = scatter.percent("jitter");  // taken as widths of the brush to either side, as ours is
    if (p.on("bothAxes")) r.linear_jitter = r.lateral_jitter;
    if (r.lateral_jitter > 2) lost.add("Scattering by more than 200%");
    r.count = int(std::lround(p.value("Cnt ", 1)));
    r.count_jitter = count.percent("jitter");
    lose(lost, "Scattering", scatter);
    lose(lost, "Count", count);
}

// Measured: brightness moves all values by so many of 255. Contrast then makes them differ more, but a negative one makes them
// differ less before that.
Levels levels_of(const Node& p) {
    const float contrast = p.percent("textureContrast"), bright = p.value("textureBrightness") / 255;
    const float slope = contrast > 0 ? 1 / std::max(1 - contrast, 0.01f) : 1 + contrast;
    return {slope, contrast > 0 ? bright * slope : bright};
}

// The two height modes. Measured: there the pattern `m` is a relief, and paint of the coverage `a` fills it up to q = 12 depth a.
// What is left is q - m, so bright places stay free, and a deeper texture shows less. Linear height leaves q (1 - m) of faint
// paint, where q < 1. If solid paint reaches 1.9 or higher, our Height with an inverted grain does the same, but for that
// faint paint. Below 1.6 it is closer to multiply with what is left where a = 1, and solid paint is exact then.
void put_relief(Recipe& r, Levels& levels) {
    const float reach = 12 * r.grain_depth;
    const bool high = reach >= 1.6f;
    const float most = high ? 1 : reach, steep = high ? 0.9f / (reach - 1) : r.grain_cut == Cut::LinearHeight ? std::min(1.f, reach) : 1;
    levels.shift = (r.grain_inverted ? most - steep : 1 - most) + steep * (0.5f + levels.shift) - 0.5f;
    levels.slope *= steep;
    r.grain_inverted = !r.grain_inverted;
    r.grain_cut = high ? Cut::Height : Cut::Multiply;
    r.grain_depth = high ? std::min(1.f, (1 - 1 / reach) / 0.9f) : 1;
}

void put_texture(Recipe& r, const Node& p, Pictures& pictures, Lost& lost) {
    const float deep = p.percent("textureDepth", 1);
    if (!p.on("useTexture") || deep <= 0) return;
    const Node& pattern = p["Txtr"];
    try {
        const auto [picture, shrunk] = pictures.pattern(pattern["Idnt"].word, plain_name(pattern["Nm  "].word));
        r.grain = picture;
        r.grain_scale = p.percent("textureScale", 1) * shrunk;
    } catch (const BadFile& bad) {
        lost.add(std::string("Its texture: ") + bad.what());
        return;
    }
    const Cut* cut = find(CUTS, p["textureBlendMode"].word);
    if (!cut) lost.add("The mode of its texture: it is multiplied instead");
    r.grain_cut = cut ? *cut : Cut::Multiply;
    r.grain_depth = deep;
    r.grain_inverted = p.on("InvT");
    const bool relief = r.grain_cut == Cut::Height || r.grain_cut == Cut::LinearHeight;
    Levels levels = levels_of(p);
    // Our grain has room for a shift of 1, and its values stop at 0 and 1 only at the very end. In Photoshop they stop before
    // the relief as well. Where that makes a difference, the picture itself gets the new values.
    if (std::abs(levels.shift) > 1 || (relief && levels.slope / 2 + std::abs(levels.shift) > 0.5f)) {
        r.grain = pictures.changed(leveled(r.grain, levels));
        levels = {1, 0};
    }
    if (relief) put_relief(r, levels);
    r.grain_brightness = levels.shift;
    r.grain_contrast = (levels.slope - 1) / (levels.slope + 1);  // as our slope is (1 + contrast) / (1 - contrast)
    if (!p.on("TxtC")) return;

    // Each stamp is cut on its own, but the pattern still lies as if it were fixed to the canvas.
    r.grain_moves = true;
    r.grain_offset = false;
    const Node& depth = p["textureDepthDynamics"];
    if (relief) {
        if (depth.value("jitter") > 0) lost.add("Chance in the depth of its texture");
        lose(lost, "The depth of its texture", depth);
        return;
    }
    const float less = std::max(1 - p.percent("minimumDepth") / deep, 0.f);  // what chance and pen can take away
    r.grain_depth_jitter = depth.percent("jitter") * less;
    if (control_of(depth) == Control::Pressure) r.grain_depth_pressure = less;
    else lose(lost, "The depth of its texture", depth);
}

void limit(Recipe& r) {
    for (const Setting& s : settings()) s.set(r, s.get(r));
}

void put_second(Recipe& r, const Node& dual, Pictures& pictures, Lost& lost) {
    if (!dual.on("useDualBrush")) return;
    Recipe second;
    try {
        put_tip(second, dual["Brsh"], pictures, lost);
    } catch (const BadFile& bad) {
        lost.add(std::string("Its second brush: ") + bad.what());
        return;
    }
    put_scatter(second, dual, lost);
    second.flip_x = second.flip_y = dual.on("Flip");
    r.second_size = second.size / std::max(r.size, 1.f);
    const Cut* cut = find(CUTS, dual["BlnM"].word);
    if (!cut) lost.add("The mode of its second brush: it is multiplied instead");
    r.second_cut = cut ? *cut : Cut::Multiply;
    limit(second);
    r.second = std::make_shared<const Recipe>(std::move(second));
}

void put_colors(Recipe& r, const Node& p, Lost& lost) {
    if (!p.on("useColorDynamics")) return;
    const bool each = p.value("colorDynamicsPerTip", 1) != 0;  // older versions had no choice
    const Node& second = p["clVr"];
    (each ? r.stamp_hue : r.stroke_hue) = p.percent("H   ");
    (each ? r.stamp_saturation : r.stroke_saturation) = p.percent("Strt");
    // Photoshop has one number for lighter and darker. We have two, and chance goes by both.
    (each ? r.stamp_lightness : r.stroke_lightness) = p.percent("Brgh") / 2;
    (each ? r.stamp_darkness : r.stroke_darkness) = p.percent("Brgh") / 2;
    (each ? r.stamp_second : r.stroke_second) = second.percent("jitter");
    if (control_of(second) == Control::Pressure) r.pressure_second = -1;  // a light hand brings the background color
    else lose(lost, "The second color", second);
    if (p.value("purity") != 0) lost.add("The purity of its color");
}

// "Transfer" in Photoshop, and "Other Dynamics" before that.
void put_transfer(Recipe& r, const Node& p, Lost& lost) {
    if (!p.on("usePaintDynamics")) return;
    const Node &opacity = p["opVr"], &flow = p["prVr"];
    const float clearer = 1 - opacity.percent("Mnm "), less = 1 - flow.percent("Mnm ");
    // There is no chance in our flow. On a single stamp it does the same as one in the opacity.
    r.opacity_jitter = both(opacity.percent("jitter") * clearer, flow.percent("jitter") * less);
    // Our fall off leaves nothing, and ends a stroke after 0.5 + 60 (1 - fall_off)² widths. So it cannot take the place of every fade.
    auto fades = [&](const Node& dynamics) {
        return control_of(dynamics) == Control::Fade && dynamics.value("Mnm ") <= 0 && fade_length(dynamics, r) < 60;
    };
    if (fades(opacity) || fades(flow)) {
        const float length = fade_length(fades(opacity) ? opacity : flow, r);
        r.fall_off = 1 - std::sqrt(std::max((length - 0.5f) / 60, 0.f));
    }
    if (control_of(opacity) == Control::Pressure) r.pressure_opacity = clearer;
    else if (!fades(opacity)) lose(lost, "Opacity", opacity);
    if (control_of(flow) == Control::Pressure) r.pressure_flow = less;
    else if (!fades(flow)) lose(lost, "Flow", flow);
}

// What stood in the bar above the picture when the brush was saved. Not all files have it.
void put_tool(Recipe& r, const Node& tool, Lost& lost) {
    r.opacity = tool.percent("Opct", 1);
    r.flow = tool.percent("flow", 1);
    if (tool.value("smoothing", 1) != 0) r.smooth = tool.percent("Smoo");
    const std::string& mode = tool["Md  "].word;
    if (mode == "Clar" || tool.word == "ErTl") r.does = Does::Erase;  // the mode "Clear", and the eraser
    else if (tool.word == "SmTl") r.does = Does::Blend;               // the smudge tool
    else if (const Tone* tone = find(TONES, mode)) r.tone = *tone;
    else if (!mode.empty()) lost.add("Its blend mode: it paints in Normal instead");
    if (tool.word == "MixB") lost.add("The way it mixes with wet paint: it paints as a plain brush instead");
    if (tool.word == "PcTl") lost.add("The jagged edge of the pencil tool: it is smooth instead");
    // Measured: these two buttons go before what the brush itself says about the pen.
    if (tool.on("usePressureOverridesSize")) {
        r.pressure_size = 1;
        r.tilt_size = r.taper_end = 0;
    }
    if (tool.on("usePressureOverridesOpacity")) r.pressure_opacity = 1;
}

// A pose holds the pen for the hand. If it sets the pressure, all that goes by pressure is settled once and for all.
void put_pose(Recipe& r, const Node& p, Lost& lost) {
    if (!p.on("useBrushPose")) return;
    if (p.on("overridePosePressure")) {
        const float missing = 1 - p.percent("brushPosePressure", 1);
        auto settle = [&](float& value, float& by) {
            value *= 1 - by * missing;
            by = 0;
        };
        settle(r.size, r.pressure_size);
        settle(r.opacity, r.pressure_opacity);
        settle(r.flow, r.pressure_flow);
        settle(r.roundness, r.pressure_roundness);
        settle(r.grain_depth, r.grain_depth_pressure);
    }
    const bool leans = p.on("overridePoseTiltX") || p.on("overridePoseTiltY");
    if (leans || p.on("overridePoseAngle")) lost.add("The tilt and turn that its pose gives to the pen");
}

// The switches at the end of the list in Photoshop.
void put_extras(Recipe& r, const Node& p, Lost& lost) {
    r.sprays = p.on("Rpt ");
    if (p.on("Wtdg")) {
        // Measured: such a stroke covers 59 % in its middle and 75 % at its rim. So all of it is clearer, and the rim is laid
        // over itself once more.
        r.opacity *= 0.6f;
        r.burnt_edges = 0.6f;
        r.burnt_tone = Tone::Normal;
    }
    if (p.on("Nose") && r.grain) {
        lost.add("Its noise, as it has a texture already");
    } else if (p.on("Nose")) {
        // Faint parts of the tip fall apart into dots. That is what a hard mix with chance does to them.
        static const Picture noise = [] {
            constexpr int SIDE = 256;
            std::mt19937 random(1);
            std::vector<uint8_t> out(SIDE * SIDE);
            for (uint8_t& b : out) b = uint8_t(random() >> 24);
            return std::make_shared<const Gray>(SIDE, SIDE, std::move(out), "Noise");
        }();
        r.grain = noise;
        r.grain_cut = Cut::HardMix;
        r.grain_moves = true;
    }
}

Recipe recipe_of(const Node& p, Pictures& pictures, Lost& lost) {
    Recipe r;
    put_tip(r, p["Brsh"], pictures, lost);
    if (r.size > 500) lost.add("Sizes above 500 px");
    put_shape(r, p, lost);
    put_scatter(r, p, lost);
    put_texture(r, p, pictures, lost);
    put_second(r, p["dualBrush"], pictures, lost);
    put_colors(r, p, lost);
    put_transfer(r, p, lost);
    put_tool(r, p["toolOptions"], lost);
    put_pose(r, p, lost);
    put_extras(r, p, lost);
    return r;
}

// If there is nothing but a tip.
Recipe plain(Picture tip) {
    Recipe r;
    r.size = float(std::max(tip->w(), tip->h()));
    r.spacing = 0.25f;  // as every new brush of Photoshop has it
    r.tip = std::move(tip);
    return r;
}

// A brush of version 1 or 2. A round one has no name.
Recipe old_brush(BigEndian in, bool round, bool named, Room& room, Lost& lost) {
    Recipe r;
    in.take(4);  // nobody knows what they are for
    const int spacing = in.u16();
    if (round) {
        r.size = in.u16();
        r.roundness = float(in.u16()) / 100;
        r.angle = -float(in.i16());
        r.hard = float(in.u16()) / 100;
    } else {
        if (named)
            if (std::string name = plain_name(text_in(in)); !name.empty()) lost.brush = std::move(name);
        in.take(1 + 4 * 2);  // whether its edge is smooth, and its frame in small numbers, which comes again in big ones
        const Extent e = extent_in(in);
        r = plain(room.keep(picture_of(e.w, e.h, pixels_in(in, e, room), lost.brush, BIGGEST_TIP)));
    }
    r.spacing = spacing > 0 ? float(spacing) / 100 : 0.25f;
    if (spacing == 0) r.speed_spacing = 1;  // as in `put_tip`
    return r;
}

class Collector {
public:
    // `make` gives a brush and may change its name in `Lost`. If it throws BadFile, there is no such brush.
    template <class F> void add(const std::string& name, F make) {
        if (box_.brushes.size() == MOST_BRUSHES) {
            too_many_++;
            return;
        }
        lost_.brush = name;
        try {
            Recipe r = make(lost_);
            r.name = lost_.brush;
            limit(r);
            const bool there = std::any_of(box_.brushes.begin(), box_.brushes.end(), [&](const Kept& k) { return k.recipe == r; });
            if (!there) box_.brushes.push_back({std::move(r), {}});
        } catch (const BadFile& bad) {
            fault_ = bad.what();
            lost_.add("The whole brush: " + fault_);
        }
    }
    Box box(const std::string& name) {
        if (box_.brushes.empty()) throw BadFile(fault_.empty() ? "there is no brush in it" : fault_);
        const bool several = box_.brushes.size() > 1;
        if (several) box_.name = name;
        box_.left_out = lost_.lines(several);
        if (too_many_ > 0) box_.left_out.push_back(std::to_string(too_many_) + " more brushes: a set has room for " + std::to_string(MOST_BRUSHES));
        return std::move(box_);
    }

private:
    Box box_;
    Lost lost_;
    size_t too_many_ = 0;
    std::string fault_;
};

void read_old(BigEndian in, bool named, const std::string& name, Collector& to) {
    Room room;
    const int count = in.u16();
    for (int i = 1; i <= count; i++) {
        const int kind = in.u16();
        const BigEndian one(in.take(in.u32()));
        if (kind != 1 && kind != 2) damaged();
        to.add(count > 1 ? name + " " + std::to_string(i) : name, [&](Lost& lost) { return old_brush(one, kind == 1, named, room, lost); });
    }
}

bool at_block(BigEndian in) { return in.left() >= 4 && letters(in.take(4)) == "8BIM"; }

void read_new(BigEndian in, const std::string& name, Collector& to) {
    const size_t head = in.u16() == 1 ? 10 : 264;
    Pictures pictures;
    std::span<const uint8_t> described;
    while (at_block(in)) {
        in.take(4);
        const std::string key = letters(in.take(4));
        const auto block = in.take(in.u32());
        if (key == "samp") pictures.add_tips(block, head);
        else if (key == "patt") pictures.add_patterns(block);
        else if (key == "desc") described = block;
        // They should be a multiple of four bytes long, but not every program that writes such files sees to that.
        for (int i = 0; i < 3 && in.left() > 0 && !at_block(in); i++) in.take(1);
    }
    if (in.left() > 0 && described.empty()) damaged();

    Node all;
    try {
        BigEndian tree(described);
        tree.take(4);  // the version of the tree
        TreeReader(tree).branch(all);
    } catch (const BadFile&) {}  // what came before is there
    const auto& presets = all["Brsh"].parts;
    for (size_t i = 0; i < presets.size(); i++) {
        const Node& p = presets[i];
        if (!p.whole || p["Brsh"].key.empty()) continue;
        std::string own = plain_name(p["Nm  "].word);
        if (own.empty()) own = presets.size() > 1 ? name + " " + std::to_string(i + 1) : name;
        to.add(own, [&](Lost& lost) { return recipe_of(p, pictures, lost); });
    }
    if (all.whole && !presets.empty()) return;

    // The settings of some or all brushes cannot be read. Their tips can.
    const auto tips = pictures.unused_tips();
    for (size_t i = 0; i < tips.size(); i++) {
        to.add(tips.size() > 1 ? name + " " + std::to_string(i + 1) : name, [&](Lost& lost) {
            Recipe r = plain(pictures.tip(tips[i], lost.brush));
            lost.add("Its settings: they cannot be read, so only its tip is as it was");
            return r;
        });
    }
}

}  // namespace

bool is_photoshop(std::span<const uint8_t> data) {
    try {
        BigEndian in(data);
        const int version = in.u16(), next = in.u16();
        if (version >= 6 && version <= 10) return (next == 1 || next == 2) && at_block(in);
        // The old ones have no mark. But the first brush says of what kind it is and how long, and a round one is always 14 bytes.
        const int kind = in.u16();
        const size_t size = in.u32();
        return (version == 1 || version == 2) && next > 0 && in.left() >= size && (kind == 1 ? size == 14 : kind == 2 && size > 34);
    } catch (const BadFile&) { return false; }
}

Box from_photoshop(std::span<const uint8_t> data, const std::string& name) {
    BigEndian in(data);
    const int version = in.u16();
    Collector all;
    if (version == 1 || version == 2) read_old(in, version == 2, name, all);
    else if (version >= 6 && version <= 10) read_new(in, name, all);
    else throw BadFile("it is of a version of Photoshop that is not known here");
    return all.box(name);
}

}  // namespace files

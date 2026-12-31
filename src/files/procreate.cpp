// Brushes of Procreate. Each of them is a folder in a ZIP file, with its settings in a keyed archive and with its tip and its
// grain in pictures. Procreate says nowhere what its numbers mean. So the factors here were measured on strokes that it had
// painted into its files itself, or they are what fits the words of its handbook best. The lines that use them say which.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <compare>
#include <initializer_list>
#include <map>
#include <set>

#include "files/brushes.hpp"
#include "files/format.hpp"
#include "files/plist.hpp"
#include "files/zip.hpp"
#include "paint/sources.hpp"

namespace files {

namespace {

using paint::Bend;
using paint::Cut;
using paint::Glaze;
using paint::Recipe;
using paint::Tone;

constexpr const char* SETTINGS = "Brush.archive";
constexpr const char* LIST = "brushset.plist";
constexpr const char* SECOND = "Sub01/";

constexpr size_t MOST_BRUSHES = 512;
constexpr size_t MOST_SETTINGS = 1u << 20;    // bytes of the settings of one brush, which mostly have 9 kB, and of the list of a set
constexpr size_t MOST_UNPACKED = 512u << 20;  // bytes of all that is unpacked
constexpr size_t MOST_PIXELS = 1u << 30;      // of all pictures together
constexpr size_t BIGGEST = 32'000'000;        // pixels of the biggest picture that `decode_image` reads
constexpr int MOST_DEEP = 3;                  // files that lie in other files

// Keeps to the limits of the setting.
void put(Recipe& r, const char* key, float value) { paint::setting(key)->set(r, value); }

// A name in one line that is not longer than anybody wants to read.
std::string tidy(std::string_view text) {
    std::string name = as_utf8({reinterpret_cast<const uint8_t*>(text.data()), text.size()});
    for (char& c : name)
        if (uint8_t(c) < 0x20 || c == 0x7f) c = ' ';
    name.erase(0, std::min(name.find_first_not_of(' '), name.size()));
    size_t most = std::min<size_t>(name.size(), 120);
    while (most < name.size() && (uint8_t(name[most]) & 0xc0) == 0x80) most--;  // not in the middle of a letter
    name.resize(most);
    name.erase(name.find_last_not_of(' ') + 1);
    return name;
}

// The settings of one brush, by the names that Procreate gives them.
class Settings {
public:
    explicit Settings(const Bytes& data) : archive_(data), brush_(archive_.find("SilicaBrush")) {
        if (!brush_) throw BadFile("there is no brush in it");
    }
    Settings(const Settings&) = delete;
    Settings& operator=(const Settings&) = delete;

    std::optional<float> number(std::string_view key) const {
        const Plist* p = archive_.at(*brush_, key);
        if (const bool* b = p ? p->as<bool>() : nullptr) return *b ? 1.0f : 0.0f;
        const double* d = p ? p->as<double>() : nullptr;
        if (!d || !std::isfinite(*d)) return {};
        return float(std::clamp(*d, -1e6, 1e6));  // no setting goes that far
    }
    float number(std::string_view key, float missing) const { return number(key).value_or(missing); }
    bool on(std::string_view key, bool missing = false) const { return number(key, missing) != 0; }

    // Another app, ProCraft, writes such files too, and with some of the same numbers it paints otherwise. Its files have settings that
    // only the newest ones of Procreate have. But in every file of Procreate there is a color, and in its files there is none.
    bool is_of_procraft() const { return archive_.at(*brush_, "dynamicsPressureOverall") && !archive_.at(*brush_, "color"); }

    std::string text(std::string_view key) const {
        const Plist* p = archive_.at(*brush_, key);
        const std::string* s = p ? p->as<std::string>() : nullptr;
        return s ? *s : "";
    }

    std::optional<Bend> curve(std::string_view key) const {
        const Plist* line = archive_.at(*brush_, key);
        const Plist* points = line ? archive_.at(*line, "points") : nullptr;
        const Plist::List* list = points ? points->as<Plist::List>() : nullptr;
        if (!list) return {};
        std::vector<Bend::Knot> knots;
        for (const Plist& one : *list) {
            const Plist* p = archive_.behind(&one);
            if (const auto knot = p && p->as<std::string>() ? knot_of(*p->as<std::string>()) : std::nullopt) knots.push_back(*knot);
        }
        // Theirs may have more knots than ours. Then every so many of them are kept, with the last one.
        std::sort(knots.begin(), knots.end(), [](Bend::Knot a, Bend::Knot b) { return a.x < b.x; });
        if (const size_t n = knots.size(); n > Bend::MOST) {
            for (size_t i = 0; i < Bend::MOST; i++) knots[i] = knots[i * (n - 1) / (Bend::MOST - 1)];
            knots.resize(Bend::MOST);
        }
        return Bend(std::move(knots));
    }

private:
    // {0.25, 0.33}
    static std::optional<Bend::Knot> knot_of(std::string_view text) {
        float xy[2] = {};
        for (float& v : xy) {
            text.remove_prefix(std::min(text.find_first_of("-.0123456789"), text.size()));
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), v);
            if (error != std::errc{}) return {};
            text.remove_prefix(size_t(end - text.data()));
        }
        return Bend::Knot{xy[0], xy[1]};
    }

    Archive archive_;
    const Plist* brush_;
};

// Settings that mean the same in both programs and go by the same numbers.
struct Same { const char *theirs, *ours; };
constexpr Same SAME[] = {
    {"dynamicsFalloff", "fall_off"},
    {"plotSmoothing", "smoothing"},
    {"dynamicsPressureSmoothing", "pressure_smoothing"},
    {"plotMovingAverageStabilization", "stabilization"},
    {"plotFFTSmoothingAmount", "motion_filtering"},
    {"plotFFTSmoothingBias", "expression"},
    {"shapeRotation", "rotation"},
    {"shapeScatter", "angle_jitter"},  // measured on seven stamps: 1 is up to half a turn to either side
    {"shapeRandomise", "randomized"},
    {"shapeCountJitter", "count_jitter"},
    {"shapeFlipXJitter", "flip_x"},
    {"shapeFlipYJitter", "flip_y"},
    {"shapeRoundness", "roundness"},
    {"jitterShapeRoundness", "roundness_jitter"},
    {"jitterShapeRoundnessX", "width_jitter"},
    {"dynamicsJitterHue", "stamp_hue"},
    {"dynamicsJitterSaturation", "stamp_saturation"},
    {"dynamicsJitterLightness", "stamp_lightness"},
    {"dynamicsJitterDarkness", "stamp_darkness"},
    {"jitterSecondary", "stamp_second"},
    {"dynamicsJitterStrokeHue", "stroke_hue"},
    {"dynamicsJitterStrokeSaturation", "stroke_saturation"},
    {"dynamicsJitterStrokeLightness", "stroke_lightness"},
    {"dynamicsJitterStrokeDarkness", "stroke_darkness"},
    {"jitterStrokeSecondary", "stroke_second"},
    {"dynamicsPressureHue", "pressure_hue"},
    {"dynamicsPressureSaturation", "pressure_saturation"},
    {"dynamicsPressureSecondaryColor", "pressure_second"},
    {"dynamicsTiltHue", "tilt_hue"},
    {"dynamicsTiltSaturation", "tilt_saturation"},
    {"dynamicsTiltSecondaryColor", "tilt_second"},
    {"dynamicsSpeedSize", "speed_size"},
    {"dynamicsSpeedOpacity", "speed_opacity"},
    {"dynamicsJitterSize", "size_jitter"},
    {"dynamicsJitterOpacity", "opacity_jitter"},
    {"dynamicsPressureSize", "pressure_size"},
    {"dynamicsPressureOpacityTransfer", "pressure_opacity"},
    {"dynamicsPressureOpacity", "pressure_flow"},  // the name is older than the slider for the opacity
    {"dynamicsTiltSize", "tilt_size"},
    {"dynamicsTiltOpacity", "tilt_opacity"},
    {"burntEdgesAmount", "burnt_edges"},
};
constexpr Same SAME_OF_GRAIN[] = {
    {"textureMovement", "grain_movement"},
    {"textureRotation", "grain_rotation"},
    {"grainDepth", "grain_depth"},
    {"grainDepthJitter", "grain_depth_jitter"},
    {"textureOffsetJitter", "grain_offset"},
    {"textureBrightness", "grain_brightness"},
    {"textureContrast", "grain_contrast"},
    {"textureDepthTilt", "grain_depth_tilt"},
};
constexpr Same SAME_IF_WET[] = {
    {"dynamicsMix", "dilution"},
    {"dynamicsBlur", "blur"},
    {"dynamicsBlurJitter", "blur_jitter"},
    {"dynamicsWetnessJitter", "wetness_jitter"},
};

// Settings that something of the pen may drive in Procreate, one by one, which it cannot do here.
struct Driven { const char *theirs, *ours, *by; };
constexpr Driven DRIVEN[] = {
    {"dynamicsPressurePlotSpacingJitter", "spacing_jitter", "pressure"},
    {"dynamicsPressurePlotJitterCurve", "lateral_jitter", "pressure"},
    {"dynamicsPressurePlotJitterLongitudinalCurve", "linear_jitter", "pressure"},
    {"dynamicsPressureShapeScatterCurve", "angle_jitter", "pressure"},
    {"dynamicsPressureStampCountCurve", "count", "pressure"},
    {"dynamicsPressureStampCountJitterCurve", "count_jitter", "pressure"},
    {"dynamicsPressureShapeRoundessVerticalJitterCurve", "roundness_jitter", "pressure"},  // they are spelled like that
    {"dynamicsPressureShapeRoundessHorizontalJitterCurve", "width_jitter", "pressure"},
    {"dynamicsPressureGrainMovementCurve", "grain_movement", "pressure"},
    {"dynamicsPressureGrainScaleCurve", "grain_scale", "pressure"},
    {"dynamicsPressureGrainZoomCurve", "grain_zoom", "pressure"},
    {"dynamicsPressureGrainDepthJitterCurve", "grain_depth_jitter", "pressure"},
    {"dynamicsPressureDilutionCurve", "dilution", "pressure"},
    {"dynamicsPressureCharge", "charge", "pressure"},
    {"dynamicsPressureAttackCurve", "attack", "pressure"},
    {"dynamicsPressureWetPullCurve", "pull", "pressure"},
    {"dynamicsPressureGradeCurve", "grade", "pressure"},
    {"dynamicsPressureBlurCurve", "blur", "pressure"},
    {"dynamicsPressureBlurJitterCurve", "blur_jitter", "pressure"},
    {"dynamicsPressureWetnessCurve", "wetness_jitter", "pressure"},
    {"dynamicsPressureHueJitterCurve", "stamp_hue", "pressure"},
    {"dynamicsPressureSaturationJitterCurve", "stamp_saturation", "pressure"},
    {"dynamicsPressureLightnessJitterCurve", "stamp_lightness", "pressure"},
    {"dynamicsPressureDarknessJitterCurve", "stamp_darkness", "pressure"},
    {"dynamicsPressureSecondaryColorJitterCurve", "stamp_second", "pressure"},
    {"dynamicsPressureSizeJitterCurve", "size_jitter", "pressure"},
    {"dynamicsPressureOpacityJitterCurve", "opacity_jitter", "pressure"},
    {"plotJitterTilt", "lateral_jitter", "the tilt"},
    {"plotJitterLongitudinalTilt", "linear_jitter", "the tilt"},
    {"shapeCountTilt", "count", "the tilt"},
    {"attackTilt", "attack", "the tilt"},
    {"hueJitterTilt", "stamp_hue", "the tilt"},
    {"saturationJitterTilt", "stamp_saturation", "the tilt"},
    {"lightnessJitterTilt", "stamp_lightness", "the tilt"},
    {"darknessJitterTilt", "stamp_darkness", "the tilt"},
    {"secondaryColorJitterTilt", "stamp_second", "the tilt"},
    {"plotJitterRoll", "lateral_jitter", "the twist of the pen"},
    {"plotJitterLongitudinalRoll", "linear_jitter", "the twist of the pen"},
    {"shapeScatterRoll", "angle_jitter", "the twist of the pen"},
    {"shapeCountRoll", "count", "the twist of the pen"},
    {"attackRoll", "attack", "the twist of the pen"},
};

// Our own pictures for those that only Procreate has, by a word in the name of theirs. The first one that fits counts.
struct Likeness { const char *word, *tip, *grain; };
constexpr Likeness ALIKE[] = {
    {"charcoal", "tip-charcoal", "grain-rough-paper"},
    {"chalk", "tip-chalk", "grain-rough-paper"},
    {"pastel", "tip-pastel", "grain-rough-paper"},
    {"crayon", "tip-crayon", "grain-rough-paper"},
    {"pencil", "tip-pencil", "grain-paper"},
    {"graphite", "tip-pencil", "grain-paper"},
    {"gouache", "tip-gouache", "grain-bristles"},
    {"watercolo", "tip-watercolor", "grain-cold-press"},
    {"wash", "tip-wash", "grain-cold-press"},
    {"splat", "tip-splatter", "grain-speckles"},
    {"spatter", "tip-splatter", "grain-speckles"},
    {"spray", "tip-coarse-spray", "grain-speckles"},
    {"noise", "tip-fine-spray", "grain-coarse-noise"},
    {"sponge", "tip-sponge", "grain-sponge"},
    {"halftone", "tip-halftone", "grain-halftone"},
    {"hatch", "tip-hatching", "grain-lines"},
    {"cloud", "tip-cloud", "grain-clouds"},
    {"smoke", "tip-smoke", "grain-clouds"},
    {"rock", "tip-rock", "grain-concrete"},
    {"crack", "tip-cracks", "grain-plaster"},
    {"bristle", "tip-bristles", "grain-bristles"},
    {"hair", "tip-bristles", "grain-bristles"},
    {"flat", "tip-flat-bristles", ""},
    {"dry", "tip-dry-brush", ""},
    {"nib", "tip-rough-nib", ""},
    {"ink", "tip-dry-ink", ""},
    {"leaf", "tip-leaf", ""},
    {"grass", "tip-grass", ""},
    {"star", "tip-sparkle", ""},
    {"square", "tip-square", ""},
    {"canvas", "", "grain-canvas"},
    {"linen", "", "grain-linen"},
    {"fabric", "", "grain-linen"},
    {"felt", "", "grain-felt"},
    {"concrete", "", "grain-concrete"},
    {"plaster", "", "grain-plaster"},
    {"wood", "", "grain-wood"},
    {"scratch", "", "grain-scratches"},
    {"rough", "", "grain-rough-paper"},
    {"", "", "grain-paper"},  // most of the others are papers
};
paint::Picture stand_in(std::string name, const char* Likeness::*which) {
    for (char& c : name)
        if (c >= 'A' && c <= 'Z') c = char(c + 'a' - 'A');
    for (const Likeness& l : ALIKE)
        if (*(l.*which) && name.find(l.word) != std::string::npos) return paint::source_of(l.*which);
    return nullptr;
}

// Blend modes by their numbers. 18 paints behind what is there, and 27 and 28 are only for grains and second brushes.
constexpr Tone TONES[] = {Tone::Normal, Tone::Multiply, Tone::Screen, Tone::Add, Tone::Lighten, Tone::Exclusion, Tone::Difference,
                          Tone::Subtract, Tone::LinearBurn, Tone::ColorDodge, Tone::ColorBurn, Tone::Overlay, Tone::HardLight, Tone::Color,
                          Tone::Luminosity, Tone::Hue, Tone::Saturation, Tone::SoftLight, Tone::Normal, Tone::Darken, Tone::HardMix,
                          Tone::VividLight, Tone::LinearLight, Tone::PinLight, Tone::LighterColor, Tone::DarkerColor, Tone::Divide};
constexpr int BEHIND = 18;
constexpr std::pair<int, Cut> CUTS[] = {
    {1, Cut::Multiply}, {2, Cut::Screen}, {4, Cut::Lighten}, {6, Cut::Difference}, {7, Cut::Subtract}, {8, Cut::LinearBurn}, {9, Cut::ColorDodge},
    {10, Cut::ColorBurn}, {11, Cut::Overlay}, {19, Cut::Darken}, {20, Cut::HardMix}, {26, Cut::Divide}, {27, Cut::Height}, {28, Cut::LinearHeight},
    {34, Cut::Darken}};

// Newer files keep the number of a blend mode under another name, and the old one beside it.
int mode(const Settings& s, std::initializer_list<const char*> keys, int missing) {
    for (const char* key : keys)
        if (const auto n = s.number(key)) return int(*n);
    return missing;
}

// Pictures

struct Look {
    int turn = 1;                  // by quarters. 2 is upside down, 3 a quarter to the left, 4 one to the right, and all else is as it was
    bool is_inverted = false;      // dark parts paint, and not the bright ones
    bool is_sharp = false;         // its pixels stay squares, however big the brush is
    int most = paint::Gray::MOST;  // pixels on its longer side
    auto operator<=>(const Look&) const = default;
};

// Where white paints and black does not, and nothing that can be seen through.
std::vector<uint8_t> gray_of(const Image& image, bool is_inverted) {
    std::vector<uint8_t> out(size_t(image.w) * image.h);
    for (size_t i = 0; i < out.size(); i++) {
        const uint8_t* p = image.pixels.data() + 4 * i;
        const int light = (299 * p[0] + 587 * p[1] + 114 * p[2] + 500) / 1000;
        out[i] = uint8_t(((is_inverted ? 255 - light : light) * p[3] + 127) / 255);
    }
    return out;
}

paint::Picture seen(const Image& image, const Look& look, const std::string& name) {
    const std::vector<uint8_t> gray = gray_of(image, look.is_inverted);
    // The engine is smooth between pixels. In a picture of 512 px nothing of that is left to be seen.
    const int times = look.is_sharp ? std::max(512 / int(std::max(image.w, image.h)), 1) : 1;
    int w = int(image.w), h = int(image.h);
    // Which pixel comes first, and how far it is from there to the next one to the right and to the next one below.
    int first = 0, right = 1, down = w;
    if (look.turn == 2) first = w * h - 1, right = -1, down = -w;
    if (look.turn == 3) first = w - 1, right = w, down = -1;
    if (look.turn == 4) first = w * (h - 1), right = -w, down = 1;
    if (look.turn == 3 || look.turn == 4) std::swap(w, h);
    w *= times, h *= times;
    std::vector<uint8_t> out(gray.size() * size_t(times * times));
    size_t at = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) out[at++] = gray[size_t(first + y / times * down + x / times * right)];
    return picture_of(size_t(w), size_t(h), std::move(out), name, look.most);
}

// Names of parts

std::string_view file_of(std::string_view part) { return part.substr(part.rfind('/') + 1); }
std::string_view folder_of(std::string_view part) { return part.substr(0, part.rfind('/') + 1); }
// macOS puts notes of its own beside each file, with the name of that file in theirs.
bool is_note(std::string_view part) {
    return part.starts_with("__MACOSX/") || part.find("/__MACOSX/") != std::string_view::npos || file_of(part).starts_with("._");
}
bool is_brush_file(std::string_view part) { return part.ends_with(".brush") || part.ends_with(".brushset"); }

class Reader {
public:
    Box all(std::span<const uint8_t> data, const std::string& name) {
        take(data, "", 0);
        if (box_.brushes.empty()) throw BadFile(why_);
        if (sets_.size() == 1) box_.name = sets_[0];
        if (box_.name.empty() && box_.brushes.size() > 1) box_.name = name;  // files that were packed together by hand have no list
        return std::move(box_);
    }

private:
    // Files and folders

    void take(std::span<const uint8_t> data, const std::string& called, int deep) {
        const Zip zip(data);
        const size_t before = count_;
        for (const std::string& folder : folders(zip)) {
            if (!one_more()) return;
            take_brush(zip, folder, called);
        }
        // Newer sets are a file full of brushes that are files of their own.
        for (const std::string& part : zip.names()) {
            if (is_note(part) || !is_brush_file(part)) continue;
            if (!one_more()) return;
            const std::string file = tidy(file_of(part));
            try {
                if (deep == MOST_DEEP) throw BadFile("it is nested too deeply");
                take(unpack(zip, part, MOST_UNPACKED), file.substr(0, file.rfind('.')), deep + 1);
            } catch (const BadFile& bad) {
                count_++;
                lose(file, bad.what());
            }
        }
        if (count_ == before) throw BadFile("there is no brush in it");
    }

    // Brushes that cannot be read count as well. Or else a file full of those would keep the app busy for minutes.
    bool one_more() {
        if (count_ < MOST_BRUSHES) return true;
        say("Only the first " + std::to_string(MOST_BRUSHES) + " brushes were read");
        return false;
    }

    // The folders with a brush in them, in the order of the set.
    std::vector<std::string> folders(const Zip& zip) {
        std::set<std::string> all;  // in the order of the alphabet, so what is in a folder comes right after it
        for (const std::string& part : zip.names())
            if (!is_note(part) && file_of(part) == SETTINGS) all.emplace(folder_of(part));
        // A folder in that of a brush belongs to the brush: the second one, and how it was before it was changed last.
        for (auto brush = all.begin(); brush != all.end(); ++brush)
            for (auto inner = std::next(brush); inner != all.end() && inner->starts_with(*brush);) inner = all.erase(inner);
        std::vector<std::string> out;
        for (const std::string& part : zip.names())
            if (!is_note(part) && file_of(part) == LIST)
                for (const std::string& name : listed(zip, part))
                    if (std::string folder = std::string(folder_of(part)) + name + "/"; all.erase(folder)) out.push_back(std::move(folder));
        out.insert(out.end(), all.begin(), all.end());
        return out;
    }

    // What the list of a set says: its name, and its brushes in their order.
    std::vector<std::string> listed(const Zip& zip, const std::string& part) {
        std::vector<std::string> out;
        try {
            const Plist list = parse_plist(unpack(zip, part, MOST_SETTINGS));
            const Plist *name = list.at("name"), *brushes = list.at("brushes");
            if (const std::string* s = name ? name->as<std::string>() : nullptr) sets_.push_back(tidy(*s));
            if (const Plist::List* all = brushes ? brushes->as<Plist::List>() : nullptr)
                for (const Plist& one : *all)
                    if (const std::string* s = one.as<std::string>()) out.push_back(*s);
        } catch (const BadFile&) {
            say("The name of the set and the order of its brushes could not be read");
        }
        return out;
    }

    // The room is gone even if the part turns out to be damaged, as it took as long to find that out.
    Bytes unpack(const Zip& zip, const std::string& part, size_t most) {
        const size_t size = zip.size_of(part);
        if (size > std::min(most, room_)) throw BadFile("it is too big");
        room_ -= size;
        return zip.read(part, size);
    }

    // One brush

    void take_brush(const Zip& zip, const std::string& folder, const std::string& called) {
        count_++;
        name_ = called.empty() ? "Brush " + std::to_string(count_) : called;  // until it says its own
        missed_.clear();
        try {
            box_.brushes.push_back({brush(zip, folder), {}});
            for (const std::string& what : missed_) say(name_ + ": " + what);
        } catch (const BadFile& bad) {
            lose(name_, bad.what());
        }
    }
    void say(const std::string& line) {
        if (std::find(box_.left_out.begin(), box_.left_out.end(), line) == box_.left_out.end()) box_.left_out.push_back(line);
    }
    void lose(const std::string& name, const std::string& why) {
        if (why_.empty()) why_ = why;
        say(name + " could not be read: " + why);
    }
    void miss(const std::string& what) {
        if (std::find(missed_.begin(), missed_.end(), what) == missed_.end()) missed_.push_back(what);
    }

    Recipe brush(const Zip& zip, const std::string& folder) {
        const Settings s(unpack(zip, folder + SETTINGS, MOST_SETTINGS));
        if (const std::string name = tidy(s.text("name")); !name.empty()) name_ = name;
        Recipe r = recipe(s, zip, folder);
        r.name = name_;
        r.maker = tidy(s.text("authorName"));
        blend(s, r);
        if (zip.has(folder + SECOND + SETTINGS)) add_second(s, zip, folder + SECOND, r);
        const bool is_metal = s.number("metallicAmount", 0) > 0 || !s.text("bundledMetallicPath").empty() || !s.text("bundledRoughnessPath").empty();
        if (is_metal || zip.has(folder + "Metallic.png") || zip.has(folder + "Roughness.png")) miss("3D materials were left out");
        return r;
    }

    // All that a second brush has as well.
    Recipe recipe(const Settings& s, const Zip& zip, const std::string& folder) {
        Recipe r;
        take_over(SAME, s, r);
        read_sliders(s, r);
        read_stroke(s, r);
        read_taper(s, r);
        read_shape(s, zip, folder, r);
        read_grain(s, zip, folder, r);
        read_paint(s, r);
        // Under a light hand the paint of ProCraft gets thinner than with the square of the pressure, as its previews show. Opacity and flow
        // together make the square.
        if (s.is_of_procraft()) r.pressure_opacity = r.pressure_flow = std::max(r.pressure_opacity, r.pressure_flow);
        read_pen(s, r);
        miss_pen(s, r);
        read_curves(s, r);
        return r;
    }

    // Many files have next to nothing where somebody wanted 0, and where Procreate shows 0 %.
    static float shown(float v) { return std::abs(v) < 0.005f ? 0 : v; }
    static void take_over(std::span<const Same> all, const Settings& s, Recipe& r) {
        for (const Same& same : all)
            if (const auto n = s.number(same.theirs)) put(r, same.ours, shown(*n));
    }

    static void start_at(float opacity, Recipe& r) {
        // With less than a tenth it would seem not to paint at all.
        put(r, "opacity", std::clamp(opacity, std::max(r.least_opacity, std::min(0.1f, r.most_opacity)), r.most_opacity));
    }

    static void read_sliders(const Settings& s, Recipe& r) {
        // Somebody measured what 100 % are with a brush that had neither a tip nor a grain of its own.
        constexpr float WHOLE = 256;
        const float least = WHOLE * s.number("minSize", 0), most = std::max(WHOLE * s.number("maxSize", 1), least);
        put(r, "least_size", least);
        put(r, "most_size", most);
        // The slider stands where its maker left it. That may be for a canvas far bigger than a screen. In a dozen previews the stroke is as
        // wide as the root of the size that the file has for them. So files keep the squares of what the sliders show.
        const float left = least + (most - least) * std::sqrt(std::clamp(s.number("paintSize", 0.09f), 0.0f, 1.0f));
        put(r, "size", std::clamp(std::min(left, 120.0f), r.least_size, r.most_size));

        const float clearest = s.number("minOpacity", 0), fullest = std::max(s.number("maxOpacity", 1), clearest);
        put(r, "least_opacity", clearest);
        put(r, "most_opacity", fullest);
        start_at(clearest + (fullest - clearest) * s.number("paintOpacity", 1), r);

        // The limits of the opacity count for each stamp as well, and small numbers are for fine changes. With both limits at one half
        // somebody measured stamps of 9 %, which are 0.5^2.5 · 0.5.
        const float flow = std::clamp(clearest + (fullest - clearest) * s.number("dynamicsGlazedFlow", s.number("dynamicsGlazeFlow", 1)), 0.0f, 1.0f);
        put(r, "flow", flow * flow * std::sqrt(flow));
    }

    void read_stroke(const Settings& s, Recipe& r) {
        // Measured on two brushes of 2015, which do not say by which rule they go, and on four of 2023.
        const float spacing = s.number("plotSpacing", 0.042f);
        put(r, "spacing", s.number("plotSpacingVersion", 0) > 0 ? 1.414f * spacing + 0.01f : 1.025f * spacing + 0.011f);
        // These two go to 10 with the slider at its end, so they must be how many gaps longer a gap can get. Ours go to 2 and to 3 of them.
        put(r, "spacing_jitter", s.number("plotSpacingJitter", 0) / 2);
        put(r, "speed_spacing", s.number("plotSpacingSpeed", 0) / 3);
        // Measured by others: 0.52 throws a stamp up to 0.37 widths away. Files that do not tell the two jitters apart mean both.
        const float across = 0.707f * s.number("plotJitter", 0);
        put(r, "lateral_jitter", across);
        put(r, "linear_jitter", 0.707f * s.number("plotJitterLongitudinal", s.number("plotJitter", 0)));
        if (across > 1.1f * r.lateral_jitter) miss("its stamps are not thrown as far to the sides");
    }

    // There is a taper for the pen and one for a finger. A mouse gets the one for the pen as well.
    static void read_taper(const Settings& s, Recipe& r) {
        const bool has_pen = s.number("pencilTaperStartLength", 0) > 0 || s.number("pencilTaperEndLength", 0) > 0;
        const std::string whose = has_pen ? "pencilTaper" : "taper";
        const float start = s.number(whose + "StartLength", 0), end = s.number(whose + "EndLength", 0);
        const float thinner = shown(s.number(whose + "Size", 0)), clearer = shown(s.number(whose + "Opacity", 0));
        if ((start <= 0 && end <= 0) || (thinner <= 0 && clearer <= 0)) return;
        // Theirs are parts of the whole stroke, ours are widths. So this goes by a stroke of 500 px. The width was measured to be full after
        // 0.7 of the length, and until then it grows like ours with the tip in the middle.
        const float widths = 0.7f * 500 / r.size;
        put(r, "taper_start", start * widths);
        put(r, "taper_end", end * widths);
        put(r, "taper_size", thinner);
        put(r, "taper_opacity", clearer);
        put(r, "taper_tip", 0.5f + 0.5f * s.number(whose + "Shape", 0));
    }

    void read_shape(const Settings& s, const Zip& zip, const std::string& folder, Recipe& r) {
        const std::string named = s.text("bundledShapePath"), part = part_of(zip, folder, named, "Shape.png");
        const bool is_sharp = !s.on("shapeFilter", true);
        if (is_sharp) miss("its hard pixel edges come out smooth");
        constexpr std::pair<std::string_view, float> CIRCLES[] = {{"", 1.0f}, {"Brush-Preset-Hard.png", 1.0f},
                                                                  {"Brush-Preset-Medium-Hard.png", 0.7f}, {"Brush-Preset-Medium.png", 0.4f},
                                                                  {"Brush-Preset-Soft.png", 0.0f}};
        const auto circle = std::find_if(std::begin(CIRCLES), std::end(CIRCLES), [&](const auto& c) { return c.first == named; });
        if (!part.empty()) {
            r.tip = picture(zip, part, {int(s.number("shapeOrientation", 1)), s.on("shapeInverted"), is_sharp, BIGGEST_TIP});
        } else if (circle != std::end(CIRCLES)) {
            put(r, "hardness", circle->second);
        } else {
            r.tip = stand_in(named, &Likeness::tip);
            miss(std::string("its tip is a picture that only Procreate has. ") + (r.tip ? "One like it stands in" : "It has a round tip now"));
        }
        put(r, "count", 16 * s.number("shapeCount", 0));
        // In radians, and by their limits as if they grew to the left, where ours grow to the right.
        put(r, "angle", float(std::remainder(-double(s.number("shapeAngle", 0)) * 180 / 3.14159265358979, 360)));
        r.upright = s.on("oriented", true);
    }

    void read_grain(const Settings& s, const Zip& zip, const std::string& folder, Recipe& r) {
        const std::string named = s.text("bundledGrainPath"), part = part_of(zip, folder, named, "Grain.png");
        if (!part.empty()) {
            r.grain = picture(zip, part, {int(s.number("grainOrientation", s.number("textureOrientation", 1)))});
            r.grain_inverted = s.on("textureInverted");
        } else if (!named.empty() && named != "Brush-Preset-Blank.png") {
            r.grain = stand_in(named, &Likeness::grain);
            miss(std::string("its grain is a picture that only Procreate has. ") + (r.grain ? "One like it stands in" : "It has no grain now"));
        }
        if (!r.grain) return;
        take_over(SAME_OF_GRAIN, s, r);
        const float scale = s.number("textureScale", 1);
        r.grain_moves = s.number("textureApplication", 0) == 0;
        if (r.grain_moves) {
            // Others measured that the picture is 362 px wide at a scale of 1, or 1.41 times as wide as the brush if it grows with it. Both are
            // the same with 256 px, where ours begins to grow.
            put(r, "grain_scale", scale * 362 / float(r.grain->w()));
            put(r, "grain_zoom", 1 - s.number("textureZoom", 1));
        } else {
            // The same people, and here by the pixels of the picture. ProCraft goes by the root, as the grain in six of its previews shows.
            put(r, "grain_scale", s.is_of_procraft() ? std::sqrt(std::max(scale, 0.0f)) : scale / 1.414f);
        }
        if (r.grain_depth > 0) put(r, "grain_depth_least", s.number("grainDepthMinimum", 0) / r.grain_depth);
        if (const auto line = s.curve("dynamicsPressureGrainDepthCurve")) put(r, "grain_depth_pressure", line->at(1) < line->at(0) ? -1 : 1);
        const auto cut = cut_of(mode(s, {"grainBlendModeExtended", "grainBlendMode"}, 1));
        if (cut) r.grain_cut = *cut;
    }

    void read_paint(const Settings& s, Recipe& r) {
        float water = s.number("dynamicsMix", 0);
        if (s.number("renderingMaxTransfer") || s.number("renderingModulatedTransfer") || s.number("renderingRecursiveMixing")) {
            const bool is_steady = s.on("renderingModulatedTransfer");
            if (s.on("renderingRecursiveMixing")) r.glaze = is_steady ? Glaze::UniformBlending : Glaze::IntenseBlending;
            else if (s.on("renderingMaxTransfer")) r.glaze = is_steady ? Glaze::Uniform : Glaze::Light;
            else r.glaze = is_steady ? Glaze::Heavy : Glaze::Intense;
        } else {
            // Older files have one number for it, and only 3 let water into the paint.
            const float type = s.number("dynamicsRenderType", 1);
            r.glaze = type == 2 ? Glaze::Light : type == 3 ? Glaze::IntenseBlending : Glaze::Intense;
            if (s.number("dynamicsRenderType") && type != 3) water = 0;
        }
        if (is_wet(r.glaze) && water <= 0) {
            // Most brushes of Procreate blend, and as long as there is no water in the paint they cover like dry ones.
            r.glaze = r.glaze == Glaze::UniformBlending ? Glaze::Uniform : Glaze::Intense;
        } else if (is_wet(r.glaze)) {
            take_over(SAME_IF_WET, s, r);
            const float load = s.number("dynamicsLoad", 0.5f);
            put(r, "charge", load > 0 ? load : 1);  // the slider says that it is off, so the paint does not run out
            // A new brush has 0 of this and paints all the same, so there must be some left at 0.
            put(r, "attack", 0.5f + 0.5f * s.number("dynamicsPressureMix", 0));
            put(r, "pull", s.number("dynamicsWetAccumulation", 0.5f));
            put(r, "grade", -s.number("dynamicsMixSoftening", 0));  // theirs gets smooth to the right
        } else if (water > 0) {
            // It makes the paint clearer, but stamps that lie over each other undo a part of that. Previews are about as clear as the root
            // says. If the water went into each stamp here, those that add up would undo all of it.
            start_at(r.opacity * std::sqrt(1 - std::min(water, 1.0f)), r);
            miss("it does not mix with the paint on the canvas");
        }
        put(r, "wet_edges", shown(s.number("wetEdgesAmount", 0)) / 2);  // the rims in previews are about as soft as ours with half of it
        if (s.on("alphaThreshold")) put(r, "threshold", std::max(s.number("alphaThresholdAmount", 0.2f), 0.01f));
    }

    // How the stroke as a whole goes onto the layer.
    void blend(const Settings& s, Recipe& r) {
        const int stroke = mode(s, {"extendedBlend2", "extendedBlend", "blendMode"}, 0);
        r.tone = tone_of(stroke);
        if (stroke == BEHIND) miss("painting behind what is there was left out");
        if (r.burnt_edges > 0) r.burnt_tone = tone_of(mode(s, {"burntEdgesBlendModeExtended", "burntEdgesBlendMode"}, 1));
        if (s.on("blendGammaCorrect")) miss("blending by luminance was left out");
        // Previews of Procreate show no wet edges in wet paint either, so those are not told.
        for (const char* key : {"burnt_edges", "blend_mode", "threshold"}) {
            const paint::Setting& ours = *paint::setting(key);
            if (ours.get(r) != 0 && ours.idle(r)) miss(std::string("“") + ours.name + "” does nothing in wet paint");
        }
    }

    void read_pen(const Settings& s, Recipe& r) {
        const bool leans = s.on("shapeAzimuth"), twists = s.on("shapeRoll");
        r.turned_by = leans ? paint::Turner::Lean : twists ? paint::Turner::Twist : paint::Turner::Nothing;
        // Their numbers grow with the slider to the power of 2.2. Ours grow like the slider.
        put(r, "pressure_bleed", std::sqrt(std::max(s.number("dynamicsPressureBleed", 0), 0.0f)));
        put(r, "tilt_bleed", std::sqrt(std::max(s.number("dynamicsTiltBleed", 0), 0.0f)));
        // What is left of the height under full pressure, and without any.
        auto by = [&](const std::string& key) { return s.number(key + "Minimum", 1) < 1 ? 1 - s.number(key + "Minimum", 1) : s.number(key, 1) - 1; };
        put(r, "pressure_roundness", by("dynamicsPressureShapeRoundness"));
        put(r, "tilt_roundness", -by("dynamicsTiltShapeRoundness"));
        // The handbook has them go from white to black.
        put(r, "pressure_brightness", -s.number("dynamicsPressureBrightness", 0));
        put(r, "tilt_brightness", -s.number("dynamicsTiltBrightness", 0));
        // Their angle is that between the pen and the canvas where the tilt sets in at once. Ours begins to count 15° before that and
        // counts fully 15° behind.
        if (!paint::setting("tilt_from")->idle(r)) put(r, "tilt_from", 90 - 90 * tilt_angle(s) - 15);
    }

    // What the pen does there and not here.
    void miss_pen(const Settings& s, const Recipe& r) {
        if (s.number("dynamicsTiltGradation", 0) > 0) miss("the softer edge of a tilted pen was left out");
        for (const char* key : {"dynamicsRollSize", "dynamicsRollOpacity", "dynamicsRollBleed", "dynamicsRollHue", "dynamicsRollSaturation",
                                "dynamicsRollBrightness", "dynamicsRollSecondaryColor"})
            if (s.on(key)) miss("what the twist of the pen does was left out");
        if (r.turned_by == paint::Turner::Lean && s.on("shapeRoll")) miss("what the twist of the pen does was left out");
        for (const char* by_what : {"pressure", "the tilt", "the twist of the pen"}) {
            std::string names;
            for (const Driven& d : DRIVEN) {
                const paint::Setting& ours = *paint::setting(d.ours);
                const float least = ours.unit == paint::Unit::Count ? 1 : 0;
                if (std::string_view(d.by) != by_what || ours.get(r) == least || ours.idle(r)) continue;
                if (s.curve(d.theirs) || s.on(d.theirs)) names += (names.empty() ? "“" : ", “") + std::string(ours.name) + "”";
            }
            if (!names.empty()) miss(std::string(by_what) + " does not change " + names);
        }
    }

    // Theirs has one angle for all that the tilt does, and one more for each of these things. That one counts if somebody touched it.
    static float tilt_angle(const Settings& s) {
        constexpr float UNTOUCHED = 0.1f;
        constexpr Same OWN[] = {{"dynamicsTiltSize", "sizeTiltAngle"}, {"dynamicsTiltOpacity", "opacityTiltAngle"},
                                {"dynamicsTiltBleed", "bleedTiltAngle"}};
        for (const auto& [amount, angle] : OWN)
            if (const float own = s.number(angle, UNTOUCHED); s.on(amount) && std::abs(own - UNTOUCHED) > 0.001f) return own;
        return s.number("dynamicsTiltAngle", UNTOUCHED);
    }

    // A brush of theirs may have a curve for the pressure as a whole, and then one for each setting that goes by it. Ours has one for
    // all: that of the first of these settings that it uses.
    void read_curves(const Settings& s, Recipe& r) {
        constexpr Same OWN[] = {{"dynamicsPressureSize", "dynamicsPressureSizeCurve"},
                                {"dynamicsPressureOpacityTransfer", "dynamicsPressureTransferModulationCurve"},
                                {"dynamicsPressureOpacity", "dynamicsPressureOpacityCurve"},
                                {"dynamicsPressureBleed", "dynamicsPressureBleedCurve"}};
        const Bend whole = s.curve("dynamicsPressureOverall").value_or(Bend{});
        std::optional<Bend> own;
        for (const auto& [amount, curve] : OWN) {
            if (!s.on(amount)) continue;
            const Bend its = s.curve(curve).value_or(Bend{});
            if (!own) own = its;
            else if (!(*own == its)) miss("its curves for the pressure were made into one");
        }
        if (!own || own->is_straight()) {
            r.pressure = whole;
        } else if (whole.is_straight()) {
            r.pressure = *own;
        } else {
            std::vector<Bend::Knot> knots;
            for (size_t i = 0; i < Bend::MOST; i++) {
                const float x = float(i) / float(Bend::MOST - 1);
                knots.push_back({x, own->at(whole.at(x))});
            }
            r.pressure = Bend(std::move(knots));
        }
    }

    void add_second(const Settings& s, const Zip& zip, const std::string& folder, Recipe& r) {
        const Settings its(unpack(zip, folder + SETTINGS, MOST_SETTINGS));
        r.second = std::make_shared<const Recipe>(recipe(its, zip, folder));
        // Their sliders move together, so the biggest sizes say how big they are next to each other.
        if (const float most = s.number("maxSize", 1); most > 0) put(r, "second_size", its.number("maxSize", 1) / most);
        const int how = mode(s, {"dualBlendModeExtended", "dualBlendMode"}, 0);
        // Normal lays the one over the other, like two layers.
        const auto cut = how == 0 ? Cut::Screen : cut_of(how);
        if (cut) r.second_cut = *cut;
        for (Cut adds : {Cut::Screen, Cut::Lighten, Cut::Difference})
            if (r.second_cut == adds) miss("its second brush only shows where the first one paints");
    }

    // Parts that brushes share

    // The part with a picture. A picture that Procreate has itself is only named, but some files bring one with that name along.
    static std::string part_of(const Zip& zip, const std::string& folder, const std::string& named, const std::string& own) {
        if (!named.empty() && zip.has(folder + named)) return folder + named;
        return zip.has(folder + own) ? folder + own : "";
    }

    // Many brushes of a set have the same grain, and then they share one picture.
    paint::Picture picture(const Zip& zip, const std::string& part, const Look& look) {
        const Bytes file = unpack(zip, part, MOST_UNPACKED);
        const size_t print = std::hash<std::string_view>{}({reinterpret_cast<const char*>(file.data()), file.size()});
        paint::Picture& made = made_[{print, look}];
        if (!made) {
            // Each counts as the biggest until its size is known, and a damaged one does so for good.
            if (pixels_ < BIGGEST) throw BadFile("its pictures are too big");
            pixels_ -= BIGGEST;
            const Image image = decode_image(file).image;
            pixels_ += BIGGEST - size_t(image.w) * image.h;
            made = seen(image, look, name_);
        }
        return made;
    }

    Tone tone_of(int number) {
        if (number == 34) return Tone::Darken;
        if (number >= 0 && size_t(number) < std::size(TONES)) return TONES[number];
        miss("a blend mode that is not known here was left out");
        return Tone::Normal;
    }
    std::optional<Cut> cut_of(int number) {
        for (const auto& [theirs, ours] : CUTS)
            if (theirs == number) return ours;
        miss("a blend mode that is not known here was left out");
        return {};
    }

    Box box_;
    std::vector<std::string> sets_;     // the names of the sets in the file
    std::string why_;                   // the first brush could not be read
    size_t count_ = 0;                  // of brushes, with those that could not be read
    size_t room_ = MOST_UNPACKED;       // bytes that may still be unpacked
    size_t pixels_ = MOST_PIXELS;       // and pixels that may still come
    std::string name_;                  // of the brush that is being read
    std::vector<std::string> missed_;   // what could not be taken over of it
    std::map<std::pair<size_t, Look>, paint::Picture> made_;
};

}  // namespace

bool is_procreate(std::span<const uint8_t> data) {
    if (!is_zip(data)) return false;
    try {
        const Zip zip(data);
        return std::any_of(zip.names().begin(), zip.names().end(), [](const std::string& part) {
            return !is_note(part) && (file_of(part) == SETTINGS || file_of(part) == LIST || is_brush_file(part));
        });
    } catch (const BadFile&) {
        return false;
    }
}

Box from_procreate(std::span<const uint8_t> data, const std::string& name) { return Reader().all(data, name); }

}  // namespace files

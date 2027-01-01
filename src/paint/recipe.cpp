#include "paint/recipe.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <type_traits>

namespace paint {

namespace {

constexpr const char* TURNERS[] = {"nothing", "lean", "twist"};
constexpr const char* GLAZES[] = {"light glaze", "uniform glaze", "intense glaze", "heavy glaze", "uniform blending", "intense blending"};
constexpr const char* CUTS[] = {"multiply", "darken", "color burn", "linear burn", "subtract", "height", "linear height", "hard mix",
                                "overlay", "color dodge", "lighten", "screen", "difference", "divide", "normal"};
constexpr const char* TONES[] = {"normal", "multiply", "darken", "color burn", "linear burn", "darker color", "lighten", "screen", "color dodge",
                                 "add", "lighter color", "overlay", "soft light", "hard light", "vivid light", "linear light", "pin light",
                                 "hard mix", "difference", "exclusion", "subtract", "divide", "hue", "saturation", "color", "luminosity"};
constexpr const char* DEEDS[] = {"paint", "erase", "blend"};

// Why a setting changes nothing, by what the brush is like otherwise.
using Idle = const char* (*)(const Recipe&);
const char* always(const Recipe&) { return nullptr; }
const char* round_tip(const Recipe& r) { return r.tip ? "Only a round tip can be harder or softer" : nullptr; }
const char* turns(const Recipe& r) {
    return r.tip || is_flat(r) ? nullptr : "A round tip looks the same however it is turned";
}
const char* many(const Recipe& r) { return r.count > 1 ? nullptr : "There is only one stamp on each place"; }
const char* tapers(const Recipe& r) { return r.taper_start > 0 || r.taper_end > 0 ? nullptr : "Both ends are 0 long"; }
const char* grain(const Recipe& r) { return r.grain ? nullptr : "The brush has no grain"; }
const char* moving(const Recipe& r) { return !r.grain ? grain(r) : r.grain_moves ? nullptr : "The grain lies still on the canvas"; }
const char* shallow(const Recipe& r) {
    if (!r.grain) return grain(r);
    return r.grain_depth_pressure != 0 || r.grain_depth_tilt != 0 || r.grain_depth_jitter > 0 ? nullptr : "Nothing changes the depth";
}
const char* lays(const Recipe& r) { return r.does == Does::Blend ? "The brush only blends what is there" : nullptr; }
const char* colors(const Recipe& r) { return r.does == Does::Erase ? "The brush erases, so it has no color" : lays(r); }
const char* tones(const Recipe& r) { return colors(r) ? colors(r) : is_wet(r.glaze) ? "Wet paint mixes with what is there" : nullptr; }
const char* lit_tip(const Recipe& r) { return r.tip ? tones(r) : "A round tip has no picture"; }
const char* lit_grain(const Recipe& r) { return r.grain ? tones(r) : grain(r); }
const char* rimmed(const Recipe& r) { return colors(r) ? colors(r) : r.burnt_edges > 0 ? nullptr : "The edges are not burnt"; }
const char* wet(const Recipe& r) {
    return colors(r) ? colors(r) : is_wet(r.glaze) ? nullptr : "Choose uniform or intense blending under Rendering first";
}
const char* blurs(const Recipe& r) { return wet(r) ? wet(r) : r.blur > 0 ? nullptr : "There is no blur"; }
const char* presses(const Recipe& r) {
    const bool counts = r.pressure_size != 0 || r.pressure_opacity != 0 || r.pressure_flow != 0 || r.pressure_bleed > 0 || r.pressure_roundness != 0 ||
                        r.grain_depth_pressure != 0 || r.pressure_hue != 0 || r.pressure_saturation != 0 || r.pressure_brightness != 0 ||
                        r.pressure_second != 0;
    return counts || (r.second && !presses(*r.second)) ? nullptr : "The pressure changes nothing in this brush";
}
const char* leans(const Recipe& r) {
    const bool counts = r.tilt_size > 0 || r.tilt_opacity > 0 || r.tilt_bleed > 0 || r.tilt_roundness != 0 || r.grain_depth_tilt != 0 ||
                        r.tilt_hue != 0 || r.tilt_saturation != 0 || r.tilt_brightness != 0 || r.tilt_second != 0;
    return counts ? nullptr : "The tilt changes nothing in this brush";
}
const char* doubled(const Recipe& r) { return r.second ? nullptr : "There is no second brush"; }

template <auto M> float get(const Recipe& r) { return float(r.*M); }
template <auto M> void put(Recipe& r, float v) {
    using T = std::remove_reference_t<decltype(r.*M)>;
    if constexpr (std::is_same_v<T, bool>) r.*M = v >= 0.5f;
    else if constexpr (std::is_same_v<T, float>) r.*M = v;
    else r.*M = T(int(v + 0.5f));
}

template <auto M> Setting row(const char* key, const char* name, const char* says, Unit unit, float least, float most, float bend, Idle idle) {
    return {key, name, says, {}, "", unit, least, most, bend, {}, get<M>, put<M>, idle};
}
template <auto M> Setting part(const char* key, const char* name, const char* says, Idle idle = always, float most = 1, float bend = 1) {
    return row<M>(key, name, says, Unit::Part, 0, most, bend, idle);
}
template <auto M> Setting sway(const char* key, const char* name, const char* says, Idle idle = always) {
    return row<M>(key, name, says, Unit::Sway, -1, 1, 1, idle);
}
template <auto M> Setting on(const char* key, const char* name, const char* says, Idle idle = always) {
    return row<M>(key, name, says, Unit::Switch, 0, 1, 1, idle);
}
template <auto M> Setting pick(const char* key, const char* name, const char* says, std::span<const char* const> choices, Idle idle = always) {
    Setting s = row<M>(key, name, says, Unit::Choice, 0, float(choices.size() - 1), 1, idle);
    s.choices = choices;
    return s;
}

using R = Recipe;

std::vector<Setting> all_settings() {
    std::vector<Setting> out;
    auto add = [&](Section section, const char* group, std::initializer_list<Setting> rows) {
        for (Setting s : rows) {
            s.section = section;
            s.group = group;
            out.push_back(s);
        }
    };
    add(Section::Stroke, "", {
        row<&R::spacing>("spacing", "Spacing", "How far apart the stamps are, in widths of the brush.", Unit::Part, 0.01f, 3, 3, always),
        part<&R::spacing_jitter>("spacing_jitter", "Spacing jitter", "Makes each gap longer by chance."),
        part<&R::lateral_jitter>("lateral_jitter", "Jitter across", "Throws the stamps to both sides of the stroke. Photoshop calls this scattering.", always, 2, 2),
        part<&R::linear_jitter>("linear_jitter", "Jitter along", "Throws the stamps back and forth along the stroke.", always, 2, 2),
        part<&R::fall_off>("fall_off", "Fall off", "The stroke fades away as it gets longer."),
        on<&R::sprays>("sprays", "Keeps spraying", "Goes on painting while the hand rests, like an airbrush.", lays),
    });
    add(Section::Steady, "", {
        part<&R::smooth>("smoothing", "Smoothing", "Takes the shaking out of the line. The line trails the hand a little."),
        part<&R::pressure_smoothing>("pressure_smoothing", "Pressure smoothing", "Thick and thin change more slowly."),
        part<&R::stabilization>("stabilization", "Stabilization", "Goes by the mean of where the hand was a moment ago, so it steadies fast strokes more."),
        part<&R::motion_filtering>("motion_filtering", "Motion filtering", "Leaves out wobbles, however fast the hand goes."),
        part<&R::expression>("expression", "Expression", "Gives back some of the movement that motion filtering takes away.", [](const R& r) { return r.motion_filtering > 0 ? nullptr : "Motion filtering is off"; }),
    });
    add(Section::Taper, "", {
        row<&R::taper_start>("taper_start", "Start", "How long the stroke takes to reach its full width.", Unit::Widths, 0, 30, 2, always),
        row<&R::taper_end>("taper_end", "End", "How long the stroke takes to run out.", Unit::Widths, 0, 30, 2, always),
        part<&R::taper_size>("taper_size", "Size", "How thin the ends get.", tapers),
        part<&R::taper_opacity>("taper_opacity", "Opacity", "How clear the ends get.", tapers),
        part<&R::taper_tip>("taper_tip", "Tip", "From a fine point to a blunt end.", tapers),
    });
    add(Section::Shape, "", {
        part<&R::hard>("hardness", "Hardness", "How sharp the edge of a round tip is.", round_tip),
        row<&R::angle>("angle", "Angle", "Turns the tip.", Unit::Degrees, -180, 180, 1, turns),
        row<&R::roundness>("roundness", "Roundness", "Flattens the tip.", Unit::Part, 0.03f, 1, 1, always),
        sway<&R::rotation>("rotation", "Follows the stroke", "At 100% the tip turns with the stroke, at 0 it stays as it is, and below that it turns the other way.", turns),
        part<&R::angle_jitter>("angle_jitter", "Angle jitter", "Turns each stamp by chance. Procreate calls this scatter.", turns),
        on<&R::randomized>("randomized", "Randomized", "Each stroke begins with another angle.", turns),
        pick<&R::turned_by>("turned_by", "Pen turns it", "The tip points where the pen leans, or turns as the pen is twisted.", TURNERS, turns),
        on<&R::flip_x>("flip_x", "Flip across", "Mirrors half of the stamps, by chance.", turns),
        on<&R::flip_y>("flip_y", "Flip along", "The same from top to bottom.", turns),
        part<&R::tip_light>("tip_light", "Light and shade", "Bright places of the picture make the paint lighter and dark ones darker, so each stamp looks like a solid thing.", lit_tip),
    });
    add(Section::Shape, "Count", {
        row<&R::count>("count", "Count", "How many stamps lie on each place. It takes some jitter to tell them apart.", Unit::Count, 1, 16, 1, always),
        part<&R::count_jitter>("count_jitter", "Count jitter", "Leaves out some of them, by chance.", many),
    });
    add(Section::Shape, "Roundness", {
        sway<&R::pressure_roundness>("pressure_roundness", "By pressure", "Above 0 the tip is flat under light pressure, below 0 under full pressure."),
        sway<&R::tilt_roundness>("tilt_roundness", "By tilt", "Above 0 a tilted pen makes the tip flat, below 0 an upright one."),
        part<&R::roundness_jitter>("roundness_jitter", "Height jitter", "Makes each stamp flatter by chance."),
        part<&R::width_jitter>("width_jitter", "Width jitter", "Makes each stamp narrower by chance."),
    });
    add(Section::Grain, "", {
        part<&R::paper>("paper", "Paper", "How well the paper of the canvas shows through the stroke."),
        on<&R::grain_moves>("grain_moves", "Moves with the stroke", "The grain goes along with the brush. Otherwise it lies still on the canvas, and strokes uncover it.", grain),
        row<&R::grain_scale>("grain_scale", "Scale", "How big the grain is.", Unit::Times, 0.05f, 8, 1, grain),
        part<&R::grain_depth>("grain_depth", "Depth", "How strongly the grain shows.", grain),
        pick<&R::grain_cut>("grain_cut", "Mode", "How the grain cuts into the stroke.", CUTS, grain),
        sway<&R::grain_brightness>("grain_brightness", "Brightness", "A brighter grain lets more paint through.", grain),
        sway<&R::grain_contrast>("grain_contrast", "Contrast", "Drives its light and dark parts further apart.", grain),
        on<&R::grain_inverted>("grain_inverted", "Inverted", "Swaps light and dark.", grain),
        part<&R::grain_light>("grain_light", "Light and shade", "Bright places of the grain make the paint lighter and dark ones darker, as on a real surface.", lit_grain),
        on<&R::grain_offset>("grain_offset", "Offset jitter", "Each stroke begins on another place of the grain, so that strokes do not repeat each other.", moving),
    });
    add(Section::Grain, "Movement", {
        part<&R::grain_movement>("grain_movement", "Movement", "At 0 one patch of the grain is dragged along into streaks, at 100% the grain rolls out.", moving),
        part<&R::grain_zoom>("grain_zoom", "Zoom", "At 100% the grain gets bigger with the brush, at 0 it keeps its size.", grain),
        sway<&R::grain_rotation>("grain_rotation", "Rotation", "At 100% the grain turns with the stroke.", moving),
    });
    add(Section::Grain, "Depth", {
        sway<&R::grain_depth_pressure>("grain_depth_pressure", "By pressure", "Above 0 the grain is deeper the harder the pen is pressed, below 0 the lighter.", moving),
        sway<&R::grain_depth_tilt>("grain_depth_tilt", "By tilt", "Above 0 the grain is deeper the more the pen is tilted, below 0 the less.", moving),
        part<&R::grain_depth_jitter>("grain_depth_jitter", "Jitter", "Another depth for each stamp, by chance.", moving),
        part<&R::grain_depth_least>("grain_depth_least", "Minimum", "The depth never gets below this part of it.", shallow),
    });
    add(Section::Paint, "", {
        pick<&R::glaze>("glaze", "Mode",
                        "How stamps add up. Light keeps only the strongest one, Uniform stops at the opacity, Intense goes on, and Heavy goes on faster. "
                        "The two that blend also take up paint from the canvas: see Wet mix.", GLAZES, colors),
        row<&R::flow>("flow", "Flow", "How much paint each stamp leaves.", Unit::Part, 0.01f, 1, 1, always),
        pick<&R::tone>("blend_mode", "Blend mode", "How the stroke goes together with the paint on the layer.", TONES, tones),
        part<&R::threshold>("threshold", "Threshold", "Cuts away what is covered less than this and makes the rest solid. 0 turns it off."),
    });
    add(Section::Paint, "Edges", {
        part<&R::wet_edges>("wet_edges", "Wet edges", "The rim of the stroke gets clearer.", colors),
        part<&R::burnt_edges>("burnt_edges", "Burnt edges", "The rim of the stroke gets darker, like watercolor that has dried.", colors),
        pick<&R::burnt_tone>("burnt_mode", "Burnt mode", "How the rim is laid over the paint.", TONES, rimmed),
    });
    add(Section::Wet, "", {
        part<&R::dilution>("dilution", "Dilution", "Water in the paint. At 100% the brush lays no paint of its own and only moves what is there.", wet),
        part<&R::charge>("charge", "Charge", "How much paint the brush holds. It runs out along the stroke, but at 100% it never does. At 0 the brush only mixes what is there.", wet),
        part<&R::attack>("attack", "Attack", "How much of the paint sticks to the canvas.", wet),
        part<&R::pull>("pull", "Pull", "How far the brush drags along what it takes up.", wet),
        sway<&R::grade>("grade", "Grade", "Above 0 the marks of the tip and the grain stand out, below 0 they get smooth.", wet),
        part<&R::blur>("blur", "Blur", "Lets the paint run into what is around it, so that edges get soft.", wet),
        part<&R::blur_jitter>("blur_jitter", "Blur jitter", "Less blur here and there, by chance.", blurs),
        part<&R::wetness_jitter>("wetness_jitter", "Wetness jitter", "Patches with more and with less water, by chance.", wet),
    });
    add(Section::Color, "Each stamp", {
        part<&R::stamp_hue>("stamp_hue", "Hue", "Another hue for each stamp, by chance. At 100% from the whole wheel.", colors),
        part<&R::stamp_saturation>("stamp_saturation", "Saturation", "More or less gray.", colors),
        part<&R::stamp_lightness>("stamp_lightness", "Lighter", "Up to white.", colors),
        part<&R::stamp_darkness>("stamp_darkness", "Darker", "Down to black.", colors),
        part<&R::stamp_second>("stamp_second", "Second color", "Towards the second color of the Color panel.", colors),
    });
    add(Section::Color, "Each stroke", {
        part<&R::stroke_hue>("stroke_hue", "Hue", "The same for a whole stroke at once.", colors),
        part<&R::stroke_saturation>("stroke_saturation", "Saturation", "More or less gray.", colors),
        part<&R::stroke_lightness>("stroke_lightness", "Lighter", "Up to white.", colors),
        part<&R::stroke_darkness>("stroke_darkness", "Darker", "Down to black.", colors),
        part<&R::stroke_second>("stroke_second", "Second color", "Towards the second color of the Color panel.", colors),
    });
    add(Section::Color, "By pressure", {
        sway<&R::pressure_hue>("pressure_hue", "Hue", "How far the hue goes round the wheel under full pressure.", colors),
        sway<&R::pressure_saturation>("pressure_saturation", "Saturation", "Above 0 the color gets stronger with pressure, below 0 grayer.", colors),
        sway<&R::pressure_brightness>("pressure_brightness", "Brightness", "Above 0 the color gets lighter with pressure, below 0 darker.", colors),
        sway<&R::pressure_second>("pressure_second", "Second color", "Above 0 pressure brings the second color, below 0 a light hand does.", colors),
    });
    add(Section::Color, "By tilt", {
        sway<&R::tilt_hue>("tilt_hue", "Hue", "How far the hue goes round the wheel when the pen is tilted.", colors),
        sway<&R::tilt_saturation>("tilt_saturation", "Saturation", "Above 0 the color gets stronger with the tilt, below 0 grayer.", colors),
        sway<&R::tilt_brightness>("tilt_brightness", "Brightness", "Above 0 the color gets lighter with the tilt, below 0 darker.", colors),
        sway<&R::tilt_second>("tilt_second", "Second color", "Above 0 the tilt brings the second color, below 0 an upright pen does.", colors),
    });
    add(Section::Dynamics, "Speed", {
        sway<&R::speed_size>("speed_size", "Size", "Above 0 fast strokes are thinner, below 0 slow ones. This also works with a mouse."),
        sway<&R::speed_opacity>("speed_opacity", "Opacity", "Above 0 fast strokes are clearer, below 0 slow ones."),
        part<&R::speed_spacing>("speed_spacing", "Spacing", "Fast strokes have wider gaps."),
    });
    add(Section::Dynamics, "Jitter", {
        part<&R::size_jitter>("size_jitter", "Size", "Makes each stamp smaller by chance."),
        part<&R::opacity_jitter>("opacity_jitter", "Opacity", "Makes each stamp clearer by chance."),
    });
    add(Section::Pen, "Pressure", {
        sway<&R::pressure_size>("pressure_size", "Size", "Above 0 a light hand makes thin strokes, below 0 a heavy one."),
        sway<&R::pressure_opacity>("pressure_opacity", "Opacity", "Above 0 a light hand makes clear strokes, below 0 a heavy one."),
        sway<&R::pressure_flow>("pressure_flow", "Flow", "Above 0 a light hand leaves less paint with each stamp, below 0 a heavy one."),
        part<&R::pressure_bleed>("pressure_bleed", "Bleed", "Pressure fills up the faint parts of the tip."),
        part<&R::mouse_pressure>("mouse_pressure", "From a mouse", "A mouse has no pressure, so its speed stands in for it: slow strokes press hard, fast ones lightly.", presses),
    });
    add(Section::Pen, "Tilt", {
        row<&R::tilt_size>("tilt_size", "Size", "How many widths a tilted pen adds.", Unit::Times, 0, 9, 2, always),
        part<&R::tilt_opacity>("tilt_opacity", "Opacity", "How much clearer a tilted pen paints."),
        part<&R::tilt_bleed>("tilt_bleed", "Bleed", "The tilt fills up the faint parts of the tip."),
        row<&R::tilt_from>("tilt_from", "Begins at", "How far the pen leans from upright before the tilt counts. 30° more, and it counts fully.", Unit::Degrees, 0, 60, 1, leans),
    });
    add(Section::Second, "", {
        pick<&R::second_cut>("second_mode", "Mode", "How the two brushes go together.", CUTS, doubled),
        row<&R::second_size>("second_size", "Size", "How big the second brush is, next to the first one.", Unit::Times, 0.1f, 8, 1, doubled),
    });
    add(Section::Limits, "", {
        pick<&R::does>("does", "Use", "What the brush does when it is taken: paint, erase, or blend what is there.", DEEDS),
        on<&R::upright>("upright", "Stays upright", "The tip stands upright on the screen, however the canvas is turned.", turns),
    });
    add(Section::Limits, "Size", {
        row<&R::size>("size", "At first", "The size that the brush has when it is taken for the first time.", Unit::Places, 1, 500, 1, always),
        row<&R::least_size>("least_size", "Minimum", "Where the slider for the size begins.", Unit::Places, 1, 500, 1, always),
        row<&R::most_size>("most_size", "Maximum", "Where the slider for the size ends.", Unit::Places, 1, 500, 1, always),
    });
    add(Section::Limits, "Opacity", {
        row<&R::opacity>("opacity", "At first", "The opacity that the brush has when it is taken for the first time.", Unit::Part, 0.01f, 1, 1, always),
        row<&R::least_opacity>("least_opacity", "Minimum", "Where the slider for the opacity begins.", Unit::Part, 0.01f, 1, 1, always),
        row<&R::most_opacity>("most_opacity", "Maximum", "Where the slider for the opacity ends.", Unit::Part, 0.01f, 1, 1, always),
    });
    return out;
}

// Whether each step along the slider makes the value bigger by the same part.
bool grows(const Setting& s) { return s.unit == Unit::Places || (s.unit == Unit::Times && s.least > 0); }

}  // namespace

bool is_flat(const Recipe& r) {
    return r.roundness < 1 || r.pressure_roundness != 0 || r.tilt_roundness != 0 || r.roundness_jitter > 0 || r.width_jitter > 0;
}

const Recipe& plain() {
    static const Recipe r;
    return r;
}

const Recipe& new_brush() {
    static const Recipe r = [] {
        Recipe made;
        made.mouse_pressure = 1;
        return made;
    }();
    return r;
}

const char* name_of(Section s) {
    constexpr const char* NAMES[SECTIONS] = {"Stroke", "Steadiness", "Taper", "Shape", "Grain", "Rendering", "Wet mix", "Color dynamics", "Dynamics", "Pen",
                                             "Second brush", "Properties"};
    return NAMES[size_t(s)];
}

std::span<const Setting> settings() {
    static const std::vector<Setting> all = all_settings();
    return all;
}

const Setting* setting(std::string_view key) {
    for (const Setting& s : settings())
        if (key == s.key) return &s;
    return nullptr;
}

bool counts_in_second(const Setting& s) {
    const std::string_view key = s.key;
    switch (s.section) {
        case Section::Stroke: return key != "sprays";
        case Section::Taper:
        case Section::Dynamics: return true;
        case Section::Shape: return key != "tip_light";
        case Section::Pen: return key != "mouse_pressure";
        case Section::Grain: return key != "paper" && key != "grain_light";
        case Section::Paint: return key == "glaze" || key == "flow";
        case Section::Limits: return key == "upright";
        case Section::Wet: return key == "attack";
        case Section::Steady:
        case Section::Color:
        case Section::Second: break;
    }
    return false;
}

Recipe as_second(Recipe r) {
    for (const Setting& s : settings())
        if (!counts_in_second(s)) s.put(r, s.get(plain()));
    r.second = {};
    return r;
}

void Setting::set(Recipe& r, float value) const {
    if (!(value == value)) value = get(plain());
    value = std::clamp(value, least, most);
    put(r, unit == Unit::Count || unit == Unit::Choice ? std::round(value) : value);
}

float value_at(const Setting& s, double place) {
    const double t = std::clamp(place, 0.0, 1.0);
    if (grows(s)) return float(double(s.least) * std::pow(double(s.most) / double(s.least), t));
    return float(double(s.least) + (double(s.most) - double(s.least)) * std::pow(t, double(s.bend)));
}

double place_of(const Setting& s, float value) {
    const double v = std::clamp(double(value), double(s.least), double(s.most)), least = double(s.least), most = double(s.most);
    if (grows(s)) return std::log(v / least) / std::log(most / least);
    return std::pow((v - least) / (most - least), 1 / double(s.bend));
}

std::string next_name(const std::string& name) {
    size_t at = name.size();
    while (at > 0 && name[at - 1] >= '0' && name[at - 1] <= '9') at--;
    const std::string digits = name.substr(at);
    if (digits.empty() || digits.size() > 6 || at < 2 || name[at - 1] != ' ') return name + " 2";
    return name.substr(0, at) + std::to_string(std::stoi(digits) + 1);
}

}  // namespace paint

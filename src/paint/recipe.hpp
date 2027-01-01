// What a brush is like: all that its maker decides. The studio shows these settings, files keep them, and a stroke goes by
// them. docs/brush-suite.md says what each one does to the pixels.
//
// As a recipe is made here, it is a plain round brush: every setting that is not one of the sliders changes nothing. That
// must stay so, because a file leaves out what is not set.
#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "paint/bend.hpp"
#include "paint/gray.hpp"

namespace paint {

// What a stroke does: lays paint on, takes it away, or moves what is there.
enum class Does : uint8_t { Paint, Erase, Blend };

// What of a pen turns the tip, beside the way of the stroke.
enum class Turner : uint8_t { Nothing, Lean, Twist };

// How the stamps of a stroke add up. The last two also take up paint from the canvas (wet mix).
enum class Glaze : uint8_t { Light, Uniform, Intense, Heavy, UniformBlending, IntenseBlending };
constexpr bool is_wet(Glaze g) { return g >= Glaze::UniformBlending; }

// How a grain or a second brush cuts into the coverage of a stamp or of a stroke.
enum class Cut : uint8_t {
    Multiply, Darken, ColorBurn, LinearBurn, Subtract, Height, LinearHeight, HardMix,  // these only take away
    Overlay, ColorDodge, Lighten, Screen, Difference, Divide, Normal,                  // and these may add
};

// How the paint of a stroke goes together with what is on the layer.
enum class Tone : uint8_t {
    Normal, Multiply, Darken, ColorBurn, LinearBurn, DarkerColor, Lighten, Screen, ColorDodge, Add, LighterColor, Overlay,
    SoftLight, HardLight, VividLight, LinearLight, PinLight, HardMix, Difference, Exclusion, Subtract, Divide, Hue, Saturation,
    Color, Luminosity,
};

struct Recipe {
    // For people
    std::string name = "New brush", maker, note;

    // What the sliders of the brush stand on when it is taken into the hand for the first time
    float size = 30;     // places wide
    float opacity = 1;
    float smooth = 0;    // how much of the shaking is taken out of the line
    float hard = 1;      // of a round tip: 0 for one that fades out from its middle
    float flow = 1;      // how much each stamp leaves of what the opacity allows

    // Stroke
    float spacing = 0.1f;       // from one stamp to the next, as a part of the width
    float spacing_jitter = 0;   // each gap is longer by up to twice this
    float lateral_jitter = 0;   // stamps lie beside the way, by up to so many widths
    float linear_jitter = 0;    // and before or behind their place on it
    float fall_off = 0;         // the stroke gets clearer along its way until nothing is left
    bool sprays = false;        // goes on while it rests, like an airbrush

    // Steadying the hand
    float pressure_smoothing = 0;
    float stabilization = 0;
    float motion_filtering = 0;
    float expression = 0;

    // Taper
    float taper_start = 0;    // how long the ends are, in widths
    float taper_end = 0;
    float taper_size = 1;     // how much thinner they get
    float taper_opacity = 0;  // and how much clearer
    float taper_tip = 0.4f;   // from a needle to a blunt end

    // Shape
    Picture tip;                 // none for a round one, as hard as the slider says
    float tip_light = 0;         // 1: its picture is light and shade on the paint, and not more or less of it
    float rotation = 0;          // 1: turns with the way of the stroke, -1: against it
    float angle = 0;             // in degrees, clockwise
    float roundness = 1;         // less is flatter
    float angle_jitter = 0;      // each stamp is turned by up to so much of a half turn, either way
    bool randomized = false;     // each stroke begins with another angle
    int count = 1;               // stamps on one place
    float count_jitter = 0;
    bool flip_x = false, flip_y = false;  // each stamp may be mirrored
    Turner turned_by = Turner::Nothing;
    float pressure_roundness = 0, tilt_roundness = 0;
    float roundness_jitter = 0, width_jitter = 0;

    // Grain
    float paper = 0;                // how deep the brush gets into the paper that every canvas has
    Picture grain;                  // none for a smooth brush
    bool grain_moves = false;       // it goes along with the stroke, or else it lies still on the canvas
    float grain_movement = 1;       // 0 drags one patch of it along, 1 rolls it out
    float grain_scale = 1;          // places to one of its pixels
    float grain_zoom = 0;           // 1: it grows with the brush
    float grain_rotation = 0;       // 1: turns with the way of the stroke
    float grain_depth = 1;
    float grain_depth_least = 0;    // what is left of that under light pressure, with a tilted pen, or by chance
    float grain_depth_pressure = 0, grain_depth_tilt = 0, grain_depth_jitter = 0;
    bool grain_offset = true;       // each stroke begins on another place of it
    Cut grain_cut = Cut::Multiply;
    float grain_brightness = 0, grain_contrast = 0;
    bool grain_inverted = false;
    float grain_light = 0;          // how much lighter and darker it makes the paint

    // Paint
    Glaze glaze = Glaze::Uniform;
    float wet_edges = 0;    // the rim of the stroke gets clearer
    float burnt_edges = 0;  // or darker
    Tone burnt_tone = Tone::Multiply;
    Tone tone = Tone::Normal;
    float threshold = 0;    // what is covered less than this is cut away, and the rest is solid. 0 for none

    // Wet mix, for the glazes that blend
    float dilution = 0;   // water in the paint
    float charge = 0.5f;  // how much paint the brush holds when it is put down
    float attack = 1;     // how much of it sticks
    float pull = 0.75f;   // how far it carries what it takes up
    float grade = 0;      // the contrast of tip and grain
    float blur = 0;       // of what is there already
    float blur_jitter = 0, wetness_jitter = 0;

    // Color
    float stamp_hue = 0, stamp_saturation = 0, stamp_lightness = 0, stamp_darkness = 0, stamp_second = 0;       // each stamp has its own
    float stroke_hue = 0, stroke_saturation = 0, stroke_lightness = 0, stroke_darkness = 0, stroke_second = 0;  // each stroke has
    float pressure_hue = 0, pressure_saturation = 0, pressure_brightness = 0, pressure_second = 0;
    float tilt_hue = 0, tilt_saturation = 0, tilt_brightness = 0, tilt_second = 0;

    // Dynamics
    float speed_size = 0, speed_opacity = 0, speed_spacing = 0;
    float size_jitter = 0, opacity_jitter = 0;

    // Pen
    Bend pressure;           // what the brush makes of how hard the pen is pressed
    float pressure_size = 0;  // 1: nothing is left without pressure, -1: nothing is left under full pressure
    float pressure_opacity = 0, pressure_flow = 0;
    float pressure_bleed = 0;  // faint parts of the tip fill up under pressure
    float mouse_pressure = 0;  // a mouse has none, so its speed stands in for it: this much of the way
    float tilt_from = 30;      // degrees from upright where the tilt begins to count. 30 more, and it counts fully
    float tilt_size = 0;       // so many widths wider with its side
    float tilt_opacity = 0;    // and so much clearer
    float tilt_bleed = 0;

    // A second brush, which the first one shows through. Its own second brush, sliders and colors do not count
    Shared<Recipe> second;
    Cut second_cut = Cut::Multiply;
    float second_size = 1;  // times as big as the first one

    // Limits, and what it is for
    Does does = Does::Paint;
    float least_size = 1, most_size = 500;
    float least_opacity = 0.01f, most_opacity = 1;
    bool upright = false;  // the tip stands upright on the screen, however the canvas is turned

    bool operator==(const Recipe&) const = default;
};
using Make = std::shared_ptr<const Recipe>;
const Recipe& plain();           // one that nothing was set in
const Recipe& new_brush();       // what one begins as that somebody makes. Not everybody has a pen, so it makes up the pressure of a mouse
bool is_flat(const Recipe& r);  // whether something flattens the tip: always, by the pen, or by chance

// The settings, as the studio shows them and files name them

enum class Section : uint8_t { Stroke, Steady, Taper, Shape, Grain, Paint, Wet, Color, Dynamics, Pen, Second, Limits };
constexpr int SECTIONS = 12;
const char* name_of(Section s);

enum class Unit : uint8_t {
    Part,      // 0.25 is 25 %
    Sway,      // the same from -100 % to 100 %, where 0 is none
    Degrees,
    Widths,    // of the brush
    Places,    // pixels of the canvas
    Times,     // 2 is twice as much
    Count,     // whole numbers
    Switch,    // 0 or 1
    Choice,    // one of `choices`
};

struct Setting {
    const char* key;   // in files. It never changes, and neither does what it means
    const char* name;  // for people
    const char* says;  // what it does, in a sentence or two
    Section section;
    const char* group;  // the heading that it stands under, or "" for none
    Unit unit;
    float least, most;
    float bend;  // of its slider: the value goes with the place to the power of this, so small ones get more room
    std::span<const char* const> choices;
    float (*get)(const Recipe&);
    void (*put)(Recipe&, float);              // see `set`
    const char* (*idle)(const Recipe&);       // why it changes nothing in a brush that is like this. nullptr if it does

    // Keeps to the limits, and takes what is no number for what a new recipe has.
    void set(Recipe& r, float value) const;
};
// Tip, grain, pressure curve and second brush are not among them, since these are no numbers.
std::span<const Setting> settings();
const Setting* setting(std::string_view key);  // nullptr if there is none
// Whether a setting counts for the second brush of another one. That goes the same way, and only cuts into the paint of the
// first one.
bool counts_in_second(const Setting& s);
// A recipe as a second brush: all that does not count is as in a new one.
Recipe as_second(Recipe r);

// The value where a slider stands, 0 to 1 along its way, and back.
float value_at(const Setting& s, double place);
double place_of(const Setting& s, float value);

// The name with which a copy can be told from the first one: "Ink 2" for "Ink".
std::string next_name(const std::string& name);

}  // namespace paint

// Where everything in the window is. Drawing and pointing both go by this. Sizes are in units, which are as big on every
// screen.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "look/color.hpp"
#include "paint/recipe.hpp"

namespace app {

// A box in the window, or on a panel.
struct Frame {
    double x = 0, y = 0, w = 0, h = 0;
    bool operator==(const Frame&) const = default;
    bool has(double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

enum class Panel { Bar, Brushes, Colors, Layers, Refs, Library, Report, Question, Area };

// What the hand draws with the brush: whatever it does, or a shape from one corner to the other. Or it fills places with
// the color, or takes up what it draws a line around. In the order that they are on the panel.
enum class Draws { Free, Line, Rectangle, Ellipse, Triangle, Fill, Select };
constexpr int DRAWS = 7;

// The line around an area that is selected: as the hand goes, or from one corner to the other.
enum class Outline { Freehand, Rectangle, Ellipse };

enum class What {
    // On the bar.
    Brush, Color, Layers, Refs, Size, Opacity, Smooth, Zoom, Undo, Redo, New, Open, Save, Export,
    // On any panel, by its number: what moves it, what closes it, and what does nothing but is not the canvas either.
    Title, Close, Blank,
    // A tool, a draw mode.
    Row, Draws,
    // On the Brushes panel: what opens the library and the studio, what makes the brush do something else for now, by the
    // number of that, and the tip of the tool in the hand.
    Library, Studio, Borrow, Hard, Flow,
    // On the Color panel. The little squares are counted, and `Swap` is the pair of the two colors.
    Ring, Triangle, Swatch, Recent, Eraser, Dropper, Swap,
    // On the Layers panel. `Fade` is how well a layer hides what is under it. The last three are parts of a layer's row, by
    // its id.
    NewLayer, Fade, Lock, Clip, Multiply, Merge, Layer, Eye, Delete,
    // The same on the References panel.
    AddRef, RefFade, PasteRef, RefOrder, Ref, RefEye, RefDelete,
    // An answer to the app's question, counted from the left, and whether a picture is without the white paper.
    Answer, Bare,
    // In the library: a group of brushes and a brush, both counted along their list, the bars beside these lists, and a
    // button.
    Group, Entry, GroupBar, EntryBar, Search, Act,
    // The bar beside the rows of a report.
    ReportBar,
    // On the bar at the bottom, while areas are selected.
    Outline, Add, Take, Invert, Drop,
};

// Something that can be pointed at.
struct Spot {
    What what;
    uint64_t n = 0;  // which one, if there are more
    bool operator==(const Spot&) const = default;

    static Spot title(Panel p) { return {What::Title, uint64_t(p)}; }
    static Spot close(Panel p) { return {What::Close, uint64_t(p)}; }
    static Spot blank(Panel p) { return {What::Blank, uint64_t(p)}; }
    static Spot draws(Draws d) { return {What::Draws, uint64_t(d)}; }
    static Spot borrow(paint::Does d) { return {What::Borrow, uint64_t(d)}; }
    Panel panel() const;  // that it is on
    bool slides() const;  // goes along with the hand that holds it
};

struct Part {
    Spot spot;
    Frame at;  // on its panel
};

constexpr double BAR_H = 48;
constexpr double SLIDER_PAD = 10;  // from the sides of a slider's part to its ends
constexpr double PANEL_W = 200, TITLE_H = 28, ROW_H = 30;
// The list of tools is a bit tighter than the others, so that all panels fit under each other in a small window.
constexpr double TOOL_H = 25, DRAWS_H = 28;
constexpr double TIPS_H = 34;  // of the sliders between the tools and the draw modes
constexpr double brushes_h(size_t rows) { return TITLE_H + double(rows) * TOOL_H + TIPS_H + DRAWS_H; }
constexpr double SAMPLE_W = 92;  // of the stroke beside the name of a tool
constexpr double COLORS_H = 302;
constexpr double LIST_HEAD = 58, LIST_FOOT = 32;  // the panels of layers and references above and below their rows
constexpr double LAYERS_FOOT = LIST_FOOT + 26;    // which is two rows of buttons there
constexpr double REFS_EMPTY_H = 44;               // instead of the rows while there is no image
constexpr double QUESTION_W = 384, QUESTION_H = 148;
constexpr double AREA_W = 382, AREA_H = 40, AREA_LIFT = 12;  // and how far it is above the lower side of the window

constexpr look::Wheel WHEEL{100, 122, 86, 73, 69};

constexpr std::array<uint32_t, 16> SWATCHES = {0x000000, 0x3b3b3b, 0x7a7a7a, 0xb8b8b8, 0xffffff, 0x6b3f22, 0xb97a4a, 0xf0c49a,
                                               0xb01218, 0xe84a2a, 0xf59a1c, 0xfad83a, 0x4fa83d, 0x1f8f8a, 0x2b62c9, 0x6a3aa8};
constexpr size_t RECENTS = 8;

// The parts of the panels. Where some overlap, the first one is meant, so small ones come before the row they are on.
std::vector<Part> bar_parts(double w);  // what does not fit is left out, the last things first
Frame bar_middle(double w);             // what is left between the two ends of the bar, for the name of the drawing
std::vector<Part> brush_parts(size_t rows);
std::vector<Part> color_parts();  // without the wheel, because it is round
// With a row for each of these layers, from the top one down. A drawing's only layer cannot be deleted.
std::vector<Part> layer_parts(const std::vector<uint64_t>& rows, bool only);
std::vector<Part> ref_parts(const std::vector<uint64_t>& rows);
std::vector<Part> question_parts(bool exports);
std::vector<Part> area_parts();

// What of a panel is at a place on it, if these are its parts.
Spot spot_on(Panel p, const std::vector<Part>& parts, double x, double y);

// The nearest whole percent, from none to all.
float whole_percent(double t);
std::string in_percent(float part);  // "35%"

// The sliders for the size and the opacity go from one limit of the brush to the other. Each step along the first one
// makes the brush bigger by the same part.
float size_at(const paint::Recipe& r, double t);
double place_of_size(const paint::Recipe& r, float size);
float opacity_at(const paint::Recipe& r, double t);
double place_of_opacity(const paint::Recipe& r, float opacity);

}  // namespace app

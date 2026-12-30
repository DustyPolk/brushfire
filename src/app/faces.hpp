// How the panels look.
//
// All that a picture of a panel depends on is in its face. So a panel has to be drawn again when its face is another one,
// and only then.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "app/line.hpp"
#include "app/panels.hpp"
#include "look/board.hpp"
#include "look/color.hpp"
#include "paint/brush.hpp"
#include "paint/stencil.hpp"

namespace app {

class App;

constexpr double AROUND = 12;  // units around a panel that its shadow takes up

// A stroke of each tool, for the list, made by the engine itself.
struct Samples {
    double scale;
    int w;
    std::vector<std::vector<uint32_t>> strokes;

    // The scale that they are made at for a window. Bigger ones would not fit on a tile.
    static double scale_for(double scale);
    static Samples make(double scale);
};

struct BarFace {
    double w, scale;
    std::optional<Spot> hover;
    paint::Brush brush;
    Draws draws;
    uint32_t rgb;
    int percent;         // how close the canvas is seen
    int degrees;         // how far it is turned
    bool flipped, upright;
    bool cutting;
    bool can_undo, can_redo;
    bool brushes_open, colors_open, layers_open, refs_open;
    std::string name;
    bool unsaved;
    bool operator==(const BarFace&) const = default;

    static BarFace of(const App& a);
    look::Board draw(const look::Font& font) const;
    std::string label(What what) const;
};

struct BrushesFace {
    double scale;
    size_t chosen;  // the row of the brush in the hand
    bool flows;     // and whether it has a flow
    Draws draws;
    float hard, flow;
    std::optional<Spot> hover;
    bool operator==(const BrushesFace&) const = default;

    static BrushesFace of(const App& a);
    look::Board draw(const look::Font& font, const Samples& samples) const;
};

struct ColorsFace {
    double scale;
    look::Hsv color;
    std::vector<uint32_t> recent;
    std::optional<Spot> hover;
    bool erasing, picking;
    bool operator==(const ColorsFace&) const = default;

    static ColorsFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

// A layer or a reference image as its row shows it.
struct RowFace {
    uint64_t id;
    std::string name;
    bool shown, locked, chosen;
    bool clipped = false;
    bool operator==(const RowFace&) const = default;
};

struct LayersFace {
    double scale;
    std::optional<Spot> hover;
    std::vector<RowFace> rows;
    size_t all, above;  // how many layers there are, and how many of them are above the ones with a row
    float opacity;
    bool locked, clipped, can_clip, multiplies, can_merge;
    std::optional<uint64_t> naming;
    Line line;
    bool operator==(const LayersFace&) const = default;

    static LayersFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

struct RefsFace {
    double scale;
    std::optional<Spot> hover;
    std::vector<RowFace> rows;
    size_t all, above;
    bool has_chosen;
    float opacity;
    bool behind;
    bool operator==(const RefsFace&) const = default;

    static RefsFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

struct QuestionFace {
    double scale;
    bool exports;
    std::string name;
    bool bare;
    std::optional<Spot> hover;
    bool operator==(const QuestionFace&) const = default;

    static QuestionFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

struct AreaFace {
    double scale;
    std::optional<Spot> hover;
    Outline outline;
    paint::Joins joins;
    bool has_area;
    bool operator==(const AreaFace&) const = default;

    static AreaFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

struct NoteFace {
    double scale;
    std::string text;
    bool operator==(const NoteFace&) const = default;

    static NoteFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

}  // namespace app

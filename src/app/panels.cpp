#include "app/panels.hpp"

#include <algorithm>
#include <cmath>

#include "paint/brush.hpp"

namespace app {

namespace {

constexpr double BUTTON_W = 46, SLIDER_W = 112;
constexpr double TOOLS_W = 554;  // the sliders and the buttons beside them end here

// One of the little squares of color, counted along the rows.
Frame cell(uint64_t i, double top) { return {7 + double(i % 8) * 23.5, top + double(i / 8) * 23.5, 21.5, 21.5}; }

void add_title(std::vector<Part>& to, Panel p) {
    to.push_back({Spot::close(p), {PANEL_W - TITLE_H, 0, TITLE_H, TITLE_H}});
    to.push_back({Spot::title(p), {0, 0, PANEL_W, TITLE_H}});
}

// The head and the rows of a list, and where its foot begins.
double add_list(std::vector<Part>& to, Panel p, What add, What fade, const std::vector<uint64_t>& rows, What eye, What remove, What row, bool only) {
    to.push_back({{add}, {0, 0, TITLE_H, TITLE_H}});
    add_title(to, p);
    to.push_back({{fade}, {4, TITLE_H, 148, LIST_HEAD - TITLE_H}});
    double y = LIST_HEAD;
    for (uint64_t id : rows) {
        to.push_back({{eye, id}, {0, y, 32, ROW_H}});
        if (!only) to.push_back({{remove, id}, {PANEL_W - 30, y, 30, ROW_H}});
        to.push_back({{row, id}, {0, y, PANEL_W, ROW_H}});
        y += ROW_H;
    }
    return y;
}

}  // namespace

Panel Spot::panel() const {
    switch (what) {
        case What::Title:
        case What::Close:
        case What::Blank: return Panel(n);
        case What::Row:
        case What::Draws:
        case What::Library:
        case What::Studio:
        case What::Borrow:
        case What::Hard:
        case What::Flow: return Panel::Brushes;
        case What::Ring:
        case What::Triangle:
        case What::Swatch:
        case What::Recent:
        case What::Eraser:
        case What::Dropper:
        case What::Swap: return Panel::Colors;
        case What::NewLayer:
        case What::Fade:
        case What::Lock:
        case What::Clip:
        case What::Multiply:
        case What::Merge:
        case What::Layer:
        case What::Eye:
        case What::Delete: return Panel::Layers;
        case What::AddRef:
        case What::RefFade:
        case What::PasteRef:
        case What::RefOrder:
        case What::Ref:
        case What::RefEye:
        case What::RefDelete: return Panel::Refs;
        case What::Group:
        case What::Entry:
        case What::GroupBar:
        case What::EntryBar:
        case What::Search:
        case What::Act: return Panel::Library;
        case What::ReportBar: return Panel::Report;
        case What::Answer:
        case What::Bare: return Panel::Question;
        case What::Outline:
        case What::Add:
        case What::Take:
        case What::Invert:
        case What::Drop: return Panel::Area;
        default: return Panel::Bar;
    }
}

bool Spot::slides() const {
    return what == What::Size || what == What::Opacity || what == What::Smooth || what == What::Hard || what == What::Flow || what == What::Fade ||
           what == What::RefFade || what == What::Ring || what == What::Triangle || what == What::GroupBar || what == What::EntryBar ||
           what == What::ReportBar;
}

std::vector<Part> bar_parts(double w) {
    std::vector<Part> out;
    const Part tools[] = {{{What::Brush}, {4, 0, 56, BAR_H}},           {{What::Color}, {60, 0, BUTTON_W, BAR_H}},      {{What::Layers}, {106, 0, BUTTON_W, BAR_H}},
                          {{What::Refs}, {152, 0, BUTTON_W, BAR_H}},    {{What::Size}, {206, 0, SLIDER_W, BAR_H}},      {{What::Opacity}, {322, 0, SLIDER_W, BAR_H}},
                          {{What::Smooth}, {438, 0, SLIDER_W, BAR_H}}};
    for (const Part& p : tools)
        if (p.at.x + p.at.w <= w) out.push_back(p);
    auto add = [&](std::initializer_list<What> buttons, double x) {
        for (What b : buttons) {
            out.push_back({{b}, {x, 0, BUTTON_W, BAR_H}});
            x += BUTTON_W;
        }
    };
    constexpr double GAP = 10, FILES_W = 4 * BUTTON_W + 4, VIEWS_W = 3 * BUTTON_W;
    const bool with_files = w >= TOOLS_W + VIEWS_W + GAP + FILES_W;
    if (with_files) add({What::New, What::Open, What::Save, What::Export}, w - FILES_W);
    const double left = (with_files ? w - FILES_W - GAP : w - 4) - VIEWS_W;
    if (left >= TOOLS_W) add({What::Zoom, What::Undo, What::Redo}, left);
    return out;
}

Frame bar_middle(double w) {
    double right = w;
    for (const Part& p : bar_parts(w))
        if (p.at.x > TOOLS_W) right = std::min(right, p.at.x);
    return {TOOLS_W, 0, std::max(right - TOOLS_W, 0.0), BAR_H};
}

std::vector<Part> brush_parts(size_t rows) {
    constexpr double wide_icon = 24, left = PANEL_W - TITLE_H - 2 * wide_icon;
    std::vector<Part> out{{{What::Studio}, {left, 0, wide_icon, TITLE_H}}, {{What::Library}, {left + wide_icon, 0, wide_icon, TITLE_H}}};
    // On the other side of the title: these are about how the brush is used, and those about what it is. They are a bit
    // narrower, so that there is still enough of the title to move the panel by.
    constexpr double narrow = 22;
    out.push_back({Spot::borrow(paint::Does::Erase), {4, 0, narrow, TITLE_H}});
    out.push_back({Spot::borrow(paint::Does::Blend), {4 + narrow, 0, narrow, TITLE_H}});
    add_title(out, Panel::Brushes);
    for (uint64_t i = 0; i < rows; i++) out.push_back({{What::Row, i}, {0, TITLE_H + double(i) * TOOL_H, PANEL_W, TOOL_H}});
    const double tips = TITLE_H + double(rows) * TOOL_H;
    constexpr double half = PANEL_W / 2;
    out.push_back({{What::Hard}, {0, tips, half, TIPS_H}});
    out.push_back({{What::Flow}, {half, tips, half, TIPS_H}});
    constexpr double wide = PANEL_W / DRAWS;
    for (int i = 0; i < DRAWS; i++) out.push_back({Spot::draws(Draws(i)), {i * wide, tips + TIPS_H, wide, DRAWS_H}});
    return out;
}

std::vector<Part> color_parts() {
    std::vector<Part> out;
    add_title(out, Panel::Colors);
    // In a corner that the ring of the wheel leaves free.
    out.push_back({{What::Swap}, {3, 31, 30, 30}});
    out.push_back({{What::Eraser}, {4, 184, 26, 26}});
    out.push_back({{What::Dropper}, {PANEL_W - 30, 184, 26, 26}});
    for (uint64_t i = 0; i < SWATCHES.size(); i++) out.push_back({{What::Swatch, i}, cell(i, 217)});
    for (uint64_t i = 0; i < RECENTS; i++) out.push_back({{What::Recent, i}, cell(i, 273)});
    return out;
}

std::vector<Part> layer_parts(const std::vector<uint64_t>& rows, bool only) {
    std::vector<Part> out;
    const double y = add_list(out, Panel::Layers, What::NewLayer, What::Fade, rows, What::Eye, What::Delete, What::Layer, only) + 5;
    constexpr double half = (PANEL_W - 17) / 2, high = LIST_FOOT - 11, next = LAYERS_FOOT - LIST_FOOT;
    out.push_back({{What::Lock}, {6, y, half, high}});
    out.push_back({{What::Clip}, {11 + half, y, half, high}});
    out.push_back({{What::Multiply}, {6, y + next, half, high}});
    out.push_back({{What::Merge}, {11 + half, y + next, half, high}});
    return out;
}

std::vector<Part> ref_parts(const std::vector<uint64_t>& rows) {
    std::vector<Part> out;
    const double end = add_list(out, Panel::Refs, What::AddRef, What::RefFade, rows, What::RefEye, What::RefDelete, What::Ref, false);
    const double y = (rows.empty() ? end + REFS_EMPTY_H : end) + 5;
    constexpr double half = (PANEL_W - 18) / 2, high = LIST_FOOT - 11;
    out.push_back({{What::PasteRef}, {6, y, half, high}});
    out.push_back({{What::RefOrder}, {12 + half, y, half, high}});
    return out;
}

std::vector<Part> question_parts(bool exports) {
    std::vector<Part> out;
    if (exports) out.push_back({{What::Bare}, {12, 48, 196, 30}});
    for (uint64_t i = 0; i < 3; i++) out.push_back({{What::Answer, i}, {16 + double(i) * 120, 100, 112, 32}});
    return out;
}

std::vector<Part> area_parts() {
    std::vector<Part> out;
    constexpr double y = 6, high = AREA_H - 2 * y;
    for (uint64_t i = 0; i < 3; i++) out.push_back({{What::Outline, i}, {6 + double(i) * 38, y, 36, high}});
    out.push_back({{What::Add}, {128, y, 52, high}});
    out.push_back({{What::Take}, {184, y, 66, high}});
    out.push_back({{What::Invert}, {260, y, 58, high}});
    out.push_back({{What::Drop}, {322, y, 54, high}});
    return out;
}

Spot spot_on(Panel p, const std::vector<Part>& parts, double x, double y) {
    for (const Part& part : parts)
        if (part.at.has(x, y)) return part.spot;
    if (p == Panel::Colors) {
        const double far = std::hypot(x - WHEEL.x, y - WHEEL.y);
        // A little beside them still counts.
        if (far <= WHEEL.outer + 3 && far >= WHEEL.inner - 1) return {What::Ring};
        if (far < WHEEL.inner && WHEEL.depth(x, y) >= -4) return {What::Triangle};
    }
    return Spot::blank(p);
}

float whole_percent(double t) { return float(std::round(std::clamp(t, 0.0, 1.0) * 100)) / 100; }
std::string in_percent(float part) { return std::to_string(std::lround(part * 100)) + "%"; }

float size_at(const paint::Recipe& r, double t) {
    const double least = double(r.least_size), most = double(r.most_size);
    return float(std::clamp(std::round(least * std::pow(most / least, std::clamp(t, 0.0, 1.0))), least, most));
}
double place_of_size(const paint::Recipe& r, float size) {
    const double least = double(r.least_size), most = double(r.most_size);
    return most > least ? std::log(std::clamp(double(size), least, most) / least) / std::log(most / least) : 1;
}

float opacity_at(const paint::Recipe& r, double t) {
    return std::clamp(whole_percent(std::lerp(double(r.least_opacity), double(r.most_opacity), t)), r.least_opacity, r.most_opacity);
}
double place_of_opacity(const paint::Recipe& r, float opacity) {
    return r.most_opacity > r.least_opacity ? double(opacity - r.least_opacity) / double(r.most_opacity - r.least_opacity) : 1;
}

}  // namespace app

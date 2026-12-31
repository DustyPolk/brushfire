// Where the panels of the app are, and what a press on them does.
#include <algorithm>
#include <cmath>

#include "app/app.hpp"
#include "app/studio.hpp"

namespace app {

using namespace paint;

namespace {

constexpr double LEAST_ROWS = 2;  // layers that are in sight if there are that many

}  // namespace

// Puts them under each other on the right side of the window, and beside that if it is not high enough. Or all of them stay in
// the columns that they are in.
void App::arrange(bool in_columns) {
    const double top = BAR_H + GAP;
    double x = w - PANEL_W - GAP, y = top;
    for (Panel p : {Panel::Brushes, Panel::Colors, Panel::Layers}) {
        // The layers panel wants room for some layers. More brushes than everybody begins with may take that of one of them.
        const double high = p == Panel::Brushes  ? brushes_h(pins_ + extra_)
                            : p == Panel::Colors ? COLORS_H
                                                 : LIST_HEAD + (LEAST_ROWS - (pins_ + extra_ > size_t(TOOLS) ? 1 : 0)) * ROW_H + LAYERS_FOOT;
        const double left = x - PANEL_W - GAP;
        if (in_columns ? place_of(p).x < x : y + high > h && y > top && left >= 0) x = left, y = top;
        place_of(p) = kept_in(p, {x, y, place_of(p).open});
        y += high + GAP;
    }
    place_of(Panel::Refs) = kept_in(Panel::Refs, {GAP, top, place_of(Panel::Refs).open});
}

// The Brush panel may be higher than before. The row of a brush that is not pinned keeps its room once there was one, or the
// panels below would jump about whenever another brush is taken.
void App::make_room() {
    const size_t pins = library.pins().size();
    const bool extra = !library.is_pinned(in_hand);
    if (pins == pins_ && (extra_ || !extra)) return;
    const Place top = place_of(Panel::Brushes);
    const double was = top.y + brushes_h(pins_ + extra_);
    pins_ = pins;
    extra_ = extra;
    // The library would cover a new column. It cannot make room for one, or it would move away under the hand that uses it.
    if (tidy_) arrange(place_of(Panel::Library).open);
    else {
        // What the user has put below it goes down as far as it has to, and as there is room in the window.
        std::vector<Panel> below;
        for (Panel p : {Panel::Colors, Panel::Layers, Panel::Refs})
            if (std::abs(place_of(p).x - top.x) < PANEL_W && place_of(p).y >= was) below.push_back(p);
        std::sort(below.begin(), below.end(), [&](Panel a, Panel b) { return place_of(a).y < place_of(b).y; });
        double low = top.y + brushes_h(pins_ + extra_) + GAP;
        for (Panel p : below) {
            double& y = place_of(p).y;
            // A list can do with one row.
            y = std::max(y, std::min(low, h - (p == Panel::Colors ? COLORS_H : LIST_HEAD + ROW_H + LAYERS_FOOT)));
            low = y + height_of(p) + GAP;
        }
    }
    point();
}

// The window has another size. Panels that were moved keep their distance to the side they are nearer to.
void App::resize(double w_, double h_, double scale_) {
    const double was = w;
    w = w_ / scale_;
    h = h_ / scale_;
    scale = scale_;
    if (tidy_) arrange();
    for (Panel p : {Panel::Brushes, Panel::Colors, Panel::Layers, Panel::Refs, Panel::Library}) {
        Place& at = place_of(p);
        if ((p == Panel::Library ? browse.moved : !tidy_) && at.x + width_of(p) / 2 > was / 2) at.x += w - was;
        at = kept_in(p, at);
    }
    if (!browse.moved) put_library();
    put_report();
    if (studio) studio->resize(w, h, scale);
    point();
}

// Where a panel has to be so that enough of it stays in the window to get hold of it.
App::Place App::kept_in(Panel p, Place at) const {
    return {std::clamp(at.x, 0.0, std::max(w - width_of(p), 0.0)), std::clamp(at.y, BAR_H, std::max(h - TITLE_H, BAR_H)), at.open};
}

std::optional<Frame> App::frame(Panel p) const {
    if (p == Panel::Bar) return Frame{0, 0, w, BAR_H};
    if (p == Panel::Question) {
        if (!question) return {};
        return Frame{std::round((w - QUESTION_W) / 2), std::round((h - QUESTION_H) / 2), QUESTION_W, QUESTION_H};
    }
    if (p == Panel::Area) {
        if (draws != Draws::Select) return {};
        return Frame{std::round((w - AREA_W) / 2), h - AREA_H - AREA_LIFT, AREA_W, AREA_H};
    }
    const Place& at = place_of(p);
    if (!at.open) return {};
    return Frame{at.x, at.y, width_of(p), height_of(p)};
}

double App::width_of(Panel p) const { return p == Panel::Library ? stock().w : p == Panel::Report ? REPORT_W : PANEL_W; }

double App::height_of(Panel p) const {
    switch (p) {
        case Panel::Library: return stock().h();
        case Panel::Report: return report_h(report_rows());
        case Panel::Brushes: return brushes_h(brush_rows().size());
        case Panel::Colors: return COLORS_H;
        case Panel::Refs: return LIST_HEAD + (drawing.references().empty() ? REFS_EMPTY_H : double(ref_row_count()) * ROW_H) + LIST_FOOT;
        default: return LIST_HEAD + double(row_count()) * ROW_H + LAYERS_FOOT;
    }
}

std::vector<Part> App::parts(Panel p) const {
    switch (p) {
        case Panel::Bar: return bar_parts(w);
        case Panel::Brushes: return brush_parts(brush_rows().size());
        case Panel::Colors: return color_parts();
        case Panel::Layers: return layer_parts(rows(), drawing.layers().size() == 1);
        case Panel::Refs: return ref_parts(ref_rows());
        case Panel::Library: return library_parts(stock());
        case Panel::Report: return report_parts(report_rows(), report.rows.size() > report_rows());
        case Panel::Area: return area_parts();
        case Panel::Question: break;
    }
    return question ? question_parts(question->exports) : std::vector<Part>{};
}

// How many layers have a row in sight: as many as there is room for under the panel's title.
size_t App::row_count() const {
    const double room = (h - place_of(Panel::Layers).y - LIST_HEAD - LAYERS_FOOT - 8) / ROW_H;
    return std::min(drawing.layers().size(), size_t(std::clamp(room, 1.0, 12.0)));
}

size_t App::ref_row_count() const {
    const double room = (h - place_of(Panel::Refs).y - LIST_HEAD - LIST_FOOT - 8) / ROW_H;
    return std::min(drawing.references().size(), size_t(std::clamp(room, 3.0, 8.0)));
}

size_t App::first_row() const { return std::min(size_t(std::round(scroll_)), drawing.layers().size() - row_count()); }
size_t App::first_ref_row() const { return std::min(size_t(std::round(ref_scroll_)), drawing.references().size() - ref_row_count()); }

std::vector<uint64_t> App::rows() const {
    std::vector<uint64_t> out;
    const size_t end = drawing.layers().size() - first_row();
    for (size_t i = 1; i <= row_count(); i++) out.push_back(drawing.layers()[end - i].id);
    return out;
}

std::vector<uint64_t> App::ref_rows() const {
    std::vector<uint64_t> out;
    const size_t end = drawing.references().size() - first_ref_row();
    for (size_t i = 1; i <= ref_row_count(); i++) out.push_back(drawing.references()[end - i].id);
    return out;
}

// What is at a place in the window, in units. None is the canvas.
std::optional<Spot> App::spot_at(double x, double y) const {
    // The ones on top come first.
    for (Panel p : {Panel::Question, Panel::Bar, Panel::Report, Panel::Library, Panel::Refs, Panel::Layers, Panel::Colors, Panel::Brushes,
                    Panel::Area}) {
        if (is_waiting() && p != Panel::Question) return Spot::blank(Panel::Question);
        if (auto f = frame(p); f && f->has(x, y)) return spot_on(p, parts(p), x - f->x, y - f->y);
    }
    return {};
}

void App::point() {
    hover = pointer ? spot_at(pointer->x / scale, pointer->y / scale) : std::nullopt;
    // Of the studio, only the pad is something to paint on.
    if (studio && !is_waiting()) hover = studio->hover ? std::optional(Spot::blank(Panel::Bar)) : std::nullopt;
}

void App::leave_window() {
    pointer.reset();
    if (studio) studio->leave_window();
    point();
}

void App::toggle(Panel p) {
    bool& open = place_of(p).open;
    if (p == Panel::Library) return open ? close_library() : open_library();
    open = !open;
    if (p == Panel::Refs) refs_dismissed_ = !open;
    point();
}

void App::press_on(Spot spot, const Hand& hand) {
    hold_ = Pressing{spot};
    if (spot.slides()) slide(spot, hand);
    switch (spot.what) {
        case What::Title:
            if (auto f = frame(spot.panel())) hold_ = Dragging{spot.panel(), hand.x / scale - f->x, hand.y / scale - f->y};
            break;
        // These answer at once, the rest when they are let go.
        case What::Row: take(brush_rows()[spot.n]); break;
        case What::Draws: draw_as(Draws(spot.n)); break;
        case What::Swatch: choose(SWATCHES[spot.n]); break;
        case What::Recent:
            if (spot.n < recent.size()) choose(recent[spot.n]);
            break;
        case What::Layer: press_layer(spot.n, hand); break;
        case What::Ref: select_ref(spot.n); break;
        case What::Group:
        case What::Entry:
        case What::Search:
        case What::Act: press_library(spot, hand); break;
        default: break;
    }
}

// Moves what is held on a slider or on the wheel to where the hand is.
void App::slide(Spot spot, const Hand& hand) {
    const auto f = frame(spot.panel());
    if (!f) return;
    const double x = hand.x / scale - f->x, y = hand.y / scale - f->y;
    if (spot.what == What::Ring) return paint_with({WHEEL.hue_at(x, y), color.s, color.v});
    if (spot.what == What::Triangle) return paint_with(WHEEL.color_at(color.h, x, y));
    if (spot.panel() == Panel::Library) return slide_library(spot, y);
    if (spot.what == What::ReportBar) {
        const double middle_row = (y - TITLE_H) / (f->h - TITLE_H) * double(report.rows.size());
        return scroll_report(middle_row - double(report_rows()) / 2 - report_scroll_);
    }
    Brush& b = sliders();
    for (const Part& p : parts(spot.panel())) {
        if (p.spot != spot) continue;
        const double t = std::clamp((x - p.at.x - SLIDER_PAD) / (p.at.w - 2 * SLIDER_PAD), 0.0, 1.0);
        switch (spot.what) {
            case What::Size: b.size = size_at(*b.make, t); break;
            case What::Opacity: b.opacity = opacity_at(*b.make, t); break;
            case What::Smooth: b.smooth = whole_percent(t); break;
            case What::Hard:
                if (has_hardness(*wielded().make)) b.hard = whole_percent(t);
                break;
            case What::Flow:
                if (has_flow(*wielded().make)) b.flow = std::max(whole_percent(t), 0.01f);
                break;
            case What::RefFade:
                if (selected_ref) drawing.fade_reference(*selected_ref, whole_percent(t));
                break;
            default: drawing.fade_layer(whole_percent(t)); break;
        }
    }
}

void App::click(Spot spot) {
    switch (spot.what) {
        case What::Brush: toggle(Panel::Brushes); break;
        case What::Color: toggle(Panel::Colors); break;
        case What::Layers: toggle(Panel::Layers); break;
        case What::Refs: toggle(Panel::Refs); break;
        case What::Close: toggle(spot.panel()); break;
        case What::Library: toggle(Panel::Library); break;
        case What::Studio: change_brush(in_hand); break;
        case What::Borrow: borrow(Does(spot.n)); break;
        case What::Act: act(Act(spot.n)); break;
        case What::Zoom: zoom_home(); break;
        case What::Undo: undo(); break;
        case What::Redo: redo(); break;
        case What::New: leave_for(Next::New); break;
        case What::Open: leave_for(Next::Open); break;
        case What::Save: wish = Wish::Save; break;
        case What::Export: ask_export(); break;
        case What::Eraser: toggle_eraser(); break;
        case What::Dropper: picking = !picking; break;
        case What::Swap: swap_colors(); break;
        case What::NewLayer: drawing.add_layer(); break;
        case What::Lock: toggle_lock(); break;
        case What::Clip: toggle_clip(); break;
        case What::Multiply: drawing.mix_layer(drawing.layer().mix == Mix::Multiply ? Mix::Normal : Mix::Multiply); break;
        case What::Merge: drawing.merge_down(); break;
        case What::Eye: drawing.toggle_layer(spot.n); break;
        case What::Delete: delete_layer(spot.n); break;
        case What::AddRef: wish = Wish::AddRef; break;
        case What::PasteRef: wish = Wish::Paste; break;
        case What::RefOrder:
            if (const Reference* r = chosen_ref()) drawing.set_reference_above(r->id, !r->above);
            break;
        case What::RefEye: drawing.toggle_reference(spot.n); break;
        case What::RefDelete: delete_ref(spot.n); break;
        case What::Answer: answer(spot.n); break;
        case What::Bare: bare = !bare; break;
        case What::Outline: outline = Outline(spot.n); break;
        case What::Add: joins = joins == Joins::Add ? Joins::New : Joins::Add; break;
        case What::Take: joins = joins == Joins::Take ? Joins::New : Joins::Take; break;
        case What::Invert: invert_area(); break;
        case What::Drop: drawing.drop_area(); break;
        default: break;
    }
    // Another layer may be marked now, or this one may be another way.
    if (spot.panel() == Panel::Layers) take_up();
    if (spot.what == What::NewLayer || spot.what == What::Merge || spot.what == What::Delete) reveal();
    point();
}

void App::wheel(double dx, double dy, const Hand& hand) {
    pointer = {hand.x, hand.y};
    if (to_studio([&] { studio->wheel(dx, dy, hand, mods_); })) return;
    point();
    if (!hover) {
        if (dx != 0) camera.pan(-dx * 60 * scale, 0);
        if (dy != 0) zoom_by(std::pow(1.2, dy), hand.x, hand.y);
        return;
    }
    // A wheel that is only pushed to its side changes nothing on a panel.
    if (dy == 0) return;
    Brush& b = sliders();
    switch (hover->what) {
        case What::Size: grow(dy); break;
        case What::Opacity: b.opacity = std::clamp(whole_percent(double(b.opacity) + dy * 0.05), b.make->least_opacity, b.make->most_opacity); break;
        case What::Smooth: steady(dy); break;
        case What::Hard: harden(dy); break;
        case What::Flow:
            if (has_flow(*wielded().make)) b.flow = std::max(whole_percent(double(b.flow) + dy * 0.05), 0.01f);
            break;
        case What::Fade: drawing.fade_layer(whole_percent(double(drawing.layer().opacity) + dy * 0.05)); break;
        case What::RefFade:
            if (const Reference* r = chosen_ref()) drawing.fade_reference(r->id, whole_percent(double(r->opacity) + dy * 0.05));
            break;
        default:
            if (hover->panel() == Panel::Layers) scroll_by(-dy);
            else if (hover->panel() == Panel::Refs) scroll_refs_by(-dy);
            else if (hover->panel() == Panel::Library) scroll_library(over_groups(), over_groups() ? -2 * dy : -dy);
            else if (hover->panel() == Panel::Report) scroll_report(-3 * dy);
            break;
    }
}

// In the middle of the window, where nobody overlooks it.
void App::put_report() {
    Place& at = place_of(Panel::Report);
    at = kept_in(Panel::Report, {std::round((w - REPORT_W) / 2), std::round((h - report_h(report_rows())) / 2), at.open});
}

size_t App::report_rows() const {
    const double room = std::floor((h - BAR_H - 2 * GAP - report_h(0)) / (report_h(1) - report_h(0)));
    return std::min(report.rows.size(), size_t(std::clamp(room, 1.0, double(REPORT_ROWS))));
}

size_t App::first_report_row() const { return std::min(size_t(std::round(report_scroll_)), report.rows.size() - report_rows()); }

void App::scroll_report(double rows) {
    report_scroll_ = std::clamp(report_scroll_ + rows, 0.0, double(report.rows.size() - report_rows()));
    point();
}

}  // namespace app

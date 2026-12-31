#include "app/studio.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "paint/numbers.hpp"

namespace app {

using namespace paint;

namespace {

// How long a message stays, and how much longer for each of its bytes, so that a long one can be read as well.
constexpr uint64_t NOTE_NS = 2'000'000'000, LETTER_NS = 50'000'000;
constexpr uint64_t ROW_NS = 120'000'000;    // how long a row takes to go by while a layer is carried past the end
constexpr double STOP = 0.05;               // a canvas that is turned by hand stops this close to upright, in radians
constexpr double LEAST = 4;                 // units that the hand has to go for a part of the canvas
constexpr double LEAST_ROWS = 2;            // layers that are in sight if there are that many

std::string quoted(const std::string& name) { return "“" + name + "”"; }

// The nearest whole percent, from none to all.
float percent(double t) { return float(std::round(std::clamp(t, 0.0, 1.0) * 100)) / 100; }

template <class T>
size_t index_of(const std::vector<T>& all, uint64_t id) {
    return size_t(std::find_if(all.begin(), all.end(), [&](const T& t) { return t.id == id; }) - all.begin());
}

// A brush of the library that is like this: the last one that was, if it still is, or else the first one. Empty if there is
// none.
template <class F>
std::string like(const Library& library, const std::string& last, F is_it) {
    if (const Entry* e = library.find(last); e && is_it(*e->brush.make)) return last;
    for (const Set& s : library.sets())
        for (const std::string& id : s.brushes)
            if (is_it(*library.find(id)->brush.make)) return id;
    return {};
}

}  // namespace

std::string last_part(const std::string& path) { return path.substr(path.rfind('/') + 1); }

App::App(double w_, double h_, double scale_) : w(w_ / scale_), h(h_ / scale_), scale(scale_), saved_(drawing.mark()) {
    place_of(Panel::Refs).open = place_of(Panel::Library).open = place_of(Panel::Report).open = false;
    browse.group.set = library.set_of(in_hand)->id;
    arrange();
}

App::App(App&&) = default;
App::~App() = default;

bool App::is_busy() const {
    if (studio) return studio->is_busy();
    return drawing.is_drawing() || rows_pass() != 0 || list_passes() != 0 || holds<Ruling>() || behind_;
}
bool App::is_holding() const { return studio ? studio->is_holding() : !std::holds_alternative<Nothing>(hold_); }
bool App::is_writing() const { return studio ? studio->typing.has_value() : naming || browse.types != Browse::Types::Nothing; }

// Panels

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
            case What::Size: b.size = size_at(t); break;
            case What::Opacity: b.opacity = std::max(percent(t), 0.01f); break;
            case What::Smooth: b.smooth = percent(t); break;
            case What::Hard: b.hard = percent(t); break;
            case What::Flow:
                if (has_flow(*wielded().make)) b.flow = std::max(percent(t), 0.01f);
                break;
            case What::RefFade:
                if (selected_ref) drawing.fade_reference(*selected_ref, percent(t));
                break;
            default: drawing.fade_layer(percent(t)); break;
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
    if (to_studio([&] { studio->wheel(dx, dy, hand); })) return;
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
        case What::Opacity: b.opacity = std::max(percent(double(b.opacity) + dy * 0.05), 0.01f); break;
        case What::Smooth: steady(dy); break;
        case What::Hard: harden(dy); break;
        case What::Flow:
            if (has_flow(*wielded().make)) b.flow = std::max(percent(double(b.flow) + dy * 0.05), 0.01f);
            break;
        case What::Fade: drawing.fade_layer(percent(double(drawing.layer().opacity) + dy * 0.05)); break;
        case What::RefFade:
            if (const Reference* r = chosen_ref()) drawing.fade_reference(r->id, percent(double(r->opacity) + dy * 0.05));
            break;
        default:
            if (hover->panel() == Panel::Layers) scroll_by(-dy);
            else if (hover->panel() == Panel::Refs) scroll_refs_by(-dy);
            else if (hover->panel() == Panel::Library) scroll_library(over_groups(), over_groups() ? -2 * dy : -dy);
            else if (hover->panel() == Panel::Report) scroll_report(-3 * dy);
            break;
    }
}

// The view

void look_closer(Camera& camera, double factor, double x, double y) {
    const double now = camera.zoom;
    double next = now * factor;
    if ((now < 1 && next > 0.98) || (now > 1 && next < 1.02)) next = 1;
    camera.zoom_to(x, y, next);
}

void App::zoom_by(double factor, double x, double y) { look_closer(camera, factor, x, y); }

// Shows the canvas upright. If it is that already, makes it as big as life, and after that shows all of the drawing.
void App::zoom_home() {
    if (!camera.is_upright()) camera = upright();
    else if (camera.zoom != 1) camera.zoom_to(middle().x, middle().y, 1);
    else show_all();
}

// Turns the canvas around the middle of the window. It stops for a moment where its sides go up and across.
void App::turn_view(double turn) {
    constexpr double QUARTER = std::numbers::pi / 2;
    const double exact = std::round(turn / QUARTER) * QUARTER;
    camera.turn_to(middle().x, middle().y, std::abs(turn - exact) < STOP ? exact : turn);
}

Camera App::upright() const { return camera.upright(w * scale, h * scale); }

void App::show_all() {
    const auto all = drawing.all_bounds();
    camera = {};
    if (!all) return;
    // The toolbar is in front of the canvas.
    const double bar = BAR_H * scale;
    camera = Camera::fit_of(*all, w * scale, h * scale - bar);
    camera.pan(0, bar);
}

// The tools

void App::take(const std::string& id) {
    const Entry* e = library.find(id);
    if (!e) return;
    const Does does = e->brush.make->does;
    // Whoever takes an eraser wants to rub, whatever was drawn before. The last two take no brush, so whoever takes one
    // wants to paint.
    if (does == Does::Erase || draws == Draws::Fill || draws == Draws::Select) draw_as(Draws::Free);
    if (does == Does::Erase) eraser_ = id;
    else former_ = id;
    if (does == Does::Paint) painter_ = id;
    if (id != in_hand) borrowed.reset();
    in_hand = id;
}

Brush App::wielded() const {
    Brush b = brush();
    if (!borrowed || does_already(*borrowed)) return b;
    Recipe r = *b.make;
    r.does = *borrowed;
    b.make = std::make_shared<const Recipe>(std::move(r));
    return b;
}

void App::borrow(Does does) {
    const bool rubs = does == Does::Erase;
    if (does_already(does)) return say(quoted(brush().make->name) + (rubs ? " erases already" : " blends already"));
    borrowed = borrowed == does ? std::nullopt : std::optional(does);
    // Whoever does this wants to use the brush, which these draw modes would not.
    if (borrowed && (draws == Draws::Select || (draws == Draws::Fill && !rubs))) draw_as(Draws::Free);
}

// The brush that rubs out, for whoever turns the pen around or presses E: the last one there was in the hand, or any other
// of the library. Empty if there is none.
std::string App::rubber() const { return like(library, eraser_, [](const Recipe& r) { return r.does == Does::Erase; }); }

void App::toggle_eraser() {
    if (brush().make->does == Does::Erase) take(like(library, former_, [](const Recipe& r) { return r.does != Does::Erase; }));
    else if (const std::string id = rubber(); !id.empty()) take(id);
    else say("No brush in the library rubs out");
}

// Makes the brush wider by some steps, or thinner.
void App::grow(double steps) {
    float& size = sliders().size;
    const double now = double(size);
    double next = std::round(now * std::pow(1.15, steps));
    if (next == now) next += steps > 0 ? 1 : -1;
    size = std::clamp(float(next), 1.0f, 500.0f);
}

// Takes more of the shaking out of the lines by some steps, or less.
void App::steady(double steps) {
    float& smooth = sliders().smooth;
    smooth = percent(double(smooth) + steps * 0.05);
}

// Makes the tip harder by some steps, or softer.
void App::harden(double steps) {
    float& hard = sliders().hard;
    hard = percent(double(hard) + steps * 0.05);
}

// Whoever chooses a color wants to paint with it, not to rub out or to blend.
void App::paint_with(look::Hsv c) {
    color = c;
    if (takes_color(*brush().make)) return;
    const std::string id = like(library, painter_, takes_color);
    if (id.empty()) return;
    former_ = in_hand = id;
    borrowed.reset();
}

void App::choose(uint32_t rgb) { paint_with(look::Hsv::of(rgb, color)); }

// Puts a color that is painted with among the recent ones.
void App::remember(uint32_t rgb) {
    if (std::find(recent.begin(), recent.end(), rgb) != recent.end()) return;
    recent.insert(recent.begin(), rgb);
    if (recent.size() > RECENTS) recent.pop_back();
}

// Layers

// Paints on the layer whose row is pressed. Pressing it twice gives it another name.
void App::press_layer(uint64_t id, const Hand& hand) {
    const bool twice = last_row_ && last_row_->first == id && hand.at_ns < last_row_->second + TWICE_NS;
    drawing.choose(id);
    if (twice) {
        last_row_.reset();
        hold_ = Nothing{};
        naming = id;
        line = Line::of(drawing.layer().name);
    } else {
        last_row_ = {id, hand.at_ns};
        hold_ = Carrying{id, hand.y, false};
    }
}

void App::write(std::string_view text) {
    if (to_studio([&] { studio->write(text); }) || !is_writing()) return;
    typed().write(text);
    has_typed();
}

// Is done with a name or a search, and keeps it or not. A layer cannot be without a name.
void App::end_naming(bool keep) {
    end_typing(keep);
    const auto id = std::exchange(naming, std::nullopt);
    if (const std::string name = trimmed(line.text); id && keep && !name.empty()) drawing.rename_layer(*id, name);
}

// Puts the layer that the hand carries where the hand is.
void App::carry(uint64_t id) {
    const auto f = frame(Panel::Layers);
    if (!f || !pointer) return;
    const double row = (pointer->y / scale - f->y - LIST_HEAD) / ROW_H;
    const size_t down = first_row() + size_t(std::clamp(row, 0.0, double(row_count()) - 1));
    // Rows are counted from the top, and layers from the lowest one.
    drawing.move_layer(id, drawing.layers().size() - 1 - down);
    point();
}

// Which way the rows have to go because a layer is carried past the end of them. 0 if they can stay.
double App::rows_pass() const {
    const Carrying* c = std::get_if<Carrying>(&hold_);
    const auto f = frame(Panel::Layers);
    if (!c || !c->goes || !f || !pointer) return 0;
    const double y = pointer->y / scale - f->y - LIST_HEAD;
    if (y < 0 && first_row() > 0) return -1;
    return y > double(row_count()) * ROW_H && first_row() + row_count() < drawing.layers().size() ? 1 : 0;
}

// Moves the rows of the layers panel up by some rows, or down.
void App::scroll_by(double rows) {
    scroll_ = std::clamp(scroll_ + rows, 0.0, double(drawing.layers().size() - row_count()));
    if (const Carrying* c = std::get_if<Carrying>(&hold_); c && c->goes) carry(c->id);
    point();
}

// Gets the row of the layer that is painted on into sight.
void App::reveal() {
    const double row = double(drawing.layers().size() - 1 - drawing.at());
    scroll_ = std::clamp(double(first_row()), std::max(row - double(row_count()) + 1, 0.0), row);
}

void App::toggle_lock() {
    drawing.toggle_lock(drawing.layer().id);
    const Layer& l = drawing.layer();
    say(quoted(l.name) + (l.locked ? ": alpha lock is on. Paint only goes on what is there already." : ": alpha lock is off"));
}

// Clips the layer to the one below it, or no longer.
void App::toggle_clip() {
    const Layer& l = drawing.layer();
    const std::string name = quoted(l.name);
    if (drawing.at() == 0 && !l.clipped) return say(name + " is the lowest layer, so there is none that it could be clipped to");
    drawing.clip_layer(!l.clipped);
    say(l.clipped ? name + " is clipped. It only shows where there is paint on " + quoted(drawing.base_of(drawing.at()).name) + "." : name + " is no longer clipped");
}

void App::delete_layer(uint64_t id) {
    if (const size_t i = index_of(drawing.layers(), id); i < drawing.layers().size()) say("Deleted " + quoted(drawing.layers()[i].name) + ". Ctrl+Z brings it back.");
    drawing.delete_layer(id);
}

// Reference images

void App::place_reference(const std::string& name, uint32_t iw, uint32_t ih, std::vector<uint8_t> pixels, std::vector<uint8_t> raw) {
    const double vw = w * scale / camera.zoom, vh = std::max((h - BAR_H) * scale / camera.zoom, 64.0);
    const double wide = iw, high = ih, fit = std::min({1.0, vw * 0.65 / wide, vh * 0.65 / high});
    // However the canvas is turned, the image is upright on the screen.
    const Pose pose{place_at(w * scale / 2, (BAR_H + (h - BAR_H) / 2) * scale), std::max(wide * fit / 2, 4.0), std::max(high * fit / 2, 4.0), camera.lean()};
    selected_ref = drawing.add_reference(name, pose, iw, ih, std::move(pixels), std::move(raw));
    if (!refs_dismissed_) place_of(Panel::Refs).open = true;
    reveal_ref();
    point();
}

// Selects one so that its handles show, or no longer if it is that already.
void App::select_ref(uint64_t id) {
    drawing.settle();
    selected_ref = selected_ref == id ? std::nullopt : std::optional(id);
    point();
}

void App::delete_ref(uint64_t id) {
    if (const Reference* r = drawing.reference(id)) say("Deleted " + quoted(r->name) + ". Ctrl+Z brings it back.");
    drawing.delete_reference(id);
    if (selected_ref == id) selected_ref.reset();
    ref_scroll_ = std::min(ref_scroll_, double(drawing.references().size() - ref_row_count()));
    point();
}

void App::scroll_refs_by(double rows) {
    ref_scroll_ = std::clamp(ref_scroll_ + rows, 0.0, double(drawing.references().size() - ref_row_count()));
    point();
}

void App::reveal_ref() {
    if (!chosen_ref()) return;
    const double row = double(drawing.references().size() - 1 - index_of(drawing.references(), *selected_ref));
    ref_scroll_ = std::clamp(double(first_ref_row()), std::max(row - double(ref_row_count()) + 1, 0.0), row);
}

// The drawing

// A change was undone, or made again.
void App::has_turned() {
    // The hand must not go on with what was undone.
    const Pressing* p = std::get_if<Pressing>(&hold_);
    if (holds<Carrying, Shaping, Pulling, Posing>() || (p && (p->spot.what == What::Fade || p->spot.what == What::RefFade))) hold_ = Nothing{};
    if (!chosen_ref()) selected_ref.reset();
    reveal();
    reveal_ref();
    point();
    if (!drawing.shows(drawing.at())) say(quoted(drawing.layer().name) + " is hidden, so you may not see what changed");
}

std::string App::name() const { return path.empty() ? "Untitled" : last_part(path); }

void App::leave_for(Next next) {
    // First there is the brush in the studio, which may not be saved either.
    if (studio) {
        after_studio_ = next;
        studio->close();
        return heed_studio();
    }
    // A stroke that is being made is a part of the drawing, and so is a name.
    end_naming(true);
    drawing.settle();
    if (is_unsaved()) question = Question{false, next};
    else go(next);
    point();
}

void App::go(Next next) {
    switch (next) {
        case Next::New: show(Drawing(), {}, ""); break;
        case Next::Open: wish = Wish::Open; break;
        case Next::Quit: wish = Wish::Quit; break;
    }
}

void App::answer(uint64_t i) {
    if (!question) return;
    const Question asked = *question;
    question.reset();
    after_saving_.reset();
    point();
    if (asked.exports) {
        part.reset();
        cutting = i == 1;
        if (i == 0) wish = Wish::Export;
        if (cutting) say("Drag a box around what should be in the picture. Esc stops.");
    } else if (i == 0) {
        after_saving_ = asked.next;
        wish = Wish::Save;
    } else if (i == 1) go(asked.next);
}

// Asks what a picture should show.
void App::ask_export() {
    end_naming(true);
    // Nothing that is still being changed should be in the way of choosing a part.
    drawing.settle();
    selected_ref.reset();
    if (holds<Cutting>()) hold_ = Nothing{};
    cutting = false;
    question = Question{true};
    point();
}

// The part of the canvas between where the hand began to choose one and where it is now, in whole places.
std::optional<Area> App::cut_area() const {
    const Cutting* c = std::get_if<Cutting>(&hold_);
    if (!c || !pointer) return {};
    const Point a = c->from, b = place_at(pointer->x, pointer->y);
    auto whole = [](double x) { return whole_number<int64_t>(std::round(x)); };
    return Area{whole(std::min(a.x, b.x)), whole(std::min(a.y, b.y)), whole(std::max(a.x, b.x)), whole(std::max(a.y, b.y))};
}

std::optional<std::array<Point, 4>> App::cut_box() const {
    const auto t = cut_area();
    if (!t) return {};
    const double x0 = double(t->x0), y0 = double(t->y0), x1 = double(t->x1), y1 = double(t->y1);
    return std::array{camera.to_window(x0, y0), camera.to_window(x1, y0), camera.to_window(x1, y1), camera.to_window(x0, y1)};
}

// The hand has chosen a part of the canvas, if it went far enough for that.
void App::end_cut() {
    const auto t = cut_area();
    if (!t) return;
    const double least = std::max(LEAST * scale / camera.zoom, 1.0);
    if (double(t->x1 - t->x0) < least || double(t->y1 - t->y0) < least) return;
    if (const auto all = drawing.bounds(); all && !t->meets(*all)) return say("Nothing is drawn there. Drag a box around something, or press Esc to stop.");
    cutting = false;
    part = t;
    wish = Wish::Export;
}

void App::has_saved(const std::string& to) {
    path = to;
    saved_ = drawing.mark();
    say("Saved " + name());
    if (const auto next = std::exchange(after_saving_, std::nullopt)) go(*next);
}

// A file is being picked in another window, or not any more.
void App::go_away(bool is_away) {
    away = is_away;
    // Whatever was said until now is about something else.
    note.clear();
    point();
}

void App::show(Drawing d, Camera c, const std::string& from) {
    saved_ = d.mark();
    drawing = std::move(d);
    drawing_no++;
    camera = c;
    path = from;
    hold_ = Nothing{};
    left_off_.reset();
    lasso_.clear();
    naming.reset();
    selected_ref.reset();
    ref_scroll_ = 0;
    last_row_.reset();
    cutting = false;
    reveal();
    point();
}

void App::bring_back(Drawing d, Camera c, const std::string& from) {
    show(std::move(d), c, from);
    saved_.reset();
    say(from.empty() ? "Brought back the drawing you had not saved" : "Brought back what you had not saved of " + name());
}

void App::let_go() {
    // Nobody can be asked any more, so a changed brush becomes a new one, and the one from before stays as well.
    if (studio && studio->is_changed()) keep_brush(true);
    studio.reset();
    end_naming(true);
    drawing.settle();
    hold_ = Nothing{};
}

void App::say(std::string text) {
    note = std::move(text);
    note_until = 0;
}

void App::tell(Report r) {
    report = std::move(r);
    report_scroll_ = 0;
    place_of(Panel::Report).open = true;
    put_report();
    point();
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

void App::tick(uint64_t now_ns) {
    if (const Ruling* r = std::get_if<Ruling>(&hold_); r && now_ns >= r->until) rule();
    drawing.tick(now_ns);
    if (studio) studio->tick(now_ns);
    if (const double way = rows_pass(), lists = list_passes(); (way != 0 || lists != 0) && now_ns >= scrolled_ns_ + ROW_NS) {
        scrolled_ns_ = now_ns;
        if (way != 0) scroll_by(way);
        else scroll_library(over_groups(), lists);
    }
    make_room();
    if (!drawing.is_drawing()) behind_ = !previews.paint(strokes_in_sight());
    if (note_until == 0) note_until = now_ns + NOTE_NS + note.size() * LETTER_NS;
    if (now_ns >= note_until) note.clear();
}

// Keys

void App::key(uint32_t key, Mods mods, bool again) {
    hold_down(mods);
    if (question) {
        if (key == KEY_ENTER) answer(0);
        if (key == KEY_ESCAPE) answer(2);
        return;
    }
    if (to_studio([&] { studio->key(key, mods, again); })) return;
    if (away) {
        if (key == KEY_ESCAPE) wish = Wish::StopPicking;
        return;
    }
    if (is_writing()) {
        const bool is_command = mods.ctrl && key < KEY_NAMELESS && key != 'a';
        if (key == KEY_ENTER) take_found();
        if (key == KEY_ENTER || key == KEY_TAB || key == KEY_ESCAPE || is_command) end_naming(key != KEY_ESCAPE);
        else {
            typed().key(key, mods);
            has_typed();
        }
        if (!is_command) return;
    }
    const Point m = middle();
    if (key == '=' || key == '+' || key == KEY_PAD_PLUS) return zoom_by(1.25, m.x, m.y);
    if (key == '-' || key == KEY_PAD_MINUS) return zoom_by(0.8, m.x, m.y);
    if (mods.ctrl) {
        if (key == 'z') mods.shift ? redo() : undo();
        else if (key == 'y') redo();
        else if (!again) command(key, mods);
        return;
    }
    switch (key) {
        // A key comes as what it writes without Shift, and on some keyboards that is the brace.
        case '[':
        case '{':
        case ']':
        case '}': {
            const int way = key == '[' || key == '{' ? -1 : 1;
            if (mods.alt) steady(way);
            else if (mods.shift) harden(way * 5);
            else grow(way);
            break;
        }
        // What the hand does must not jump to another place.
        case ',':
        case '.':
            if (!is_holding()) camera.turn_on(m.x, m.y, key == ',' ? -1 : 1);
            break;
        default:
            if (!again) letter(key);
            break;
    }
}

// Ctrl, Alt and Shift count for as long as they are held.
void App::hold_down(Mods mods) {
    const bool other = mods.shift != mods_.shift;
    mods_ = mods;
    // What the hand draws changes at once, and not only when the hand goes on.
    if (other) stretch();
}

void App::command(uint32_t key, Mods mods) {
    switch (key) {
        case 's': wish = mods.shift ? Wish::SaveAs : Wish::Save; break;
        case 'o': leave_for(Next::Open); break;
        case 'n': leave_for(Next::New); break;
        case 'q': leave_for(Next::Quit); break;
        case 'a': select_all(); break;
        case 'b': change_brush(in_hand); break;
        case 'd':
            if (!is_holding()) drawing.drop_area();
            break;
        case 'i': invert_area(); break;
        case 'e': ask_export(); break;
        case 'v': wish = mods.shift ? Wish::AddRef : Wish::Paste; break;
        case '0': camera.zoom_to(middle().x, middle().y, 1); break;
        default: break;
    }
}

void App::letter(uint32_t key) {
    switch (key) {
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            if (key - '1' < library.pins().size()) take(library.pins()[key - '1']);
            break;
        case 'e':
            if (mods_.shift) borrow(Does::Erase);
            else toggle_eraser();
            break;
        case 'u': borrow(Does::Blend); break;
        case 'i': picking = !picking; break;
        case 'x': swap_colors(); break;
        case 's': perfect(); break;
        case 'n': toggle_draws(Draws::Line); break;
        case 'r': toggle_draws(Draws::Rectangle); break;
        case 'o': toggle_draws(Draws::Ellipse); break;
        case 't': toggle_draws(Draws::Triangle); break;
        case 'g': toggle_draws(Draws::Fill); break;
        case 'm':
            if (mods_.shift) next_outline();
            else toggle_draws(Draws::Select);
            break;
        case 'b': toggle(mods_.shift ? Panel::Library : Panel::Brushes); break;
        case 'c': toggle(Panel::Colors); break;
        case 'l': toggle(Panel::Layers); break;
        case 'v': toggle(Panel::Refs); break;
        case 'k': toggle_lock(), take_up(); break;
        case 'j': toggle_clip(), take_up(); break;
        case 'f':
        case KEY_HOME: show_all(); break;
        case 'h':
            if (!is_holding()) camera.flip(middle().x, middle().y);
            break;
        case KEY_SPACE: space_ = true; break;
        case KEY_F11: wish = Wish::FullScreen; break;
        case KEY_ENTER:
            selected_ref.reset();
            drawing.settle();
            break;
        case KEY_DELETE:
        case KEY_BACKSPACE:
            if (selected_ref) delete_ref(*selected_ref);
            else if (!is_holding()) delete_piece();
            break;
        case KEY_ESCAPE:
            if (cutting) {
                cutting = false;
                if (holds<Cutting>()) hold_ = Nothing{};
                say("");
                break;
            }
            if (holds<Moving>()) {
                hold_ = Nothing{};
                break;
            }
            if (frame(Panel::Report)) {
                toggle(Panel::Report);
                break;
            }
            // The library goes first if the pointer is on it, and last if there is something else to get rid of.
            if (frame(Panel::Library) && ((hover && hover->panel() == Panel::Library) || is_at_rest())) {
                close_library();
                break;
            }
            // First the dropper, the image that is selected and the handles go, then the area, and then the shapes. What was
            // taken up from the area goes along with it.
            if (!picking && !selected_ref) {
                if (drawing.area() && (draws == Draws::Select || !drawing.has_handles())) drawing.drop_area();
                else if (!drawing.has_handles()) draw_as(Draws::Free);
            }
            picking = false;
            selected_ref.reset();
            drawing.settle();
            break;
        case KEY_TAB: {
            // All away, or all back.
            const bool open = std::none_of(places_.begin(), places_.end(), [](const Place& p) { return p.open; });
            for (Place& p : places_) p.open = open;
            place_of(Panel::Refs).open = open && !drawing.references().empty() && !refs_dismissed_;
            place_of(Panel::Report).open = false;
            close_library();
            break;
        }
        default: break;
    }
}

void App::key_up(uint32_t key, Mods mods) {
    hold_down(mods);
    if (studio) studio->key_up(key);
    if (key == KEY_SPACE) space_ = false;
}

void App::lose_keys() {
    if (studio) studio->lose_keys();
    space_ = false;
    mods_ = {};
}

}  // namespace app

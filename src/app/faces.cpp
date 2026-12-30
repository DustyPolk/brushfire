#include "app/faces.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "app/app.hpp"
#include "look/icons.hpp"

namespace app {

using look::Board;
using look::Font;
using look::Ink;
namespace icons = look::icons;

namespace {

constexpr uint32_t PANEL = 0x3d3d3d, PANEL_LINE = 0x333333, BAR_TOP = 0x595959, BAR_LOW = 0x474747, EDGE = 0x282828;
constexpr uint32_t TEXT = 0xececec, SOFT = 0xa8a8a8, CHOSEN = 0x363691, WHITE = 0xffffff, BLACK = 0;
constexpr double ROUND = 3;
constexpr double NOTE_H = 34;

std::string in_percent(float part) { return std::to_string(std::lround(part * 100)) + "%"; }

void box(Board& b, const Frame& f, double r, Ink ink) { b.rect(f.x, f.y, f.w, f.h, r, ink); }
double middle(const Frame& f) { return f.x + f.w / 2; }

const char* icon_of(Draws d) {
    switch (d) {
        case Draws::Free: return icons::FREEHAND;
        case Draws::Line: return icons::LINE;
        case Draws::Rectangle: return icons::RECTANGLE;
        case Draws::Ellipse: return icons::ELLIPSE;
        case Draws::Triangle: return icons::TRIANGLE;
        case Draws::Fill: return icons::BUCKET;
        case Draws::Select: break;
    }
    return icons::LASSO;
}

// A slider in a part of a panel, at some height.
void draw_slider(Board& b, const Frame& at, double y, double t, bool lit, bool works = true) {
    const double x = at.x + SLIDER_PAD, w = at.w - 2 * SLIDER_PAD, alpha = works ? 1 : 0.35;
    b.rect(x, y - 1, w, 2, 1, {0x202020, 0.8});
    b.rect(x, y - 1, w * t, 2, 1, {TEXT, alpha});
    if (works && lit) b.disc(x + w * t, y, 9, {WHITE, 0.15});
    b.disc(x + w * t, y, 5.5, {TEXT, alpha});
}

// The body of a panel or of a note, with its shadow.
Board body(double w, double h, double r, double scale) {
    Board b(w, h, scale, AROUND);
    b.shadow(0, 1, w, h, r, AROUND - 1, 0.42);
    b.rect(0, 0, w, h, r, {PANEL});
    return b;
}

Board titled(double h, double scale, const char* title, const std::optional<Spot>& hover, const Font& font) {
    Board b = body(PANEL_W, h, ROUND, scale);
    const double line = 1 / scale;
    b.shade(line, line, PANEL_W - 2 * line, TITLE_H - line, BAR_TOP, BAR_LOW);
    b.rule(0, TITLE_H - line, PANEL_W, {EDGE});
    b.text_mid(font, title, PANEL_W / 2, 18.5, 12, {TEXT});
    b.icon(icons::CROSS, PANEL_W - 21, 7, 14, 2.4, {hover && hover->what == What::Close ? WHITE : SOFT});
    b.frame(0, 0, PANEL_W, h, ROUND, 1, {EDGE});
    return b;
}

// A button at the foot of a panel. One that stays down while something is on has the chosen color then.
void draw_button(Board& b, const Frame& at, bool on, bool lit, bool works = true) {
    box(b, at, 3, on ? Ink{CHOSEN} : Ink{WHITE, !works ? 0.04 : lit ? 0.22 : 0.12});
}

void draw_label(Board& b, const Font& font, const Frame& at, const char* text, bool works = true) {
    b.text_mid(font, text, middle(at), at.y + 15, 11.5, {TEXT, works ? 1 : 0.35});
}

// Which part of a list is in sight, if not all of it is.
void draw_bar_beside(Board& b, size_t all, size_t above, size_t rows) {
    if (all <= rows) return;
    const double part = double(rows) * ROW_H / double(all);
    b.rect(PANEL_W - 4, LIST_HEAD + part * double(above), 3, part * double(rows), 1.5, {WHITE, 0.35});
}

// A small ring that can be seen on every color.
void draw_marker(Board& b, look::At p) {
    b.circle(p.x, p.y, 5.5, 3.2, {BLACK, 0.55});
    b.circle(p.x, p.y, 5.5, 1.6, {WHITE});
}

void draw_cell(Board& b, const Frame& at, uint32_t rgb, bool lit, bool chosen) {
    box(b, at, 2, {rgb});
    if (chosen) {
        b.frame(at.x, at.y, at.w, at.h, 2, 2 * b.scale, {WHITE});
        b.frame(at.x + 2, at.y + 2, at.w - 4, at.h - 4, 1, b.scale, {BLACK, 0.6});
    } else b.frame(at.x, at.y, at.w, at.h, 2, 1, {WHITE, lit ? 0.85 : 0.22});
}

// A line of text that is being typed, in a box.
void draw_line(Board& b, const Line& l, const Frame& at, const Font& font) {
    constexpr double size = 12.5;
    const double room = at.w - 8, x = at.x + 4;
    const std::string_view text = l.text;
    box(b, at, 2, {0x202020});
    b.frame(at.x, at.y, at.w, at.h, 2, 1, {WHITE, 0.55});
    // If it does not fit, the part before the caret is shown.
    size_t from = 0, to = text.size();
    while (font.width(text.substr(from, l.caret - from), size) > room) from = right_of(text, from);
    while (font.width(text.substr(from, to - from), size) > room) to = left_of(text, to);
    const std::string_view seen = text.substr(from, to - from);
    if (l.marked) b.rect(x - 1, at.y + 3, font.width(seen, size) + 2, at.h - 6, 1, {0x5a5ad8});
    b.text(font, seen, x, at.y + 15.5, size, {TEXT});
    if (!l.marked) b.rect(x + font.width(text.substr(from, l.caret - from), size), at.y + 3, 1 / b.scale, at.h - 6, 0, {WHITE});
}

// The spots of a row, and whether it can be deleted.
struct RowSpots {
    What row, eye, remove;
    bool goes;
};

// If `line` is there, it is drawn instead of the name.
void draw_row(Board& b, const RowFace& r, double y, const std::optional<Spot>& hover, const RowSpots& spots, const Line* line, const Font& font) {
    const double thin = 1 / b.scale;
    const bool on_eye = hover == Spot{spots.eye, r.id}, on_cross = hover == Spot{spots.remove, r.id};
    if (r.chosen) b.rect(thin, y, PANEL_W - 2 * thin, ROW_H, 0, {CHOSEN});
    else if (on_eye || on_cross || hover == Spot{spots.row, r.id}) b.rect(thin, y, PANEL_W - 2 * thin, ROW_H, 0, {WHITE, 0.08});
    b.rule(thin, y, PANEL_W - 2 * thin, {PANEL_LINE});
    const double alpha = r.shown ? 1 : 0.45;
    const Ink eye{on_eye ? WHITE : TEXT, alpha}, ink{TEXT, alpha};
    b.icon(r.shown ? icons::EYE : icons::CLOSED_EYE, 9, y + 6.5, 17, 1.9, eye);
    if (r.shown) b.shape(icons::PUPIL, 9, y + 6.5, 17, eye);
    if (spots.goes) b.icon(icons::CROSS, PANEL_W - 22, y + 8.5, 13, 2.4, {on_cross ? WHITE : SOFT});
    if (line) return draw_line(b, *line, {32, y + 4, PANEL_W - 64, ROW_H - 8}, font);
    const double in = r.clipped ? 16 : 0;
    if (r.clipped) b.icon(icons::CLIPPED, 34, y + 8, 14, 2.3, ink);
    double room = PANEL_W - 72 - in;
    if (r.locked) {
        room -= 16;
        b.icon(icons::LOCK, PANEL_W - 45, y + 8.5, 13, 2.1, ink);
    }
    b.text(font, font.fit(r.name, 12.5, room), 36 + in, y + 19.5, 12.5, ink);
}

// What the pointer is on, if that is a part of this panel.
std::optional<Spot> on(const App& a, Panel p) { return a.hover && a.hover->panel() == p ? a.hover : std::nullopt; }

std::vector<uint64_t> ids_of(const std::vector<RowFace>& rows) {
    std::vector<uint64_t> out;
    for (const RowFace& r : rows) out.push_back(r.id);
    return out;
}

// Draws a wave across a row, or only a part of it, pressing harder in its middle.
void sweep(paint::Drawing& d, const paint::Brush& brush, uint32_t color, double high, double top, double k, double from = 0, double to = 1) {
    uint64_t at = 1'000'000'000;
    for (int i = 0; i <= 36; i++) {
        const double t = from + (to - from) * i / 36, press = 0.25 + 0.75 * std::sin(t * 3.1416);
        const paint::Touch touch{.x = (11 + t * 70) * k, .y = top + (TOOL_H / 2 - std::sin((t - 0.5) * 6.2832) * high * 1.6) * k, .pressure = float(press), .at_ns = at};
        if (i == 0) d.press(brush, color, 1, touch);
        else d.follow(touch);
        at += 8'000'000;
    }
    d.lift();
}

}  // namespace

double Samples::scale_for(double scale) { return std::clamp(scale, 0.5, 2.6); }

Samples Samples::make(double window_scale) {
    using paint::Brush;
    using paint::Tool;
    const double k = scale_for(window_scale);
    const int w = int(92 * k), h = int(TOOL_H * k);
    constexpr uint32_t LIGHT = 0xe4e4e4, BLUE = 0xe09f3f;  // the way the engine writes them
    constexpr double sizes[] = {6, 5, 9, 15, 5, 14};
    constexpr float opacities[] = {1, 1, 0.6f, 1, 1, 0.8f};
    Samples out{k, w, {}};
    paint::Drawing d;
    for (int i = 0; i < paint::TOOLS; i++) {
        // Each on a tile of its own, so that no two meet.
        const double top = i * 256.0;
        const Brush& fresh = paint::FRESH[size_t(i)];
        const Brush brush{.make = fresh.make, .size = float(sizes[i] * k), .opacity = opacities[i], .hard = fresh.hard, .flow = fresh.flow};
        const paint::Make& marker = paint::basic(Tool::Marker);
        // There has to be something to rub out, or two colors to mix.
        if (brush.make->does == paint::Does::Erase) sweep(d, {.make = marker, .size = float(15 * k), .opacity = 0.55f}, LIGHT, 0, top, k);
        if (brush.make->does == paint::Does::Blend) {
            sweep(d, {.make = marker, .size = float(9 * k)}, LIGHT, 2.5, top, k, 0, 0.45);
            sweep(d, {.make = marker, .size = float(9 * k)}, BLUE, 2.5, top, k, 0.55, 1);
        }
        sweep(d, brush, LIGHT, brush.make->does == paint::Does::Erase ? 1.8 : 2.5, top, k);
        std::vector<uint32_t> stroke;
        stroke.reserve(size_t(w * h));
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) stroke.push_back(d.pixel(x, int64_t(top) + y));
        out.strokes.push_back(std::move(stroke));
    }
    return out;
}

BarFace BarFace::of(const App& a) {
    return {.w = a.w, .scale = a.scale, .hover = on(a, Panel::Bar), .brush = a.brush(), .draws = a.draws, .rgb = a.color.rgb(),
            .percent = int(std::lround(a.camera.zoom * 100)), .degrees = int(std::lround(a.camera.turn * 180 / std::numbers::pi)),
            .flipped = a.camera.flipped, .upright = a.camera.is_upright(), .cutting = a.cutting,
            .can_undo = a.drawing.can_undo(), .can_redo = a.drawing.can_redo(),
            .brushes_open = a.frame(Panel::Brushes).has_value(), .colors_open = a.frame(Panel::Colors).has_value(),
            .layers_open = a.frame(Panel::Layers).has_value(), .refs_open = a.frame(Panel::Refs).has_value(),
            .name = a.name(), .unsaved = a.is_unsaved()};
}

std::string BarFace::label(What what) const {
    switch (what) {
        case What::Brush:
            // These do not take a brush.
            if (draws == Draws::Fill) return brush.make->does == paint::Does::Erase ? "Clear" : "Fill";
            return draws == Draws::Select ? "Select" : brush.make->name;
        case What::Color: return "Color";
        case What::Layers: return "Layers";
        case What::Refs: return "Refs";
        case What::Size: return std::to_string(int(brush.size)) + " px";
        case What::Opacity: return in_percent(brush.opacity);
        case What::Smooth: return "Smooth " + in_percent(brush.smooth);
        case What::Zoom: return degrees != 0 ? std::to_string(degrees) + "°" : std::to_string(percent) + "%";
        case What::Undo: return "Undo";
        case What::Redo: return "Redo";
        case What::New: return "New";
        case What::Open: return "Open";
        case What::Save: return "Save";
        case What::Export: return "Export";
        default: return "";
    }
}

Board BarFace::draw(const Font& font) const {
    Board b(w, BAR_H, scale, 0);
    b.shade(0, 0, w, BAR_H, BAR_TOP, BAR_LOW);
    b.rule(0, BAR_H - 1 / scale, w, {EDGE});
    for (const Part& p : bar_parts(w)) {
        const What what = p.spot.what;
        const double mid = middle(p.at), left = mid - 11, top = 6;
        const bool works = what == What::Undo ? can_undo : what == What::Redo ? can_redo : true;
        const bool down = what == What::Brush    ? brushes_open
                          : what == What::Color  ? colors_open
                          : what == What::Layers ? layers_open
                          : what == What::Refs   ? refs_open
                          : what == What::Zoom   ? !upright
                                                 : what == What::Export && cutting;
        const bool lit = works && hover == p.spot;
        if (!p.spot.slides() && (lit || down)) b.rect(p.at.x + 1, 3, p.at.w - 2, BAR_H - 7, 4, {WHITE, lit ? 0.14 : 0.07});
        const Ink ink{TEXT, works ? 1 : 0.35};
        auto icon = [&](const char* path, double width) { b.icon(path, left, top, 22, width, ink); };
        switch (what) {
            case What::Brush:
                if (draws != Draws::Free) icon(icon_of(draws), 1.8);
                else if (brush.make->does == paint::Does::Erase) icon(icons::ERASER, 1.7);
                else {
                    icon(icons::BRUSH, 2.4);
                    b.shape(icons::HAIRS, left, top, 22, ink);
                }
                break;
            case What::Color:
                b.rect(left, 8, 22, 18, 2, {rgb});
                b.frame(left, 8, 22, 18, 2, 1, {WHITE, 0.4});
                break;
            case What::Layers:
                icon(icons::LAYERS, 1.8);
                b.shape(icons::SHEET, left, top, 22, ink);
                break;
            case What::Refs: icon(icons::PIN, 1.7); break;
            case What::Size: draw_slider(b, p.at, 17, place_of_size(brush.size), lit); break;
            case What::Opacity: draw_slider(b, p.at, 17, double(brush.opacity), lit); break;
            case What::Smooth: draw_slider(b, p.at, 17, double(brush.smooth), lit); break;
            case What::Zoom: icon(flipped ? icons::MIRROR : icons::ZOOM, 1.8); break;
            case What::Undo: icon(icons::UNDO, 1.8); break;
            case What::Redo: icon(icons::REDO, 1.8); break;
            case What::New: icon(icons::NEW, 1.7); break;
            case What::Open: icon(icons::OPEN, 1.7); break;
            case What::Save: icon(icons::SAVE, 1.8); break;
            case What::Export: icon(icons::EXPORT, 1.7); break;
            default: break;
        }
        b.text_mid(font, label(what), mid, 40.5, 10.5, ink);
    }
    const Frame free = bar_middle(w);
    if (free.w > 120) b.text_mid(font, font.fit(unsaved ? name + " *" : name, 12, free.w - 24), middle(free), BAR_H / 2 + 4, 12, {SOFT});
    return b;
}

BrushesFace BrushesFace::of(const App& a) {
    const std::vector<std::string>& pins = a.library.pins();
    const size_t row = size_t(std::find(pins.begin(), pins.end(), a.in_hand) - pins.begin());
    return {a.scale, row, paint::has_flow(*a.brush().make), a.draws, a.brush().hard, a.brush().flow, on(a, Panel::Brushes)};
}

Board BrushesFace::draw(const Font& font, const Samples& samples) const {
    Board b = titled(BRUSHES_H, scale, "Brush", hover, font);
    const double line = 1 / scale, wide = PANEL_W - 2 * line;
    for (size_t i = 0; i < size_t(paint::TOOLS); i++) {
        const double y = TITLE_H + double(i) * TOOL_H;
        if (i == chosen) b.rect(line, y, wide, TOOL_H, 0, {CHOSEN});
        else {
            if (hover == Spot{What::Row, i}) b.rect(line, y, wide, TOOL_H, 0, {WHITE, 0.08});
            if (i > 0 && i != chosen + 1) b.rule(line, y, wide, {PANEL_LINE});
        }
        b.text(font, paint::basic(paint::Tool(i))->name, 14, y + 17, 12.5, {TEXT});
        b.stamp(samples.strokes[i], samples.w, PANEL_W - 98, y);
    }
    b.rule(line, BRUSHES_H - DRAWS_H - TIPS_H, wide, {EDGE});
    b.rule(line, BRUSHES_H - DRAWS_H, wide, {EDGE});
    for (const Part& p : brush_parts()) {
        if (p.spot.what == What::Hard || p.spot.what == What::Flow) {
            const bool hardness = p.spot.what == What::Hard;
            const bool works = hardness || flows;
            const float value = hardness ? hard : flow;
            draw_slider(b, p.at, p.at.y + 12, double(value), hover == p.spot, works);
            b.text_mid(font, (hardness ? "Hard " : "Flow ") + in_percent(value), middle(p.at), p.at.y + 29, 11.5, {TEXT, works ? 1 : 0.35});
        }
        if (p.spot.what != What::Draws) continue;
        const Draws d = Draws(p.spot.n);
        const Frame inside{p.at.x + 4, p.at.y + 3, p.at.w - 8, p.at.h - 6};
        if (d == draws) box(b, inside, 3, {CHOSEN});
        else if (hover == p.spot) box(b, inside, 3, {WHITE, 0.12});
        const double left = middle(p.at) - 9, top = p.at.y + p.at.h / 2 - 9;
        b.icon(icon_of(d), left, top, 18, 1.9, {TEXT});
        if (d == Draws::Fill) b.shape(icons::DROP, left, top, 18, {TEXT});
    }
    return b;
}

ColorsFace ColorsFace::of(const App& a) { return {a.scale, a.color, a.recent, on(a, Panel::Colors), a.brush().make->does == paint::Does::Erase, a.picking}; }

Board ColorsFace::draw(const Font& font) const {
    Board b = titled(COLORS_H, scale, "Color", hover, font);
    WHEEL.draw(b, color.h);
    draw_marker(b, WHEEL.place_of_hue(color.h));
    draw_marker(b, WHEEL.place_of(color));
    const uint32_t rgb = color.rgb();
    for (const Part& p : color_parts()) {
        const bool lit = hover == p.spot;
        const size_t i = p.spot.n;
        const double x = p.at.x + 4, y = p.at.y + 4;
        switch (p.spot.what) {
            case What::Eraser:
            case What::Dropper: {
                const bool rubs = p.spot.what == What::Eraser;
                if (rubs ? erasing : picking) box(b, p.at, 3, {CHOSEN});
                else if (lit) box(b, p.at, 3, {WHITE, 0.12});
                b.icon(rubs ? icons::ERASER : icons::DROPPER, x, y, 18, 1.9, {TEXT});
                if (!rubs) b.shape(icons::BULB, x, y, 18, {TEXT});
                break;
            }
            case What::Swatch: draw_cell(b, p.at, SWATCHES[i], lit, SWATCHES[i] == rgb); break;
            case What::Recent:
                if (i < recent.size()) draw_cell(b, p.at, recent[i], lit, recent[i] == rgb);
                else b.frame(p.at.x, p.at.y, p.at.w, p.at.h, 2, 1, {WHITE, 0.10});
                break;
            default: break;
        }
    }
    b.rule(7, 268, PANEL_W - 14, {WHITE, 0.12});
    return b;
}

LayersFace LayersFace::of(const App& a) {
    const auto& layers = a.drawing.layers();
    const paint::Layer& marked = a.drawing.layer();
    std::vector<RowFace> rows;
    for (uint64_t id : a.rows())
        for (size_t i = 0; i < layers.size(); i++)
            if (const paint::Layer& l = layers[i]; l.id == id) rows.push_back({id, l.name, l.shown, l.locked, id == marked.id, a.drawing.is_clipped(i)});
    return {.scale = a.scale, .hover = on(a, Panel::Layers), .rows = std::move(rows), .all = layers.size(), .above = a.first_row(),
            .opacity = marked.opacity, .locked = marked.locked, .clipped = marked.clipped, .can_clip = a.drawing.at() > 0 || marked.clipped,
            .multiplies = marked.mix == paint::Mix::Multiply, .can_merge = a.drawing.can_merge(),
            .naming = a.naming, .line = a.naming ? a.line : Line{}};
}

Board LayersFace::draw(const Font& font) const {
    Board b = titled(LIST_HEAD + double(rows.size()) * ROW_H + LAYERS_FOOT, scale, "Layers", hover, font);
    for (const Part& p : layer_parts(ids_of(rows), all == 1)) {
        const bool lit = hover == p.spot;
        switch (p.spot.what) {
            case What::NewLayer: b.icon(icons::PLUS, 7, 7, 14, 2.4, {lit ? WHITE : SOFT}); break;
            case What::Fade: draw_slider(b, p.at, p.at.y + p.at.h / 2, double(opacity), lit); break;
            case What::Lock:
                draw_button(b, p.at, locked, lit);
                draw_label(b, font, p.at, "Alpha lock");
                break;
            case What::Clip:
                draw_button(b, p.at, clipped, lit, can_clip);
                draw_label(b, font, p.at, "Clipping mask", can_clip);
                break;
            case What::Multiply:
                draw_button(b, p.at, multiplies, lit);
                draw_label(b, font, p.at, "Multiply");
                break;
            case What::Merge:
                draw_button(b, p.at, false, lit, can_merge);
                draw_label(b, font, p.at, "Merge down", can_merge);
                break;
            default: break;
        }
    }
    b.text_mid(font, in_percent(opacity), 172, TITLE_H + 19, 11.5, {TEXT});
    double y = LIST_HEAD;
    for (const RowFace& r : rows) {
        draw_row(b, r, y, hover, {What::Layer, What::Eye, What::Delete, all > 1}, naming == r.id ? &line : nullptr, font);
        y += ROW_H;
    }
    draw_bar_beside(b, all, above, rows.size());
    return b;
}

RefsFace RefsFace::of(const App& a) {
    std::vector<RowFace> rows;
    for (uint64_t id : a.ref_rows())
        if (const paint::Reference* r = a.drawing.reference(id)) rows.push_back({id, r->name, r->shown, false, a.selected_ref == id});
    const paint::Reference* chosen = a.selected_ref ? a.drawing.reference(*a.selected_ref) : nullptr;
    return {.scale = a.scale, .hover = on(a, Panel::Refs), .rows = std::move(rows), .all = a.drawing.references().size(), .above = a.first_ref_row(),
            .has_chosen = chosen != nullptr, .opacity = chosen ? chosen->opacity : 1, .behind = chosen && !chosen->above};
}

Board RefsFace::draw(const Font& font) const {
    Board b = titled(LIST_HEAD + (rows.empty() ? REFS_EMPTY_H : double(rows.size()) * ROW_H) + LIST_FOOT, scale, "References", hover, font);
    for (const Part& p : ref_parts(ids_of(rows))) {
        const bool lit = hover == p.spot;
        switch (p.spot.what) {
            case What::AddRef: b.icon(icons::PLUS, 7, 7, 14, 2.4, {lit ? WHITE : SOFT}); break;
            case What::RefFade: draw_slider(b, p.at, p.at.y + p.at.h / 2, double(opacity), lit, has_chosen); break;
            case What::PasteRef:
                draw_button(b, p.at, false, lit);
                draw_label(b, font, p.at, "Paste");
                break;
            case What::RefOrder:
                draw_button(b, p.at, has_chosen && behind, lit, has_chosen);
                draw_label(b, font, p.at, "Behind", has_chosen);
                break;
            default: break;
        }
    }
    b.text_mid(font, in_percent(opacity), 172, TITLE_H + 19, 11.5, {TEXT, has_chosen ? 1 : 0.35});
    if (rows.empty()) {
        const double line = 1 / scale;
        b.rule(line, LIST_HEAD, PANEL_W - 2 * line, {PANEL_LINE});
        b.text_mid(font, "Ctrl+V to paste an image", PANEL_W / 2, LIST_HEAD + 26, 11.5, {SOFT});
    }
    double y = LIST_HEAD;
    for (const RowFace& r : rows) {
        draw_row(b, r, y, hover, {What::Ref, What::RefEye, What::RefDelete, true}, nullptr, font);
        y += ROW_H;
    }
    draw_bar_beside(b, all, above, rows.size());
    return b;
}

QuestionFace QuestionFace::of(const App& a) { return {a.scale, !a.question || a.question->exports, a.name(), a.bare, on(a, Panel::Question)}; }

Board QuestionFace::draw(const Font& font) const {
    Board b = body(QUESTION_W, QUESTION_H, ROUND, scale);
    b.frame(0, 0, QUESTION_W, QUESTION_H, ROUND, 1, {EDGE});
    const std::string title = exports ? "What should be in the picture?" : "Save the changes to " + name + "?";
    b.text(font, font.fit(title, 15, QUESTION_W - 32), 16, 36, 15, {TEXT});
    if (!exports) b.text(font, "If you don't, what you have drawn since is lost.", 16, 62, 12.5, {SOFT});
    const char* const leaving[] = {"Save", "Don't save", "Cancel"};
    const char* const exporting[] = {"Everything", "Choose an area", "Cancel"};
    for (const Part& p : question_parts(exports)) {
        const bool lit = hover == p.spot;
        if (p.spot.what == What::Bare) {
            const double x = p.at.x + 4, y = p.at.y + 7;
            draw_button(b, {x, y, 16, 16}, bare, lit);
            if (bare) b.icon(icons::TICK, x + 1, y + 1, 14, 2.8, {TEXT});
            b.text(font, "Leave out the white paper", x + 25, y + 12.5, 12.5, {TEXT, lit ? 1 : 0.85});
            continue;
        }
        const size_t i = p.spot.n;
        box(b, p.at, 4, {i == 0 ? CHOSEN : 0x555555});
        if (lit) box(b, p.at, 4, {WHITE, 0.12});
        b.text_mid(font, exports ? exporting[i] : leaving[i], middle(p.at), p.at.y + 20.5, 12.5, {TEXT});
    }
    return b;
}

AreaFace AreaFace::of(const App& a) { return {a.scale, on(a, Panel::Area), a.outline, a.joins_now(), a.drawing.area() != nullptr}; }

Board AreaFace::draw(const Font& font) const {
    Board b = body(AREA_W, AREA_H, 6, scale);
    b.frame(0, 0, AREA_W, AREA_H, 6, 1, {EDGE});
    for (const double x : {123.0, 255.0}) b.rect(x, 9, 1 / scale, AREA_H - 18, 0, {WHITE, 0.18});
    for (const Part& p : area_parts()) {
        const bool lit = hover == p.spot;
        const Frame label{p.at.x, p.at.y + 4, p.at.w, p.at.h};
        switch (p.spot.what) {
            case What::Outline: {
                const Outline kind = Outline(p.spot.n);
                draw_button(b, p.at, kind == outline, lit);
                b.icon(kind == Outline::Freehand ? icons::LASSO : kind == Outline::Rectangle ? icons::RECTANGLE : icons::ELLIPSE, middle(p.at) - 9, p.at.y + 5, 18, 1.9, {TEXT});
                break;
            }
            case What::Add:
                draw_button(b, p.at, joins == paint::Joins::Add, lit);
                draw_label(b, font, label, "Add");
                break;
            case What::Take:
                draw_button(b, p.at, joins == paint::Joins::Take, lit);
                draw_label(b, font, label, "Remove");
                break;
            case What::Invert:
                draw_button(b, p.at, false, lit, has_area);
                draw_label(b, font, label, "Invert", has_area);
                break;
            case What::Drop:
                draw_button(b, p.at, false, lit, has_area);
                draw_label(b, font, label, "Clear", has_area);
                break;
            default: break;
        }
    }
    return b;
}

NoteFace NoteFace::of(const App& a) { return {a.scale, a.note}; }

Board NoteFace::draw(const Font& font) const {
    const double w = font.width(text, 13) + 32;
    Board b = body(w, NOTE_H, 6, scale);
    b.frame(0, 0, w, NOTE_H, 6, 1, {EDGE});
    b.text(font, text, 16, 21.5, 13, {TEXT});
    return b;
}

}  // namespace app

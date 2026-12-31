#include "app/studio_face.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "app/features.hpp"
#include "app/values.hpp"
#include "look/icons.hpp"

namespace app::studio_face {

using look::Board;
using look::Font;
using look::Ink;
using What = Studio::What;
using Panel = Studio::Panel;
namespace icons = look::icons;

namespace {

constexpr uint32_t SIDE_PANEL = 0x353535, WELL = 0x262626, PLAIN_BUTTON = 0x555555;
constexpr uint32_t OWN = 0xb0b0ff;  // marks what is not as in a new brush
constexpr double DIM = 0.4;         // is left of what does nothing right now

const paint::Recipe& plain() {
    static const paint::Recipe r;
    return r;
}

std::string in_percent(float part) { return std::to_string(std::lround(part * 100)) + "%"; }

// Files know the choices of a setting by the same words, but without the big letter.
std::string choice_of(const paint::Setting& s, size_t i) {
    std::string out = s.choices[i];
    if (!out.empty() && out[0] >= 'a' && out[0] <= 'z') out[0] = char(out[0] - 'a' + 'A');
    return out;
}

// What is lit, if that is one of these.
std::optional<Spot> lit_of(const Studio& s, const std::vector<Part>& parts) {
    const auto lit = s.lit();
    return lit && std::any_of(parts.begin(), parts.end(), [&](const Part& p) { return p.spot == *lit; }) ? lit : std::nullopt;
}

void draw_answer(Board& b, const Font& font, const Frame& at, const char* text, bool first, bool lit) {
    box(b, at, 4, {first ? CHOSEN : PLAIN_BUTTON});
    if (lit) box(b, at, 4, {WHITE, 0.12});
    b.text_mid(font, text, middle(at), at.y + at.h / 2 + 4.5, 12.5, {TEXT});
}

// Says that something is not as in a new brush.
void draw_dot(Board& b, double x, double y, double alpha = 1) { b.disc(x, y, 2.5, {OWN, alpha}); }

// Pictures

// How much a picture has at a place, from 0 to 1. The place is counted in texels, and between them it is mixed.
double mixed(const paint::Copies::Level& l, double x, double y) {
    const double fx = std::floor(x - 0.5), fy = std::floor(y - 0.5), tx = x - 0.5 - fx, ty = y - 0.5 - fy;
    const uint16_t* const p = l.first() + long(fy) * l.stride + long(fx);
    const double top = p[0] + (p[1] - p[0]) * tx, low = p[l.stride] + (p[l.stride + 1] - p[l.stride]) * tx;
    return (top + (low - top) * ty) / 32767;
}

uint32_t paint_of(double much) { return look::premultiplied({TEXT, std::clamp(much, 0.0, 1.0)}); }

// The copy of a picture that is the smallest one with so many texels across the side of a thumbnail.
const paint::Copies::Level& level_for(const paint::Copies& all, double across) {
    size_t i = 0;
    while (i + 1 < all.levels.size() && all.levels[i + 1].w >= across) i++;
    return all.levels[i];
}

// A tip as the brush stamps it, or as it is if the settings of a plain brush are given.
void draw_tip(Board& b, const Frame& at, const paint::Picture& tip, const paint::Recipe& how, double alpha) {
    const double x0 = middle(at), y0 = at.y + at.h / 2, r = std::min(at.w, at.h) / 2 - 4;
    const double angle = double(how.angle) * std::numbers::pi / 180, c = std::cos(angle), s = std::sin(angle), flat = double(how.roundness);
    const paint::Copies::Level* const l = tip ? &level_for(tip->tip(), 2 * r * b.scale) : nullptr;
    const double hard = double(how.hard);
    b.each(at.x, at.y, at.w, at.h, [&](double x, double y) -> uint32_t {
        // On the tip, from -1 to 1.
        const double dx = (x - x0) / r, dy = (y - y0) / r, u = dx * c + dy * s, v = (dy * c - dx * s) / flat;
        if (l) {
            if (std::abs(u) >= 1 || std::abs(v) >= 1) return 0;
            return paint_of(mixed(*l, (u + 1) / 2 * l->w, (v + 1) / 2 * l->h) * alpha);
        }
        const double soft = std::max(1 - hard, 1 / (r * b.scale));
        return paint_of((1 - std::sqrt(u * u + v * v)) / soft * alpha);
    });
}

// A piece of a grain, so that small marks can still be told apart.
void draw_grain(Board& b, const Frame& at, const paint::Picture& grain, double alpha) {
    const paint::Copies& all = grain->grain();
    const double shown = std::min(at.w * 3, double(all.levels[0].w));
    const paint::Copies::Level& l = level_for(all, all.levels[0].w / shown * at.w * b.scale);
    const double texels = shown * l.w / all.levels[0].w / at.w;
    b.each(at.x, at.y, at.w, at.h, [&](double x, double y) {
        return paint_of(mixed(l, std::fmod((x - at.x) * texels, l.w), std::fmod((y - at.y) * texels, l.h)) * alpha);
    });
}

void draw_picture(Board& b, const Frame& at, bool grain, const paint::Picture& p, const paint::Recipe& how, bool lit, bool chosen) {
    box(b, at, 3, {WELL});
    if (!grain) draw_tip(b, at, p, how, 1);
    else if (p) draw_grain(b, at, p, 1);
    else {
        const look::At line[] = {{at.x + at.w * 0.25, at.y + at.h * 0.75}, {at.x + at.w * 0.75, at.y + at.h * 0.25}};
        b.curve(line, 1.5, {SOFT});
    }
    if (chosen) b.frame(at.x, at.y, at.w, at.h, 3, 2 * b.scale, {OWN});
    else b.frame(at.x, at.y, at.w, at.h, 3, 1, {WHITE, lit ? 0.7 : 0.15});
}

}  // namespace

// The bar

Bar Bar::of(const Studio& s) {
    Bar f{.w = s.w, .scale = s.scale, .parts = s.parts(Panel::Bar), .lit = {}, .name = s.recipe().name, .line = {}, .changed = s.is_changed(),
          .can_undo = s.can_undo(), .can_redo = s.can_redo(), .can_reset = s.can_reset()};
    f.lit = lit_of(s, f.parts);
    if (s.typing && s.typing->spot.what == What::Title) f.line = s.typing->line;
    return f;
}

Board Bar::draw(const Font& font) const {
    Board b(w, BAR_H, scale, 0);
    b.shade(0, 0, w, BAR_H, BAR_TOP, BAR_LOW);
    b.rule(0, BAR_H - 1 / scale, w, {EDGE});
    for (const Part& p : parts) {
        const What what = p.spot.what;
        const bool on_it = lit == p.spot;
        if (what == What::Done || what == What::Cancel || what == What::Copy) {
            draw_answer(b, font, p.at, what == What::Done ? "Done" : what == What::Cancel ? "Cancel" : "Save as new", what == What::Done, on_it);
            continue;
        }
        if (what == What::Title) {
            if (line) {
                const Frame field{p.at.x, p.at.y + 3, p.at.w, 22};
                draw_line(b, *line, field, font);
                continue;
            }
            if (on_it) box(b, p.at, 4, {WHITE, 0.1});
            const std::string shown = font.fit(changed ? name + " *" : name, 13.5, p.at.w - 44);
            const double half = font.width(shown, 13.5) / 2, mid = middle(p.at);
            b.text(font, shown, mid - half, p.at.y + 18.5, 13.5, {TEXT});
            b.icon(icons::PENCIL, mid + half + 7, p.at.y + 7.5, 13, 2, {TEXT, on_it ? 1 : 0.5});
            continue;
        }
        const bool works = what == What::Undo ? can_undo : what == What::Redo ? can_redo : can_reset;
        if (works && on_it) b.rect(p.at.x + 1, 3, p.at.w - 2, BAR_H - 7, 4, {WHITE, 0.14});
        const Ink ink{TEXT, works ? 1 : 0.35};
        b.icon(what == What::Undo ? icons::UNDO : what == What::Redo ? icons::REDO : icons::RESET, middle(p.at) - 11, 6, 22, 1.8, ink);
        b.text_mid(font, what == What::Undo ? "Undo" : what == What::Redo ? "Redo" : "Reset", middle(p.at), 40.5, 10.5, ink);
    }
    return b;
}

// The sections

Sections Sections::of(const Studio& s) {
    const Frame at = s.frame(Panel::Sections);
    Sections f{.w = at.w, .h = at.h, .scale = s.scale, .parts = s.parts(Panel::Sections), .lit = {}, .chosen = s.section, .second = s.second,
               .differ = {}, .count = {}};
    f.lit = lit_of(s, f.parts);
    for (int i = 0; i < paint::SECTIONS; i++) f.differ.push_back(s.differs(paint::Section(i))), f.count.push_back(s.counts(paint::Section(i)));
    return f;
}

Board Sections::draw(const Font& font) const {
    Board b(w, h, scale, 0);
    b.rect(0, 0, w, h, 0, {SIDE_PANEL});
    const double line = 1 / scale;
    for (const Part& p : parts) {
        const Frame& at = p.at;
        const bool on_it = lit == p.spot;
        if (p.spot.what == What::Which) {
            const Frame half{at.x + (p.spot.n == 1 ? 1 : 0), at.y, at.w - 1, at.h};
            draw_button(b, half, second == (p.spot.n == 1), on_it);
            draw_label(b, font, {at.x, at.y + 2.5, at.w, at.h}, p.spot.n == 0 ? "Brush 1" : "Brush 2");
            continue;
        }
        const size_t i = p.spot.n;
        const double mid = at.y + at.h / 2, alpha = count[i] ? 1 : 0.35;
        if (chosen == paint::Section(i)) box(b, at, 0, {CHOSEN});
        else if (on_it && count[i]) box(b, at, 0, {WHITE, 0.08});
        b.text(font, font.fit(paint::name_of(paint::Section(i)), 12.5, at.w - 38), 16, mid + 4.5, 12.5, {TEXT, alpha});
        if (differ[i]) draw_dot(b, at.w - 13, mid, alpha);
    }
    b.rect(w - line, 0, line, h, 0, {EDGE});
    return b;
}

// The settings

namespace {

// All settings in the middle are drawn with these.
struct Column {
    Board& b;
    const Font& font;
    const Settings& face;

    bool on(const Spot& s) const { return face.lit == s; }
    void draw(const Part& p) const;
    void button(const Part& p, const std::string& text, bool down = false, bool works = true) const;
    void name(const Part& p) const;
    void slider(const Part& p) const;
    void number(const Part& p) const;
    void pill(const Part& p) const;
    void list(const Part& p) const;
    void choice(const Part& p) const;
    void picture(const Part& p) const;
    void thumbnail(const Part& p) const;
    void square(const Part& p) const;
    void second(const Part& p) const;
};

struct State {
    float value;
    bool works, changed;
};
State state_of(const paint::Recipe& r, const paint::Setting& s) { return {s.get(r), s.idle(r) == nullptr, s.get(r) != s.get(plain())}; }

void Column::button(const Part& p, const std::string& text, bool down, bool works) const {
    draw_button(b, p.at, down, on(p.spot), works);
    b.text_mid(font, font.fit(text, 11.5, p.at.w - 8), middle(p.at), p.at.y + p.at.h / 2 + 4, 11.5, {TEXT, works ? 1 : DIM});
}

// The whole row of a setting, below what else is on it.
void Column::name(const Part& p) const {
    const paint::Setting& s = paint::settings()[p.spot.n];
    const State is = state_of(face.recipe, s);
    if (face.lit && face.lit->is_setting() && face.lit->n == p.spot.n) box(b, p.at, 0, {WHITE, 0.045});
    const bool slides = s.unit != paint::Unit::Switch && s.unit != paint::Unit::Choice;
    const double y = p.at.y + (slides ? 17 : 21.5);
    if (is.changed) draw_dot(b, 7.5, y - 4, is.works ? 1 : DIM);
    b.text(font, s.name, 16, y, 12.5, {TEXT, is.works ? 1 : DIM});
}

// It is filled from where the setting does nothing, and a mark shows where a new brush has it.
void Column::slider(const Part& p) const {
    const paint::Setting& s = paint::settings()[p.spot.n];
    const State is = state_of(face.recipe, s);
    const double x = p.at.x + SLIDER_PAD, w = p.at.w - 2 * SLIDER_PAD, y = p.at.y + 10, alpha = is.works ? 1 : DIM;
    const double t = paint::place_of(s, is.value), from = s.least < 0 ? paint::place_of(s, 0) : 0;
    b.rect(x, y - 1, w, 2, 1, {0x202020, 0.8});
    b.rect(x + w * std::min(t, from), y - 1, w * std::abs(t - from), 2, 1, {is.changed ? OWN : TEXT, alpha});
    if (is.changed) b.rect(x + w * paint::place_of(s, s.get(plain())) - 0.75, y - 4, 1.5, 8, 0.5, {SOFT, alpha});
    if (on(p.spot)) b.disc(x + w * t, y, 9, {WHITE, 0.15});
    b.disc(x + w * t, y, 5.5, {TEXT, 1});
    if (!is.works) b.disc(x + w * t, y, 5.5, {PANEL, 1 - DIM});
}

void Column::number(const Part& p) const {
    if (face.typing && face.typing->spot == p.spot) return draw_line(b, face.typing->line, {p.at.x, p.at.y - 1, p.at.w, 22}, font);
    const paint::Setting& s = paint::settings()[p.spot.n];
    const State is = state_of(face.recipe, s);
    if (on(p.spot)) {
        box(b, p.at, 2, {WELL});
        b.frame(p.at.x, p.at.y, p.at.w, p.at.h, 2, 1, {WHITE, 0.3});
    }
    const std::string text = written(s, is.value);
    b.text(font, text, p.at.x + p.at.w - 4 - font.width(text, 12), p.at.y + 14, 12, {is.changed ? OWN : TEXT, is.works ? 1 : DIM});
}

void Column::pill(const Part& p) const {
    name(p);
    const State is = state_of(face.recipe, paint::settings()[p.spot.n]);
    const Frame at{p.at.x + p.at.w - 16 - 30, p.at.y + 9, 30, 16};
    const double alpha = is.works ? 1 : DIM;
    const bool down = is.value != 0;
    box(b, at, 8, {down ? 0x5a5ad8 : WELL, alpha});
    b.frame(at.x, at.y, at.w, at.h, 8, 1, {WHITE, (on(p.spot) ? 0.55 : 0.25) * alpha});
    b.disc(at.x + (down ? 22 : 8), at.y + 8, 5.5, {TEXT, alpha});
}

void Column::list(const Part& p) const {
    const Frame& at = p.at;
    const paint::Setting& s = paint::settings()[p.spot.n];
    const State is = state_of(face.recipe, s);
    const Ink ink{is.changed ? OWN : TEXT, is.works ? 1 : DIM};
    draw_button(b, at, false, on(p.spot), is.works);
    b.text(font, font.fit(choice_of(s, size_t(is.value)), 11.5, at.w - 34), at.x + 10, at.y + 17, 11.5, ink);
    b.icon(face.open == p.spot ? icons::FOLD : icons::UNFOLD, at.x + at.w - 22, at.y + 6, 14, 2.2, {TEXT, is.works ? 0.8 : DIM});
}

void Column::choice(const Part& p) const {
    const paint::Setting& s = paint::settings()[p.spot.n];
    const State is = state_of(face.recipe, s);
    const bool chosen = size_t(is.value) == p.spot.choice;
    button(p, choice_of(s, p.spot.choice), chosen && is.works, is.works);
    if (chosen && !is.works) box(b, p.at, 3, {CHOSEN, DIM});
}

// The tip or the grain that the brush has.
void Column::picture(const Part& p) const {
    const Frame& at = p.at;
    const bool grain = p.spot.n == 1, lit = on(p.spot);
    const paint::Picture& now = grain ? face.recipe.grain : face.recipe.tip;
    if (lit) box(b, at, 0, {WHITE, 0.045});
    draw_picture(b, {16, at.y + 8, 64, 64}, grain, now, face.recipe, lit, false);
    const double x = 94, y = at.y + 36;
    if (now) draw_dot(b, 7.5, y - 4);
    b.text(font, font.fit(now ? now->name() : grain ? "No grain" : "Round", 12.5, at.w - x - 44), x, y, 12.5, {now ? OWN : TEXT});
    b.text(font, grain ? "Choose a grain" : "Choose a tip", x, y + 17, 11, {SOFT});
    b.icon(face.open == p.spot ? icons::FOLD : icons::UNFOLD, at.w - 34, at.y + 31, 18, 2, {TEXT, lit ? 1 : 0.7});
}

// One of those to choose from.
void Column::thumbnail(const Part& p) const {
    const bool grain = face.open && face.open->n == 1, none = p.spot.what == What::Source && p.spot.n == 0;
    size_t before = 0;  // pictures that belong to the parts before this one
    for (const Part& q : face.parts) {
        if (q.spot == p.spot) break;
        before += q.spot.what == What::Source || q.spot.what == What::Found;
    }
    const paint::Picture& pic = face.pictures[before];
    // One that is not made yet leaves its place empty.
    if (!pic && !none) return box(b, p.at, 3, {WELL});
    draw_picture(b, p.at, grain, pic, plain(), on(p.spot), pic == (grain ? face.recipe.grain : face.recipe.tip));
}

// The line for the pressure, over the straight one.
void Column::square(const Part& p) const {
    const Frame& at = p.at;
    b.text(font, "Pressure curve", at.x, at.y - 9, 12.5, {TEXT});
    const bool changed = !(face.recipe.pressure == paint::Bend());
    if (changed) draw_dot(b, 7.5, at.y - 13);
    box(b, at, 3, {WELL});
    for (int i = 1; i < 4; i++) {
        b.rect(at.x + at.w * i / 4, at.y, 1 / b.scale, at.h, 0, {WHITE, 0.07});
        b.rule(at.x, at.y + at.h * i / 4, at.w, {WHITE, 0.07});
    }
    const look::At straight[] = {{at.x, at.y + at.h}, {at.x + at.w, at.y}};
    b.curve(straight, 1, {WHITE, 0.2});
    std::vector<look::At> line;
    for (int i = 0; i <= 100; i++) line.push_back({at.x + at.w * i / 100, at.y + at.h * double(1 - face.recipe.pressure.at(float(i) / 100))});
    b.curve(line, 2, {changed ? OWN : TEXT});
    b.frame(at.x, at.y, at.w, at.h, 3, 1, {WHITE, on(p.spot) ? 0.45 : 0.2});
    b.text(font, "Light", at.x, at.y + at.h + 18, 10.5, {SOFT});
    b.text(font, "Firm", at.x + at.w - font.width("Firm", 10.5), at.y + at.h + 18, 10.5, {SOFT});
}

// The second brush, as something to click.
void Column::second(const Part& p) const {
    const Frame& at = p.at;
    const paint::Recipe& r = *face.recipe.second;
    if (on(p.spot)) box(b, at, 0, {WHITE, 0.045});
    draw_picture(b, {16, at.y + 8, 64, 64}, false, r.tip, r, on(p.spot), false);
    const double room = at.w - 94 - (at.w >= 300 ? 110 : 16), y = at.y + 36;
    draw_dot(b, 7.5, y - 4);
    b.text(font, font.fit(r.name, 12.5, room), 94, y, 12.5, {OWN});
    b.text(font, font.fit("Change its settings", 11, room), 94, y + 17, 11, {SOFT});
}

void Column::draw(const Part& p) const {
    const Frame& at = p.at;
    switch (p.spot.what) {
        case What::Heading:
            if (at.h > 30) b.rule(16, at.y + 7, at.w - 32, {WHITE, 0.1});
            b.text(font, paint::settings()[p.spot.n].group, 16, at.y + at.h - 9, 11, {SOFT});
            break;
        case What::Name: name(p); break;
        case What::Slider: slider(p); break;
        case What::Number: number(p); break;
        case What::Switch: pill(p); break;
        case What::List: list(p); break;
        case What::Choice: choice(p); break;
        case What::Picture: picture(p); break;
        case What::Source:
        case What::Found: thumbnail(p); break;
        case What::FromFile: button(p, "From a file"); break;
        case What::FromCanvas: button(p, "From the canvas"); break;
        case What::Square: square(p); break;
        case What::Knot:
            if (on(p.spot)) b.disc(middle(at), at.y + at.h / 2, 9, {WHITE, 0.2});
            b.disc(middle(at), at.y + at.h / 2, 5.5, {TEXT});
            break;
        case What::Straight: button(p, "Straight", false, !(face.recipe.pressure == paint::Bend())); break;
        case What::AddSecond: button(p, "Add a second brush"); break;
        case What::Other: button(p, face.others[p.spot.n]); break;
        case What::ToSecond: second(p); break;
        case What::DropSecond: button(p, "Take it out"); break;
        default: break;
    }
}

}  // namespace

Settings Settings::of(const Studio& s) {
    const Frame at = s.frame(Panel::Settings);
    Settings f{.w = at.w, .h = at.h, .scale = s.scale, .scroll = s.scroll(), .all_h = s.settings_h(), .parts = s.parts(Panel::Settings), .lit = {},
               .open = s.open, .typing = {}, .recipe = s.shown(), .pictures = {}, .others = {}};
    f.lit = lit_of(s, f.parts);
    if (s.typing && s.typing->spot.what == What::Number) f.typing = s.typing;
    for (const Part& p : f.parts) {
        if (p.spot.what == What::Source) f.pictures.push_back(s.source(p.spot.n, s.wants_grain()));
        if (p.spot.what == What::Found) f.pictures.push_back(s.found(s.wants_grain())[p.spot.n]);
        if (p.spot.what == What::Other) f.others.push_back(p.spot.n == 0 ? "New round brush" : s.others()[p.spot.n - 1]->name);
    }
    return f;
}

Board Settings::draw(const Font& font) const {
    Board b(w, h, scale, 0);
    b.rect(0, 0, w, h, 0, {PANEL});
    const Column column{b, font, *this};
    // What is smaller comes first among the parts, so it is drawn last.
    for (size_t i = parts.size(); i-- > 0;) {
        Part p = parts[i];
        p.at.y -= scroll;
        // A picture of the line for the pressure has something above and below it.
        if (p.at.y < h + 20 && p.at.y + p.at.h > -20) column.draw(p);
    }
    if (all_h > h) b.rect(w - 5, scroll / all_h * h + 2, 3, h / all_h * h - 4, 1.5, {WHITE, 0.3});
    const double line = 1 / scale;
    b.rect(w - line, 0, line, h, 0, {EDGE});
    return b;
}

// The words

Words Words::of(const Studio& s) {
    const Frame at = s.frame(Panel::Words);
    const char* const idle = s.idle();
    return {at.w, at.h, s.scale, s.words(), idle ? idle : ""};
}

Board Words::draw(const Font& font) const {
    Board b(w, h, scale, 0);
    b.rect(0, 0, w, h, 0, {SIDE_PANEL});
    b.rule(0, 0, w, {EDGE});
    b.rect(w - 1 / scale, 0, 1 / scale, h, 0, {EDGE});
    constexpr double SIZE = 11.5, LINE = 15.5, EDGE_W = 16;
    const double blank = font.width(" ", SIZE);
    double y = 19;
    // Word by word, which is also much quicker than a whole line at once.
    auto write = [&](std::string_view text, Ink ink) {
        double x = EDGE_W;
        while (!text.empty()) {
            const std::string_view word = text.substr(0, text.find(' '));
            const double wide = font.width(word, SIZE);
            if (x > EDGE_W && x + wide > w - EDGE_W) x = EDGE_W, y += LINE;
            b.text(font, word, x, y, SIZE, ink);
            x += wide + blank;
            text.remove_prefix(std::min(word.size() + 1, text.size()));
        }
        y += LINE;
    };
    if (!idle.empty()) write("Does nothing now. " + idle + ".", {TEXT});
    write(words, {idle.empty() ? TEXT : SOFT, 0.9});
    return b;
}

// Below the pad

Foot Foot::of(const Studio& s) {
    const paint::Brush brush = s.brush();
    const paint::Recipe& r = s.recipe();
    const double range = double(r.most_opacity - r.least_opacity);
    Foot f{.w = s.frame(Panel::Foot).w, .scale = s.scale, .parts = s.parts(Panel::Foot), .lit = {}, .size = brush.size, .opacity = brush.opacity,
           .pressure = s.pad.look().pressure, .size_place = place_on(r, brush.size),
           .opacity_place = range > 0 ? double(brush.opacity - r.least_opacity) / range : 1, .pen = s.is_pen()};
    f.lit = lit_of(s, f.parts);
    return f;
}

Board Foot::draw(const Font& font) const {
    Board b(w, BAR_H, scale, 0);
    b.shade(0, 0, w, BAR_H, BAR_TOP, BAR_LOW);
    b.rule(0, 0, w, {EDGE});
    for (const Part& p : parts) {
        const bool on_it = lit == p.spot;
        const double mid = middle(p.at);
        auto slider = [&](double t, const std::string& label, bool works = true) {
            draw_slider(b, p.at, 17, std::clamp(t, 0.0, 1.0), on_it, works);
            b.text_mid(font, label, mid, 40.5, 10.5, {TEXT, works ? 1 : 0.35});
        };
        auto button = [&](const char* icon, const char* label) {
            if (on_it) b.rect(p.at.x + 1, 4, p.at.w - 2, BAR_H - 7, 4, {WHITE, 0.14});
            b.icon(icon, mid - 11, 6, 22, 1.7, {TEXT});
            b.text_mid(font, label, mid, 40.5, 10.5, {TEXT});
        };
        switch (p.spot.what) {
            case What::Size: slider(size_place, "Size " + std::to_string(std::lround(size)) + " px"); break;
            case What::Opacity: slider(opacity_place, "Opacity " + in_percent(opacity)); break;
            case What::Pressure: slider(double(pressure), "Pressure " + in_percent(pressure), !pen); break;
            case What::Clear: button(icons::NEW, "Clear"); break;
            case What::Examples: button(icons::FREEHAND, "Examples"); break;
            case What::Paper:
                button(icons::PAPER, "Paper");
                b.shape(icons::HALF, mid - 11, 6, 22, {TEXT});
                break;
            default: break;
        }
    }
    return b;
}

// The question

Question Question::of(const Studio& s) {
    Question f{.scale = s.scale, .parts = s.parts(Panel::Question), .lit = {}, .name = s.recipe().name, .is_new = s.is_new()};
    f.lit = lit_of(s, f.parts);
    return f;
}

Board Question::draw(const Font& font) const {
    Board b = body(QUESTION_W, QUESTION_H, ROUND, scale);
    b.frame(0, 0, QUESTION_W, QUESTION_H, ROUND, 1, {EDGE});
    b.text(font, font.fit(is_new ? "Save the new brush?" : "Save the changes to " + name + "?", 15, QUESTION_W - 32), 16, 36, 15, {TEXT});
    b.text(font, is_new ? "If you don't, it is lost." : "If you don't, they are lost.", 16, 62, 12.5, {SOFT});
    const char* const answers[] = {"Save", "Don't save", "Cancel"};
    for (const Part& p : parts) draw_answer(b, font, p.at, answers[p.spot.n], p.spot.n == 0, lit == p.spot);
    return b;
}

}  // namespace app::studio_face

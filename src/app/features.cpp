#include "app/features.hpp"

#include "app/app.hpp"
#include "look/icons.hpp"

namespace app {

using look::Board;
using look::Font;
using look::Ink;
namespace icons = look::icons;

void box(Board& b, const Frame& f, double r, Ink ink) { b.rect(f.x, f.y, f.w, f.h, r, ink); }

Board body(double w, double h, double r, double scale) {
    Board b(w, h, scale, AROUND);
    b.shadow(0, 1, w, h, r, AROUND - 1, 0.42);
    b.rect(0, 0, w, h, r, {PANEL});
    return b;
}

Board titled(double h, double scale, const char* title, const std::optional<Spot>& hover, const Font& font, double w) {
    Board b = body(w, h, ROUND, scale);
    const double line = 1 / scale;
    b.shade(line, line, w - 2 * line, TITLE_H - line, BAR_TOP, BAR_LOW);
    b.rule(0, TITLE_H - line, w, {EDGE});
    b.text_mid(font, title, w / 2, 18.5, 12, {TEXT});
    b.icon(icons::CROSS, w - 21, 7, 14, 2.4, {hover && hover->what == What::Close ? WHITE : SOFT});
    b.frame(0, 0, w, h, ROUND, 1, {EDGE});
    return b;
}

void draw_slider(Board& b, const Frame& at, double y, double t, bool lit, bool works) {
    const double x = at.x + SLIDER_PAD, w = at.w - 2 * SLIDER_PAD, alpha = works ? 1 : 0.35;
    b.rect(x, y - 1, w, 2, 1, {0x202020, 0.8});
    b.rect(x, y - 1, w * t, 2, 1, {TEXT, alpha});
    if (works && lit) b.disc(x + w * t, y, 9, {WHITE, 0.15});
    b.disc(x + w * t, y, 5.5, {TEXT, alpha});
}

void draw_button(Board& b, const Frame& at, bool on, bool lit, bool works) {
    box(b, at, 3, on ? Ink{CHOSEN} : Ink{WHITE, !works ? 0.04 : lit ? 0.22 : 0.12});
}

void draw_label(Board& b, const Font& font, const Frame& at, const char* text, bool works) {
    b.text_mid(font, text, middle(at), at.y + 15, 11.5, {TEXT, works ? 1 : 0.35});
}

void draw_line(Board& b, const Line& l, const Frame& at, const Font& font, double left, double right) {
    constexpr double size = 12.5;
    const double room = at.w - 8 - left - right, x = at.x + 4 + left;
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

std::optional<Spot> on(const App& a, Panel p) { return a.hover && a.hover->panel() == p ? a.hover : std::nullopt; }

}  // namespace app

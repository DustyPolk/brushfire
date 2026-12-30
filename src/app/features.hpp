// What the faces of the panels have in common: their colors, and what is drawn on more than one of them.
#pragma once

#include <optional>

#include "app/line.hpp"
#include "app/panels.hpp"
#include "look/board.hpp"

namespace app {

class App;

constexpr double AROUND = 12;  // units around a panel that its shadow takes up
constexpr uint32_t PANEL = 0x3d3d3d, PANEL_LINE = 0x333333, BAR_TOP = 0x595959, BAR_LOW = 0x474747, EDGE = 0x282828;
constexpr uint32_t TEXT = 0xececec, SOFT = 0xa8a8a8, CHOSEN = 0x363691, WHITE = 0xffffff, BLACK = 0;
constexpr double ROUND = 3;

void box(look::Board& b, const Frame& f, double r, look::Ink ink);
inline double middle(const Frame& f) { return f.x + f.w / 2; }

// The body of a panel or of a note, with its shadow.
look::Board body(double w, double h, double r, double scale);
// The same with a title, and a cross to close it with. Without a title there is room for something else.
look::Board titled(double h, double scale, const char* title, const std::optional<Spot>& hover, const look::Font& font, double w = PANEL_W);

// A slider in a part of a panel, at some height.
void draw_slider(look::Board& b, const Frame& at, double y, double t, bool lit, bool works = true);
// A button at the foot of a panel. One that stays down while something is on has the chosen color then.
void draw_button(look::Board& b, const Frame& at, bool on, bool lit, bool works = true);
void draw_label(look::Board& b, const look::Font& font, const Frame& at, const char* text, bool works = true);
// A line of text that is being typed, in a box. So many units at both ends of the box are for something else.
void draw_line(look::Board& b, const Line& l, const Frame& at, const look::Font& font, double left = 0, double right = 0);

// What the pointer is on, if that is a part of this panel.
std::optional<Spot> on(const App& a, Panel p);

}  // namespace app

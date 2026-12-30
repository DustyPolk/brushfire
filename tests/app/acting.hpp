// A hand for the tests: it presses, drags and types.
#pragma once

#include "app/app.hpp"
#include "doctest.h"

namespace app {

constexpr Panel MOVABLE[] = {Panel::Brushes, Panel::Colors, Panel::Layers};
constexpr uint32_t KEY_CTRL = 0x400000e0, KEY_SHIFT = 0x400000e1, KEY_ALT = 0x400000e2;

inline App small() { return App(1280, 800, 1); }

inline Hand hand(double x, double y, uint64_t ms) { return {.x = x, .y = y, .at_ns = 1'000'000'000 + ms * 1'000'000}; }

inline void click(App& a, double x, double y) {
    a.press(Button::Left, hand(x, y, 0));
    a.release(Button::Left, hand(x, y, 50));
}

// Presses at one place, and lets go at another.
inline void drag(App& a, Button button, double x0, double y0, double x1, double y1) {
    a.press(button, hand(x0, y0, 0));
    for (uint64_t i = 1; i <= 10; i++) {
        const double t = double(i) / 10;
        a.follow(hand(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, i * 8));
        a.tick(1'000'000'000 + i * 8'000'000);
    }
    a.release(button, hand(x1, y1, 90));
}
inline void drag(App& a, double x0, double y0, double x1, double y1) { drag(a, Button::Left, x0, y0, x1, y1); }

// The middle of a thing on a panel.
inline paint::Point middle_of(const App& a, Panel p, Spot s) {
    const Frame f = a.frame(p).value_or(Frame{});
    for (const Part& part : a.parts(p))
        if (part.spot == s) return {f.x + part.at.x + part.at.w / 2, f.y + part.at.y + part.at.h / 2};
    return {-1, -1};
}

inline void click_on(App& a, Panel p, Spot s) {
    const paint::Point at = middle_of(a, p, s);
    click(a, at.x, at.y);
}

inline void plain(App& a, uint32_t key) {
    a.key(key, {}, false);
    a.key_up(key, {});
}
inline void with_ctrl(App& a, uint32_t key) { a.key(key, {.ctrl = true}, false); }

inline bool says(const App& a, const char* words) { return a.note.find(words) != std::string::npos; }
inline bool is_clean(const App& a) { return a.drawing.layer().sheet.count() == 0; }
inline uint32_t alpha_at(const App& a, int64_t x, int64_t y) { return a.drawing.layer().sheet.pixel(x, y) >> 24; }
inline bool paints_at(const App& a, int64_t x, int64_t y) { return alpha_at(a, x, y) != 0; }
inline uint64_t state(const App& a) { return a.drawing.history().state(); }
// The six brushes that everybody begins with, by their ids in the library.
inline std::string id_of(paint::Tool t) { return paint::shipped_brushes()[size_t(t)].id; }
inline paint::Brush& set(App& a, paint::Tool t) { return *a.library.sliders(id_of(t)); }
inline void take(App& a, paint::Tool t) { a.take(id_of(t)); }

// Where a handle is. Fails the test if there is no such handle.
inline paint::Point handle(const App& a, paint::Grip grip) {
    for (const paint::Handle& h : a.handles())
        if (h.grip == grip) return h.at;
    FAIL("no such handle");
    return {};
}

}  // namespace app

#include "paint/camera.hpp"

#include <algorithm>

#include "paint/numbers.hpp"

namespace paint {

// The canvas goes on for this many places each way. Farther out, they could not be told apart to a thousandth.
constexpr double REACH = 1.0e10;

Point Camera::way(double dx, double dy) const {
    Point v = rotate({dx, dy}, -turn);
    return {(flipped ? -v.x : v.x) / zoom, v.y / zoom};
}

Point Camera::to_canvas(double wx, double wy) const { return plus({x, y}, way(wx, wy)); }

Point Camera::to_window(double px, double py) const {
    return times(rotate({flipped ? x - px : px - x, py - y}, turn), zoom);
}

void Camera::put(double wx, double wy, double px, double py) {
    Point v = way(wx, wy);
    x = clamp(px - v.x, -REACH, REACH);
    y = clamp(py - v.y, -REACH, REACH);
}

void Camera::pan(double dx, double dy) { put(dx, dy, x, y); }

void Camera::zoom_to(double wx, double wy, double z) {
    Point p = to_canvas(wx, wy);
    zoom = clamp(z, MIN_ZOOM, MAX_ZOOM);
    put(wx, wy, p.x, p.y);
}

void Camera::turn_to(double wx, double wy, double t) {
    Point p = to_canvas(wx, wy);
    const double full = 2 * std::numbers::pi;
    turn = t - std::round(t / full) * full;
    put(wx, wy, p.x, p.y);
}

void Camera::turn_on(double wx, double wy, double steps) { turn_to(wx, wy, in_steps(turn + steps * STEP)); }

void Camera::flip(double wx, double wy) {
    Point p = to_canvas(wx, wy);
    flipped = !flipped;
    turn = -turn;
    put(wx, wy, p.x, p.y);
}

Camera Camera::upright(double w, double h) const {
    if (is_upright()) return *this;
    Point p = to_canvas(w / 2, h / 2);
    Camera out = *this;
    out.turn = 0;
    out.flipped = false;
    out.put(w / 2, h / 2, p.x, p.y);
    return out;
}

Camera Camera::fit_of(Area a, double w, double h) {
    double aw = double(a.x1 - a.x0), ah = double(a.y1 - a.y0);
    if (aw <= 0 || ah <= 0 || w <= 0 || h <= 0) return {};
    Camera c;
    // A little air around it.
    c.zoom = clamp(std::min(std::min(w * 0.9 / aw, h * 0.9 / ah), 1.0), MIN_ZOOM, MAX_ZOOM);
    c.x = double(a.x0) + aw / 2 - w / 2 / c.zoom;
    c.y = double(a.y0) + ah / 2 - h / 2 / c.zoom;
    return c;
}

int Camera::level() const {
    int level = 0;
    for (double z = zoom; z <= 0.5 && level < LEVELS - 1; level++) z *= 2;
    return level;
}

}  // namespace paint

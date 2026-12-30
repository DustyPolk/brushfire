#include "app/mesh.hpp"

#include <algorithm>
#include <cmath>

namespace app {

using paint::Point;

namespace {

// Places across a line, and how much of it shows there.
constexpr double EDGES[] = {-1, -0.25, 0.25, 1};
constexpr float SHARE[] = {0, 1, 1, 0};
constexpr double ROUND = 6.283185307;

SDL_Vertex corner(double x, double y, float light, float alpha) { return {{float(x), float(y)}, {light, light, light, alpha}, {0, 0}}; }

}  // namespace

void Mesh::quad(SDL_Vertex a, SDL_Vertex b, SDL_Vertex c, SDL_Vertex d) { corners.insert(corners.end(), {a, b, c, a, c, d}); }

void Mesh::line(Point from, Point to, double off, float light, float alpha) {
    const double wide = paint::length(paint::minus(to, from));
    if (wide < 1) return;
    // A pixel to its side.
    const double sx = (from.y - to.y) / wide, sy = (to.x - from.x) / wide;
    for (int k = 0; k < 3; k++) {
        const double q = off + EDGES[k], p = off + EDGES[k + 1];
        const float aq = alpha * SHARE[k], ap = alpha * SHARE[k + 1];
        quad(corner(from.x + sx * q, from.y + sy * q, light, aq), corner(to.x + sx * q, to.y + sy * q, light, aq),
             corner(to.x + sx * p, to.y + sy * p, light, ap), corner(from.x + sx * p, from.y + sy * p, light, ap));
    }
}

void Mesh::double_line(Point from, Point to, float alpha) {
    line(from, to, 1, 1, alpha);
    line(from, to, 0, 0, alpha);
}

void Mesh::disc(Point mid, double r, float light) {
    constexpr int STEPS = 32;
    for (int i = 0; i < STEPS; i++) {
        corners.push_back(corner(mid.x, mid.y, light, 1));
        for (int k : {i, i + 1}) {
            const double a = double(k) / STEPS * ROUND;
            corners.push_back(corner(mid.x + std::cos(a) * r, mid.y + std::sin(a) * r, light, 1));
        }
    }
}

void Mesh::ring(Point mid, double r, float light, float alpha) {
    const int steps = int(std::clamp(r * 1.6, 24.0, 360.0));
    for (int i = 0; i < steps; i++) {
        const double a0 = double(i) / steps * ROUND, a1 = double(i + 1) / steps * ROUND;
        const double c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
        for (int k = 0; k < 3; k++) {
            const double q = r + EDGES[k], p = r + EDGES[k + 1];
            const float aq = alpha * SHARE[k], ap = alpha * SHARE[k + 1];
            quad(corner(mid.x + c0 * q, mid.y + s0 * q, light, aq), corner(mid.x + c1 * q, mid.y + s1 * q, light, aq),
                 corner(mid.x + c1 * p, mid.y + s1 * p, light, ap), corner(mid.x + c0 * p, mid.y + s0 * p, light, ap));
        }
    }
}

void Mesh::double_ring(Point mid, double r) {
    ring(mid, r + 1, 1, 0.65f);
    ring(mid, r, 0, 0.8f);
}

void Mesh::arrows(Point mid, double r) {
    const double tip = r * 0.4;
    for (const Point d : {Point{1, 0}, Point{0, 1}, Point{-1, 0}, Point{0, -1}}) {
        const Point end{mid.x + d.x * r, mid.y + d.y * r};
        line(mid, end, 0, 0.15f, 1);
        for (double side : {-1.0, 1.0}) line(end, {end.x - (d.x + d.y * side) * tip, end.y - (d.y + d.x * side) * tip}, 0, 0.15f, 1);
    }
}

}  // namespace app

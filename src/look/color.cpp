#include "look/color.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace look {

namespace {

constexpr double TURN = 6.283185307179586;
constexpr double HIGH = 0.8660254037844386;  // half the square root of 3

uint32_t byte(double x) { return uint32_t(std::clamp(x, 0.0, 1.0) * 255 + 0.5); }

}  // namespace

uint32_t Hsv::rgb() const {
    const double sixth = (h - std::floor(h)) * 6, part = sixth - std::floor(sixth);
    const double low = v * (1 - s), falling = v * (1 - s * part), rising = v * (1 - s * (1 - part));
    double r = v, g = low, b = falling;
    switch (int(sixth)) {
        case 0: r = v, g = rising, b = low; break;
        case 1: r = falling, g = v, b = low; break;
        case 2: r = low, g = v, b = rising; break;
        case 3: r = low, g = falling, b = v; break;
        case 4: r = rising, g = low, b = v; break;
        default: break;
    }
    return byte(r) << 16 | byte(g) << 8 | byte(b);
}

Hsv Hsv::of(uint32_t rgb, Hsv now) {
    const double r = (rgb >> 16 & 255) / 255.0, g = (rgb >> 8 & 255) / 255.0, b = (rgb & 255) / 255.0;
    const double most = std::max({r, g, b}), span = most - std::min({r, g, b});
    if (most == 0) return {now.h, now.s, 0};
    if (span == 0) return {now.h, 0, most};
    const double sixth = most == r ? (g - b) / span : most == g ? 2 + (b - r) / span : 4 + (r - g) / span;
    const double hue = sixth / 6;
    return {hue - std::floor(hue), span / most, most};
}

double Wheel::hue_at(double px, double py) const {
    const double h = std::atan2(py - y, px - x) / TURN;
    return h - std::floor(h);
}

At Wheel::place_of_hue(double h) const {
    const double r = (outer + inner) / 2;
    return {x + std::cos(h * TURN) * r, y + std::sin(h * TURN) * r};
}

At Wheel::place_of(Hsv c) const {
    const double pure = c.s * c.v, white = c.v - pure, black = 1 - c.v;
    return {x + corner * (pure - (white + black) / 2), y + corner * HIGH * (black - white)};
}

Wheel::Mix Wheel::mix_at(double px, double py) const {
    const double pure = ((px - x) / corner + 0.5) / 1.5, tilt = (py - y) / (corner * HIGH);
    return {pure, (1 - pure - tilt) / 2, (1 - pure + tilt) / 2};
}

double Wheel::depth(double px, double py) const {
    const Mix m = mix_at(px, py);
    return std::min({m.pure, m.white, m.black}) * corner * 1.5;
}

Hsv Wheel::color_at(double h, double px, double py) const {
    const At p = depth(px, py) >= 0 ? At{px, py} : nearest(px, py);
    const Mix m = mix_at(p.x, p.y);
    const double v = std::clamp(m.pure + m.white, 0.0, 1.0);
    return {h, v > 0 ? std::clamp(m.pure / v, 0.0, 1.0) : 0, v};
}

At Wheel::nearest(double px, double py) const {
    const At corners[3] = {{x + corner, y}, {x - corner / 2, y - corner * HIGH}, {x - corner / 2, y + corner * HIGH}};
    At best = corners[0];
    double least = std::numeric_limits<double>::max();
    for (int i = 0; i < 3; i++) {
        const At a = corners[i], b = corners[(i + 1) % 3];
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double t = std::clamp(((px - a.x) * dx + (py - a.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
        const At on{a.x + dx * t, a.y + dy * t};
        const double far = std::hypot(on.x - px, on.y - py);
        if (far < least) least = far, best = on;
    }
    return best;
}

void Wheel::draw(Board& b, double h) const {
    const double r = outer + 1;
    const uint32_t pure = Hsv{h, 1, 1}.rgb();
    b.each(x - r, y - r, r * 2, r * 2, [&](double px, double py) -> uint32_t {
        const double far = std::hypot(px - x, py - y);
        // How much of the pixel is on the ring, and if nothing is, in the triangle.
        const double ring = std::min(outer - far, far - inner) * b.scale + 0.5;
        if (ring > 0) return premultiplied({Hsv{hue_at(px, py), 1, 1}.rgb(), ring});
        const double inside = depth(px, py) * b.scale + 0.5;
        if (inside <= 0 || far > inner) return 0;
        const Mix m = mix_at(px, py);
        const double light = std::max(m.white, 0.0) * 255, strong = std::clamp(m.pure, 0.0, 1.0);
        uint32_t rgb = 0;
        for (int shift : {16, 8, 0}) rgb |= uint32_t(std::min((pure >> shift & 255) * strong + light, 255.0) + 0.5) << shift;
        return premultiplied({rgb, inside});
    });
}

}  // namespace look

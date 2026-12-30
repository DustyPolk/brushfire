// A plain stand-in for the stamps, one pixel after the other, until the fast ones are there.
#include "paint/stamp.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "paint/numbers.hpp"

namespace paint {

namespace {

// Between four texels. `u` and `v` count texels of that level from its corner.
float between(const Copies::Level& l, float u, float v) {
    const float fx = std::floor(u - 0.5f), fy = std::floor(v - 0.5f);
    const int x = int(clamp(fx, -1.0f, float(l.w - 1))), y = int(clamp(fy, -1.0f, float(l.h - 1)));
    const float a = u - 0.5f - fx, b = v - 0.5f - fy;
    const uint16_t* const at = l.first() + y * l.stride + x;
    const float top = float(at[0]) + (float(at[1]) - float(at[0])) * a, low = float(at[l.stride]) + (float(at[l.stride + 1]) - float(at[l.stride])) * a;
    return (top + (low - top) * b) * (1.0f / 32767.0f);
}

// A tip at a place where its sides are at 1. `wide` is how many pixels it takes up.
float of_tip(const Copies& c, float wide, float u, float v) {
    if (!(std::abs(u) < 1.5f && std::abs(v) < 1.5f)) return 0;
    size_t i = 0;
    while (i + 1 < c.levels.size() && float(c.levels[i + 1].w) >= wide) i++;
    const Copies::Level& l = c.levels[i];
    const float x = (u + 1) * 0.5f * float(l.w), y = (v + 1) * 0.5f * float(l.h);
    if (x < -0.5f || y < -0.5f || x > float(l.w) + 0.5f || y > float(l.h) + 0.5f) return 0;
    return between(l, x, y);
}

float of_grain(const Copies& c, float step, float u, float v) {
    size_t i = 0;
    for (; i + 1 < c.levels.size() && step >= 2; step /= 2) i++;
    const Copies::Level &all = c.levels[0], &l = c.levels[i];
    const float w = float(all.w), h = float(all.h);
    u -= std::floor(u / w) * w, v -= std::floor(v / h) * h;
    return between(l, clamp(u / w, 0.0f, 1.0f) * float(l.w), clamp(v / h, 0.0f, 1.0f) * float(l.h));
}

float part(float v, int halvings) {
    for (int i = 0; i < halvings; i++) v = 1 - std::sqrt(clamp(1 - v, 0.0f, 1.0f));
    for (int i = 0; i > halvings; i--) v = 1 - (1 - v) * (1 - v);
    return v;
}

float mean(const Tip& tip, float ux, float uy) {
    if (tip.square) return clamp(1 - std::abs(ux), 0.0f, 1.0f) * std::max(1 - std::abs(uy), 0.0f);
    if (!tip.tiny) return falloff(tip, std::sqrt(ux * ux + uy * uy));
    float sum = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            const float sx = ux + (float(i) * 0.25f - 0.375f), sy = uy + (float(j) * 0.25f - 0.375f);
            sum += falloff(tip, std::sqrt(sx * sx + sy * sy));
        }
    return sum * (1.0f / 16.0f);
}

}  // namespace

// Written here as `finish` needs it too.
float cut_by(Cut cut, float a, float m, float depth) {
    const float most = std::min(1.0f, 8 * a);
    float r = a;
    switch (cut) {
        case Cut::Multiply: r = a * m; break;
        case Cut::Darken: r = std::min(a, m); break;
        case Cut::ColorBurn: r = m > 0 ? 1 - (1 - a) / m : a >= 1 ? 1.0f : 0.0f; break;
        case Cut::LinearBurn: r = a + m - 1; break;
        case Cut::Subtract: r = a - m; break;
        case Cut::Height: return clamp((a - depth * (1 - m)) / (1 - 0.9f * depth), 0.0f, 1.0f);
        case Cut::LinearHeight: {
            const float q = a * (1 + 11 * depth), n = 1 - depth * (1 - m);
            return clamp(q < 1 ? q * n : q - 1 + n, 0.0f, 1.0f);
        }
        case Cut::HardMix: r = most * clamp((a + m - 1) * 8 + 0.5f, 0.0f, 1.0f); break;
        case Cut::Overlay: r = most * (a < 0.5f ? 2 * a * m : 1 - 2 * (1 - a) * (1 - m)); break;
        case Cut::ColorDodge: r = most * std::min(m < 1 ? a / (1 - m) : 1.0f, 1.0f); break;
        case Cut::Lighten: r = most * std::max(a, m); break;
        case Cut::Screen: r = most * (a + m - a * m); break;
        case Cut::Difference: r = most * std::abs(a - m); break;
        case Cut::Divide: r = most * std::min(m > 0 ? a / m : 1.0f, 1.0f); break;
        case Cut::Normal: r = most * m; break;
    }
    return clamp(a + (clamp(r, 0.0f, 1.0f) - a) * depth, 0.0f, 1.0f);
}
float grain_at(const Copies& grain, const Turned& lies, float u, float v, float gain, float lift) {
    const float step = std::max(std::sqrt(lies.xx * lies.xx + lies.xy * lies.xy), std::sqrt(lies.yx * lies.yx + lies.yy * lies.yy));
    return clamp(of_grain(grain, step, u, v) * gain + lift, 0.0f, 1.0f);
}

bool lay_stamp(const Planes& to, Patch on, const Kit& kit, const Stamp& s, double ox, double oy) {
    const Turned& t = s.tip;
    // How many pixels it is wide and high, and how many places in a pixel are looked at.
    const float wide = 2 / std::sqrt(t.xx * t.xx + t.xy * t.xy), high = 2 / std::sqrt(t.yx * t.yx + t.yy * t.yy);
    const float big = std::max(wide, high);
    const int n = big > 1.5f * std::min(wide, high) || big < 8 ? 4 : 1;
    bool any = false;
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0; x < on.x1; x++) {
        const float dx = float(double(x) + 0.5 + ox - s.x), dy = float(double(y) + 0.5 + oy - s.y);
        const float far = std::sqrt(dx * dx + dy * dy);
        if (far > s.extent + 1) continue;
        any = true;
        if (s.done.radius > 0) {
            const double ux = double(x) + 0.5 + ox - s.done.x, uy = double(y) + 0.5 + oy - s.done.y;
            if (ux * ux + uy * uy < s.done.radius * s.done.radius) continue;
        }
        float a = 0, deep = 0;
        if (!kit.tip) {
            a = mean(s.round, dx, dy);
            const float edge = s.round.crisp ? s.round.half : s.round.extent;
            deep = clamp(1 - far / edge, 0.0f, 1.0f);
        } else {
            for (int j = 0; j < n; j++)
                for (int i = 0; i < n; i++) {
                    const float px = dx + (float(i) + 0.5f) / float(n) - 0.5f, py = dy + (float(j) + 0.5f) / float(n) - 0.5f;
                    a += of_tip(*kit.tip, big, t.xx * px + t.xy * py, t.yx * px + t.yy * py) / float(n * n);
                }
            if (to.rim) deep = of_tip(*kit.depth, big, t.xx * dx + t.xy * dy, t.yx * dx + t.yy * dy);
        }
        if (a <= 0) continue;
        if (kit.grain) {
            const Turned& g = s.grain;
            const float u = s.grain_x + g.xx * dx + g.xy * dy, v = s.grain_y + g.yx * dx + g.yy * dy;
            a = cut_by(kit.cut, a, grain_at(*kit.grain, g, u, v, kit.grain_gain, kit.grain_lift), s.depth);
        }
        a = std::min(a * s.gain, 1.0f);
        const int at = y * SIDE + x;
        float& c = to.amount[at];
        const float tint = part(a * s.flow, s.halvings);
        float v = part(a * s.flow * s.opacity, s.halvings);
        switch (kit.glaze) {
            case Glaze::Light: c = std::max(c, v); break;
            case Glaze::Uniform: case Glaze::UniformBlending: if (c < s.opacity) c += tint * (s.opacity - c); break;
            case Glaze::Heavy: v = 1 - (1 - v) * (1 - v); [[fallthrough]];
            case Glaze::Intense: case Glaze::IntenseBlending: c += v * (1 - c); break;
        }
        if (to.color) {
            for (int i = 0; i < 3; i++) to.color[at + i * AREA] += (s.ink[i] - to.color[at + i * AREA]) * tint;
            to.color[at + 3 * AREA] += (1 - to.color[at + 3 * AREA]) * tint;
        }
        if (to.rim) to.rim[at] = std::max(to.rim[at], deep);
    }
    return any;
}

Picture round_picture(float hard) {
    static std::map<int, Picture> made;
    const int percent = int(clamp(hard, 0.0f, 1.0f) * 100 + 0.5f);
    Picture& p = made[percent];
    if (p) return p;
    // Its sides are where the tip ends.
    constexpr int WIDE = 512;
    Tip t = tip_of(1000, float(percent) / 100);
    const float step = t.extent / (WIDE / 2);
    std::vector<uint8_t> pixels;
    for (int y = 0; y < WIDE; y++) for (int x = 0; x < WIDE; x++) {
        float sum = 0;
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
            const float dx = (float(x) + (float(i) + 0.5f) / 4 - WIDE / 2) * step, dy = (float(y) + (float(j) + 0.5f) / 4 - WIDE / 2) * step;
            sum += falloff(t, std::sqrt(dx * dx + dy * dy)) / 16;
        }
        pixels.push_back(uint8_t(sum * 255 + 0.5f));
    }
    p = std::make_shared<const Gray>(WIDE, WIDE, std::move(pixels), "Round");
    return p;
}

}  // namespace paint

// Stone: tips that are laid as stamps, with light and shade of their own ("tip-light" at its whole strength). Up to a quarter of the range is
// the edge of the thing or its shadow on the ground, and from there up it is solid, from black to white.
#include <algorithm>
#include <cmath>
#include <vector>

#include "paint/makers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

// A boulder with flat sides that meet in edges: one on its top, and two in front with an edge between them. Corners have broken off.
// Light comes from above and a little from the left.
Field boulder_of(uint32_t seed) {
    Dice dice(seed);
    struct Side { float a, b, c; };  // it is not higher than c + a * x + b * y there
    std::vector<Side> sides;
    const float mx = dice.roll(-0.22f, 0.22f), my = dice.roll(-0.3f, -0.05f);  // where the big sides meet
    auto side = [&](float turns, float steep, float back) {  // it goes down that way, and begins so far behind the middle
        const Point way = heading(double(turns));
        const float wx = float(way.x), wy = float(way.y);
        sides.push_back({-steep * wx, -steep * wy, 0.62f + steep * (wx * mx + wy * my + back)});
    };
    const float t0 = dice.roll(-0.06f, 0.06f), t1 = dice.roll(-0.05f, 0.05f), t2 = dice.roll(-0.05f, 0.05f);
    const float s0 = dice.roll(0.3f, 0.55f), s1 = dice.roll(0.45f, 0.8f), s2 = dice.roll(0.55f, 0.95f);
    side(0.75f + t0, s0, 0);
    side(0.38f + t1, s1, 0);
    side(0.09f + t2, s2, 0);
    for (int i = 0; i < 5; i++) {
        const float turns = dice.roll(), steep = dice.roll(0.8f, 1.5f), back = dice.roll(0.3f, 0.46f);
        side(turns, steep, back);
    }
    constexpr int AROUND = 9;
    for (int i = 0; i < AROUND; i++) {
        const float off = dice.roll(-0.32f, 0.32f), away = dice.roll(0.72f, 0.88f);
        const Point way = heading(double((float(i) + off) / AROUND));
        const float wx = float(way.x), wy = float(way.y);
        sides.push_back({-3.4f * wx, -3.4f * wy, 3.4f * away * (0.84f + 0.16f * std::abs(wx))});
    }
    const Field dx = noise(6, 6, 5, 7802), dy = noise(6, 6, 5, 7803);
    const Field grit = sum({{1, bumps(1.5, 1.5, 7804)}, {0.9f, bumps(4, 4, 7805)}, {1.2f, bumps(12, 12, 7806)}});
    Field ridges(WIDE);
    for (int i = 0; i < 3; i++) {
        const Field n = noise(7 << i, 7 << i, 1, 7810 + uint32_t(i));
        for (size_t k = 0; k < ridges.at.size(); k++) ridges.at[k] -= std::abs(n.at[k]) / float(1 << i);
    }
    balance(ridges);
    Field shape;
    each(shape, [&](float& v, float x, float y, size_t i) {
        const float px = x + 0.009f * dx.at[i], py = y + 0.009f * dy.at[i];
        v = 1e9f;
        for (const Side& s : sides) v = std::min(v, s.c + s.a * px + s.b * py);
    });
    Field high = shape;
    for (size_t i = 0; i < high.at.size(); i++) high.at[i] += 0.006f * ridges.at[i] + 0.0022f * grit.at[i];
    constexpr float HALF = WIDE / 2.0f;
    Field out;
    for (int y = 3; y < WIDE - 3; y++)
        for (int x = 3; x < WIDE - 3; x++) {
            auto steep = [&](const Field& f, float& to_right, float& to_low) {
                to_right = (f.row(y)[x + 1] - f.row(y)[x - 1]) * HALF / 2, to_low = (f.row(y + 1)[x] - f.row(y - 1)[x]) * HALF / 2;
            };
            const float u = (float(x) + 0.5f) / HALF - 1, w = (float(y) + 0.5f) / HALF - 1, in = shape.row(y)[x];
            float gx, gy, sx, sy;
            steep(shape, gx, gy);
            steep(high, sx, sy);
            // The way to its outline in pixels, from how steep it is there.
            const float solid = held(in * HALF / std::max(far(gx, gy), 0.5f) / 1.6f + 0.5f);
            const float light = std::max((0.4f * sx + 0.68f * sy + 0.61f) / std::sqrt(1 + sx * sx + sy * sy), 0.0f);
            // It gets dark toward the ground.
            const float foot = 0.4f + 0.6f * eased(0.95f, 0.05f, w + 0.15f * u), near = 0.6f + 0.4f * held(in / 0.4f);
            const float bright = light * foot * near, m = held(0.07f + bright * (1.1f - 0.22f * bright) + 0.02f * grit.row(y)[x]);
            // Its shadow on what lies behind it.
            const float shadow = 0.8f * eased(1, 0.62f, far((u - 0.04f) / 0.93f, (w - 0.2f) / 0.78f));
            out.row(y)[x] = mixed(0.25f * shadow, 0.25f + 0.75f * m, solid);
        }
    return out;
}
Field boulder() { return boulder_of(8); }

}  // namespace

std::span<const Maker> stone_tips() {
    static constexpr Maker all[] = {
        {{"tip-boulder", "Boulder"}, boulder},
    };
    return all;
}

}  // namespace paint::formulas

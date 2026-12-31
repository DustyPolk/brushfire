// Grains of what the ground is covered with. They are meant as light and shade, see `grain_light`: a half leaves the color of the
// paint as it is. The light comes from the upper left, and what lies deep is dark.
#include "paint/makers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

constexpr int BIG = 2 * WIDE;

Field settled(Field f, float lost) {
    settle(f, lost);
    return f;
}
// Without all or a part of what is wider than so many pixels. Big spots would show where the picture begins again.
Field flattened(Field f, double wide, float much = 1) {
    Field big = f;
    soften(big, wide, wide);
    for (size_t i = 0; i < f.at.size(); i++) f.at[i] -= much * big.at[i];
    return f;
}

// How much higher it is to the lower right of each place than to the upper left. So a slope that looks toward the light is above 0.
Field slopes(const Field& high) {
    Field out(high.side);
    const int last = high.side - 1;
    for (int y = 0; y <= last; y++) {
        const float *const above = high.row(high.inside(y - 1)), *const below = high.row(high.inside(y + 1));
        float* const to = out.row(y);
        for (int x = 1; x < last; x++) to[x] = below[x + 1] - above[x - 1];
        to[0] = below[1] - above[last];
        to[last] = below[0] - above[last - 1];
    }
    return out;
}
// How far each place lies below the light that comes over what is to its upper left. It falls by `fall` with each step to the lower right.
Field shadows(const Field& high, float fall) {
    const int side = high.side;
    std::vector<float> last(size_t(side), -1e9f), now(size_t(side), 0);
    Field out(side);
    // Those of the lowest rows go on over the side, to the top.
    for (int y = -48; y < side; y++) {
        const float* const here = high.row(high.inside(y));
        for (int x = 1; x < side; x++) now[size_t(x)] = std::max(here[x], last[size_t(x) - 1] - fall);
        now[0] = std::max(here[0], last[size_t(side) - 1] - fall);
        if (y >= 0)
            for (int x = 0; x < side; x++) out.row(y)[x] = now[size_t(x)] - here[x];
        std::swap(last, now);
    }
    return out;
}
float light_on(float slope) { return slope / std::sqrt(1 + slope * slope); }  // from -1 to 1

// A short blade that is seen from above and a little from the side: from its foot it goes `high` pixels up and `over` to the side.
struct Blade {
    float x, y, over, high, wide, tone;
};
void lay(Field& f, const Blade& b) {
    constexpr float SHADOW = 4;
    const float share = 1 / far(b.over, b.high), steep = std::min(far(b.over, b.high) / b.high, 2.5f);
    // Its left half looks more or less toward the light, by the way it leans.
    const float facing = 0.62f * b.high * share + 0.78f * b.over * share;
    const int foot = int(std::floor(b.y));
    for (int r = 0; r <= int(b.high); r++) {
        const float t = float(r) / b.high, half = steep * (0.5f * b.wide * (1 - t * t * t) + 0.25f), middle = b.x + b.over * t * (0.55f + 0.45f * t);
        const float there = eased(0, 0.3f, t), light = b.tone * (0.6f + 0.4f * t);
        float* const row = f.row(f.inside(foot - r));
        const int from = int(std::floor(middle - half)), to = int(std::floor(middle + half + SHADOW)) + 1;
        for (int x = from; x < to; x++) {
            const float off = float(x) + 0.5f - middle, in = held(half - std::abs(off) + 0.5f) * there;
            const float side = std::min(std::max(off / half, -1.0f), 1.0f), shade = 0.45f * there * held(1 - (off - half) / SHADOW);
            float& v = row[f.inside(x)];
            v = mixed(v * (1 - shade), light * (1 - 0.42f * facing * side), in);
        }
    }
}

Field lawn() {
    Dice dice(8011);
    const Field thick = noise(11, 11, 2, 8012, BIG), lean = noise(5, 5, 2, 8013, BIG);
    Field f(BIG, 0.04f);
    constexpr int BLADES = 34000;
    for (int i = 0; i < BLADES; i++) {
        const float up = float(i) / BLADES;  // the later ones are higher, and there is more light on them
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), swing = dice.swing(), length = dice.roll();
        const float wide = dice.roll(1.5f, 3.4f), tone = dice.roll(), luck = dice.roll();
        const float grown = std::max(thick.get(int(x), int(y)), -1.3f);  // how thick it stands here
        if (up > 0.35f && luck > 0.8f + 0.3f * grown) continue;
        const float over = 0.95f * swing + 0.25f * lean.get(int(x), int(y)), high = 13 + 32 * length * length + 5 * grown;
        lay(f, {x, y, over * high, high, wide, (0.14f + 0.5f * up * up) * (0.5f + tone * tone)});
    }
    return settled(flattened(std::move(f), 45, 0.45f), 0.01f);
}

// Deep furrows run up and down between plates that split and join again. The plates have grown in layers, and are cracked across.
Field bark() {
    const Field wx = noise(7, 5, 4, 8101, BIG), wy = noise(9, 6, 2, 8102, BIG);
    const Field ways = bent(noise(15, 4, 2, 8103, BIG), wx, wy, 8), small = noise(42, 9, 2, 8104, BIG);
    const Field drift = noise(7, 5, 3, 8105, BIG), often = noise(12, 9, 2, 8106, BIG);
    const Field fibers = bent(noise(150, 18, 3, 8107, BIG), wx, wy, 6), rough = noise(170, 130, 2, 8108, BIG);
    Field high(BIG);
    size_t i = 0;
    for (int y = 0; y < BIG; y++)
        for (int x = 0; x < BIG; x++, i++) {
            const float in = std::abs(ways.at[i] + 0.15f * small.at[i] + 0.07f * fibers.at[i]);
            const float plate = eased(0.02f, 0.5f, in);
            const float layers = in * 3 + 0.5f * small.at[i] + 0.25f * fibers.at[i] + 2;
            const float grown = std::floor(layers) + eased(0.3f, 0.5f, layers - std::floor(layers));
            // The cracks of two plates side by side do not meet.
            const float place = float(y) * 26 / BIG + 0.5f * drift.at[i] + (ways.at[i] > 0 ? 0.4f : 0.0f) + 8;
            const float off = std::abs(place - std::floor(place) - 0.5f);
            const float crack = eased(0.03f + 0.06f * held(often.at[i]), 0, off - 0.03f + 0.025f * rough.at[i]) * eased(-0.3f, 0.3f, often.at[i]);
            high.at[i] = 2.9f * plate + 0.55f * plate * (grown - 2) - 1.4f * plate * crack + 0.24f * fibers.at[i] + 0.22f * rough.at[i];
        }
    Field f = slopes(high);
    const Field shade = shadows(high, 0.22f);
    for (size_t k = 0; k < f.at.size(); k++) f.at[k] = 0.33f * high.at[k] + 0.95f * light_on(f.at[k]) - 0.6f * held(shade.at[k] / 0.8f);
    return settled(flattened(std::move(f), 60), 0.01f);
}

// Cushions close together. Each is made of tiny tufts that point away from it, and shades the seams around it.
Field moss() {
    Dice dice(8201);
    Field high(BIG);
    constexpr int ACROSS = 9, CUSHIONS = 4 * ACROSS * ACROSS;
    const Field lumps = noise(28, 28, 2, 8202, BIG);
    for (int i = 0; i < CUSHIONS; i++) {
        // The small ones fill the gaps between the big ones.
        const bool small = i >= ACROSS * ACROSS;
        const float cell = float(BIG) / ACROSS, dx = dice.roll(), dy = dice.roll(), size = dice.roll(), lift = small ? 26 * dice.roll() : 0;
        const float x = (float(i % ACROSS) + dx) * cell, y = (float(i / ACROSS % ACROSS) + dy) * cell;
        const float radius = small ? 20 + 24 * size : 54 + 44 * size;
        around(high, {x, y}, radius, [&](float& v, float ax, float ay) {
            const float left = 1 - (ax * ax + ay * ay) / (radius * radius);
            if (left > 0) v = std::max(v, lift + 0.75f * radius * std::sqrt(left));
        });
    }
    for (size_t i = 0; i < high.at.size(); i++) high.at[i] += 3 * lumps.at[i];
    soften(high, 2.5, 2.5);
    Field around_it = high;
    soften(around_it, 14, 14);
    // How much light there is on a place of the cushions. In a seam there is little.
    Field f(BIG), light(BIG);
    for (int y = 0; y < BIG; y++)
        for (int x = 0; x < BIG; x++) {
            const float sx = high.get(x + 3, y) - high.get(x - 3, y), sy = high.get(x, y + 3) - high.get(x, y - 3);
            const float steep = 1 / std::sqrt(sx * sx + sy * sy + 36);
            const float deep = std::max(1 + 0.05f * std::min(high.get(x, y) - around_it.get(x, y), 0.0f), 0.2f);
            light.row(y)[x] = held(0.36f + 0.6f * (0.55f * sx + 0.62f * sy + 0.56f * 6) * steep) * deep;
            f.row(y)[x] = 0.4f * light.row(y)[x];
        }
    constexpr int TUFTS = 36000, LEAVES = 5;
    for (int i = 0; i < TUFTS; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), turned = dice.roll(), bright = dice.roll(0.7f, 1.25f), big = dice.roll(1.9f, 3.9f);
        const int px = int(x), py = int(y);
        const float sx = high.get(px + 3, py) - high.get(px - 3, py), sy = high.get(px, py + 3) - high.get(px, py - 3);
        const float steep = 1 / std::sqrt(sx * sx + sy * sy + 36);
        const float mine = bright * light.get(px, py), ox = 1.1f * big * sx * steep, oy = 1.1f * big * sy * steep;
        const Point first = heading(turned);
        float wx = big * float(first.x), wy = big * float(first.y);
        for (int k = 0; k < LEAVES; k++) {
            const float tx = wx - ox, ty = wy - oy, share = 1 / std::max(tx * tx + ty * ty, 1e-3f);
            const int x0 = int(std::floor(x + std::min(tx, 0.0f) - 0.9f)), x1 = int(x + std::max(tx, 0.0f) + 0.9f);
            const int y0 = int(std::floor(y + std::min(ty, 0.0f) - 0.9f)), y1 = int(y + std::max(ty, 0.0f) + 0.9f);
            for (int qy = y0; qy <= y1; qy++) {
                float* const row = f.row(f.inside(qy));
                const float dy = float(qy) + 0.5f - y;
                for (int qx = x0; qx <= x1; qx++) {
                    const float dx = float(qx) + 0.5f - x, t = held((dx * tx + dy * ty) * share), away = far(dx - t * tx, dy - t * ty);
                    float& v = row[f.inside(qx)];
                    v = mixed(v, mine * (0.5f + 0.6f * t), held(1.35f - 0.5f * t - away));
                }
            }
            // A fifth of a turn further.
            const float was = wx;
            wx = 0.309017f * wx - 0.951057f * wy;
            wy = 0.951057f * was + 0.309017f * wy;
        }
    }
    return settled(std::move(f), 0.008f);
}

// Wind has blown the sand into ripples. Up the wind they rise slowly, and on the other side the sand has slid down. That side is
// in the shade, with a sharp edge above and a soft one below.
Field sand() {
    constexpr int RIPPLES = 23;
    const Field a = noise(5, 8, 2, 8321, BIG), b = noise(5, 8, 2, 8322, BIG), drift = noise(5, 6, 2, 8303, BIG), swell = noise(7, 7, 2, 8304, BIG);
    Field high(BIG);
    size_t i = 0;
    for (int y = 0; y < BIG; y++)
        for (int x = 0; x < BIG; x++, i++) {
            // Two fields give a direction for each place. Around a place where both are 0 it goes once around, and there a ripple forks.
            const float p = 1.6f + a.at[i], q = b.at[i], pq = std::abs(p) + std::abs(q) + 1e-6f;
            const float turned = p > 0 ? q / pq / 4 : (q > 0 ? 0.5f : -0.5f) - q / pq / 4;
            const float place = float(y) * RIPPLES / BIG + float(x) * 4 / BIG + 0.25f * drift.at[i] + turned + 8, u = place - std::floor(place);
            constexpr float SLID = 0.36f;
            const float down = 1 - u / SLID, up = (u - SLID) / (1 - SLID), strong = 17 * eased(0, 1.1f, pq) * (1 + 0.22f * swell.at[i]);
            high.at[i] = strong * (u < SLID ? down * down * (1.25f - 0.25f * down) : up * up * (1.6f - 0.6f * up));
        }
    soften(high, 0.7, 0.7);
    Field grit(BIG);
    for (int y = 0; y < BIG; y++)
        for (int x = 0; x < BIG; x++) grit.row(y)[x] = sway(8305, uint32_t(x), Luck(uint32_t(y)));
    soften(grit, 0.6, 0.6);
    balance(grit);
    Dice dice(8306);
    for (int k = 0; k < 9000; k++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), radius = dice.roll(0.9f, 1.8f), lift = dice.roll(-1.5f, 3);
        around(grit, {x, y}, radius + 1, [&](float& v, float dx, float dy) { v += lift * held(radius + 0.5f - far(dx, dy)); });
    }
    Field f(BIG);
    for (int y = 0; y < BIG; y++)
        for (int x = 0; x < BIG; x++) {
            const float slope = 0.42f * (high.get(x, y + 1) - high.get(x, y - 1)) + 0.25f * (high.get(x + 1, y) - high.get(x - 1, y));
            const float grains = 0.1f * (grit.get(x + 1, y + 1) - grit.get(x - 1, y - 1)) + 0.05f * grit.get(x, y);
            f.row(y)[x] = light_on(1.2f * slope) + 0.012f * high.get(x, y) + grains;
        }
    return settled(std::move(f), 0.01f);
}

// Crumbs and clods of all sizes, piled on each other, with small stones and roots between them.
Field soil() {
    Dice dice(8401);
    Field high(BIG), tone(BIG, 0);
    const Field wx = noise(90, 90, 1, 8402, BIG), wy = noise(90, 90, 1, 8403, BIG);
    const Field bx = noise(27, 27, 1, 8405, BIG), by = noise(27, 27, 1, 8406, BIG);
    const Field rough = noise(230, 230, 2, 8404, BIG);
    // A lump on what lies there already. Its outline is uneven, or as smooth as that of a stone.
    auto lump = [&](float x, float y, float radius, float flat, float sunk, float uneven, float mine) {
        const float base = high.get(int(x), int(y)) * 0.8f - sunk * radius;
        const float little = uneven * std::min(radius * 0.17f, 1.6f), much = uneven * 0.16f * radius;
        const int reach = int(radius + 2 * (little + much)) + 1, mx = int(x), my = int(y);
        for (int py = my - reach; py <= my + reach; py++) {
            const int row = high.inside(py);
            float *const highs = high.row(row), *const tones = tone.row(row);
            const float *const lx = wx.row(row), *const ly = wy.row(row), *const ox = bx.row(row), *const oy = by.row(row);
            for (int px = mx - reach; px <= mx + reach;) {
                // As far as the side, and then on from the other one.
                const int start = high.inside(px), count = std::min(mx + reach + 1 - px, BIG - start);
                float z[128];  // more than the widest lump
                for (int i = 0; i < count; i++) {
                    const float dx = float(px + i) + 0.5f - x + little * lx[start + i] + much * ox[start + i];
                    const float dy = (float(py) + 0.5f - y + little * ly[start + i] + much * oy[start + i]) * flat;
                    const float left = radius * radius - dx * dx - dy * dy, up = base + 0.9f * std::sqrt(std::max(left, 0.0f));
                    z[i] = left > 0 ? up : -1e9f;
                }
                for (int i = 0; i < count; i++) {
                    const float was = highs[start + i], old = tones[start + i];
                    highs[start + i] = z[i] > was ? z[i] : was;
                    tones[start + i] = z[i] > was ? mine : old;
                }
                px += count;
            }
        }
    };
    each(high, [&](float& v, float, float, size_t i) { v = 1.6f * wx.at[i] + 0.8f * rough.at[i]; });
    constexpr int CLODS = 26000;
    for (int i = 0; i < CLODS; i++) {
        // Few of them are big.
        const float place = dice.roll(), x = dice.roll(0, BIG), y = dice.roll(0, BIG), size = dice.roll(0.7f, 1.3f), mine = dice.roll(-1, 1);
        const float sunk = dice.roll(0, 0.5f), flat = dice.roll(1, 1.5f);
        lump(x, y, size * (1.5f + 0.95f / (0.045f + 1.6f * place)), flat, sunk, 1, mine);
        if (i % 260 != 200) continue;
        const float sx = dice.roll(0, BIG), sy = dice.roll(0, BIG), stone = dice.roll(3, 8);
        lump(sx, sy, stone, 1.35f, 0.1f, 0.25f, 4);
    }
    // Thin roots go over and under them.
    for (int i = 0; i < 24; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), length = dice.roll(50, 150), wide = dice.roll(1.1f, 1.8f);
        float turns = dice.roll(), bend = 0.02f * dice.swing();
        Point at{x, y};
        float level = high.get(int(x), int(y));
        for (float gone = 0; gone < length; gone += 1) {
            const int px = int(at.x + BIG), py = int(at.y + BIG);
            level = mixed(level, high.get(px, py) + 1, 0.06f);
            const float thin = wide * (1 - 0.7f * gone / length);
            for (int qy = py - 3; qy <= py + 3; qy++)
                for (int qx = px - 3; qx <= px + 3; qx++) {
                    const float dx = float(qx + 0.5 - at.x - BIG), dy = float(qy + 0.5 - at.y - BIG), left = thin * thin - dx * dx - dy * dy;
                    const float z = level + 1.4f * std::sqrt(std::max(left, 0.0f));
                    const int row = high.inside(qy), column = high.inside(qx);
                    if (left > 0 && z > high.row(row)[column]) high.row(row)[column] = z, tone.row(row)[column] = 3;
                }
            at = plus(at, heading(turns));
            turns += bend;
            bend = mixed(bend, 0.02f * dice.swing(), 0.06f);
        }
    }
    for (size_t i = 0; i < high.at.size(); i++) high.at[i] += (tone.at[i] > 2 ? 0.05f : 0.3f) * rough.at[i];
    Field around_it = high;
    soften(around_it, 7, 7);
    const Field shade = shadows(high, 0.9f);
    Field f = slopes(high);
    for (size_t i = 0; i < f.at.size(); i++) {
        const float deep = high.at[i] - around_it.at[i];
        f.at[i] = 0.8f * light_on(0.3f * f.at[i]) + 0.12f * std::min(std::max(deep, -9.0f), 5.0f) + 0.16f * tone.at[i] - 0.9f * held(shade.at[i] / 3);
    }
    return settled(std::move(f), 0.01f);
}

// Stalks that lie across each other. Each is a tube with light along one side, and has a shadow on the other.
Field straw() {
    Dice dice(8501);
    Field f(BIG, 0.05f);
    constexpr int STALKS = 4200;
    for (int i = 0; i < STALKS; i++) {
        const float up = float(i) / STALKS;  // the later ones lie on top
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), swing = dice.swing(), length = dice.roll(60, 230);
        const float half = dice.roll(1.4f, 3.6f), luck = dice.roll();
        const float tone = (0.25f + 0.55f * up) * dice.roll(0.6f, 1.25f), knot = dice.roll(0.2f, 0.8f) * length, split = dice.roll(0, 0.5f);
        const Point way = heading(luck < 0.75f ? 0.06f + 0.16f * swing : luck);
        const float wx = float(way.x), wy = float(way.y), light = -0.62f * wy + 0.78f * wx;  // how much its left side faces it
        const float beyond = half + 6;
        // In short pieces, so that not all places of a big square have to be looked at.
        for (float from = 0; from < length; from += 24) {
            const float to = std::min(from + 24, length), mx = x + wx * (from + to) / 2, my = y + wy * (from + to) / 2;
            const float rx = std::abs(wx) * (to - from) / 2 + std::abs(wy) * beyond, ry = std::abs(wy) * (to - from) / 2 + std::abs(wx) * beyond;
            for (int py = int(std::floor(my - ry)); py <= int(my + ry); py++) {
                float* const row = f.row(f.inside(py));
                for (int px = int(std::floor(mx - rx)); px <= int(mx + rx); px++) {
                    const float dx = float(px) + 0.5f - x, dy = float(py) + 0.5f - y, along = dx * wx + dy * wy, left = dx * wy - dy * wx;
                    if (along < from || along >= to) continue;
                    float& v = row[f.inside(px)];
                    const float lit = left * (light > 0 ? 1.0f : -1.0f), in = held(half - std::abs(left) + 0.5f);
                    if (lit < 0) v *= 1 - 0.55f * held(1 - (-lit - half) / 6);
                    if (in <= 0) continue;
                    const float place = lit / half - 0.35f, round = 1 - 0.55f * place * place, off = std::abs(along - knot);
                    const float ring = off < 1.5f ? 0.6f : off < 4 ? 1.15f : 1.0f;
                    const float crack = 1 - split * eased(1.2f, 0.2f, std::abs(left + 0.3f * half));
                    v = mixed(v, tone * round * crack * ring, in);
                }
            }
        }
    }
    return settled(std::move(f), 0.01f);
}

}  // namespace

std::span<const Maker> nature_grains() {
    static constexpr Maker all[] = {
        {{"grain-lawn", "Lawn"}, lawn, BIG},
        {{"grain-bark", "Bark"}, bark, BIG},
        {{"grain-moss", "Moss"}, moss, BIG},
        {{"grain-sand", "Sand"}, sand, BIG},
        {{"grain-soil", "Soil"}, soil, BIG},
        {{"grain-straw", "Straw"}, straw, BIG},
    };
    return all;
}

}  // namespace paint::formulas

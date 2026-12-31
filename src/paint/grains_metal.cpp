// Metal as light and shade: 0.5 leaves the paint as it is, brighter places go toward white and darker ones toward black. The light
// comes from the upper left, and a little more from above, so that things that lie along the other slant have two sides as well.
#include <algorithm>

#include "paint/makers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

constexpr int BIG = 2 * WIDE;
constexpr float LEFT = 0.6f, ABOVE = 0.8f;  // where the light comes from

// Calls what(number, across, down, i) for all of `to`. The two in the middle say how fast the heights rise to the right and down.
template <class F> void each_slope(const Field& high, Field& to, F what) {
    const int side = high.side;
    for (int y = 0; y < side; y++) {
        const float *const above = high.row(high.inside(y - 1)), *const here = high.row(y), *const below = high.row(high.inside(y + 1));
        float* const out = to.row(y);
        const size_t first = size_t(y) * size_t(side);
        auto one = [&](int x, int left, int right) {
            what(out[x], (here[right] - here[left]) / 2, (below[x] - above[x]) / 2, first + size_t(x));
        };
        one(0, side - 1, 1);
        for (int x = 1; x + 1 < side; x++) one(x, x - 1, x + 1);
        one(side - 1, side - 2, 0);
    }
}
// From any slope to one between -1 and 1.
inline float leaning(float s) { return s / std::sqrt(1 + s * s); }

// A number by chance for each pixel, from -1 to 1.
Field dust(uint32_t seed) {
    Field f(BIG);
    for (int y = 0; y < BIG; y++) {
        float* const row = f.row(y);
        for (int x = 0; x < BIG; x++) row[x] = sway(seed, uint32_t(x), Luck(uint32_t(y)));
    }
    return f;
}

// A scratch as thin as a pixel, a little bent, and weaker toward its ends.
void scratch(Field& f, float x, float y, double turns, float length, float bow, float much) {
    const Point way = heading(turns);
    const bool flat = std::abs(way.x) >= std::abs(way.y);
    const float main = float(flat ? way.x : way.y), rise = float(flat ? way.y : way.x) / main, middle = flat ? x : y, beside = flat ? y : x;
    const float half = std::abs(main) * length / 2;
    const int from = int(std::floor(middle - half)), to = int(std::floor(middle + half));
    for (int i = from; i <= to; i++) {
        const float off = float(i) + 0.5f - middle, t = off / (half + 1), end = 1 - t * t;
        const float at = beside + off * rise + bow * end - 0.5f, low = std::floor(at), part = at - low, strong = much * std::min(2 * end, 1.0f);
        const int one = f.inside(int(low)), next = f.inside(one + 1), along = f.inside(i);
        float &a = flat ? f.row(one)[along] : f.row(along)[one], &b = flat ? f.row(next)[along] : f.row(along)[next];
        a += strong * (1 - part);
        b += strong * part;
    }
}

// The same, but each pixel is mixed with those around it, so that it looks like sand and not like static.
Field sand(uint32_t seed) {
    Field f = dust(seed), out(BIG);
    for (int y = 0; y < BIG; y++) {
        const float *const above = f.row(f.inside(y - 1)), *const here = f.row(y), *const below = f.row(f.inside(y + 1));
        float* const row = out.row(y);
        for (int x = 0; x < BIG; x++) row[x] = here[x] + 0.42f * (above[x] + below[x]);
        const float first = row[0];
        float before = row[BIG - 1];
        for (int x = 0; x < BIG; x++) {
            const float now = row[x], next = x + 1 < BIG ? row[x + 1] : first;
            row[x] = now + 0.42f * (before + next);
            before = now;
        }
    }
    balance(out);
    return out;
}

Field settled(Field f, float lost) {
    settle(f, lost);
    return f;
}
// From 1 to 0 and back, once for each whole number, with soft turns.
inline float wave(float t) { return eased(std::abs((t - std::floor(t)) * 2 - 1)); }

// A belt has gone over the plate from side to side, and each of its grains has left a hair. All of them mirror the light from a
// slightly different side, so the edges of the broad bands of light are combed.
Field brushed_steel() {
    Dice dice(5101);
    Field hair(BIG);
    for (int i = 0; i < 60000; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), far = dice.roll(), strong = dice.roll(), lean = dice.swing(), sign = dice.roll();
        const float length = 12 + 300 * far * far * far * far, much = 0.2f + strong * strong * strong * strong * strong;
        scratch(hair, x, y, double(0.0015f * lean), length, 0, sign < 0.5f ? -much : much);
    }
    balance(hair);
    const Field slow = noise(2, 34, 4, 5102, BIG), soft = noise(2, 3, 2, 5103, BIG);
    Field f(BIG);
    each(f, [&](float& v, float x, float y, size_t i) {
        // Bands that stand almost upright, a wide one and two narrow ones.
        const float place = (x + 1) / 2 + (y + 1) / 2 + 0.014f * hair.at[i] + 0.03f * slow.at[i] + 0.05f * soft.at[i] + 2;
        v = 0.14f * wave(place) + 0.1f * wave(2 * place + 0.3f) + 0.1f * leaning(0.6f * hair.at[i]) + 0.03f * slow.at[i];
    });
    return settled(std::move(f), 0.003f);
}

// A hammer has left bowls side by side. Each place belongs to the bowl that is deepest there, so where two meet there is a ridge.
Field hammered() {
    constexpr int ACROSS = 23, MANY = 640;
    constexpr float CELL = float(BIG) / ACROSS;
    Dice dice(5201);
    Field high(BIG, 1e9f), gx(BIG), gy(BIG);
    for (int i = 0; i < MANY; i++) {
        const float x = dice.roll(), y = dice.roll(), deep = dice.roll(-2, 6), round = dice.roll(0.65f, 1.35f);
        // One in each cell, and the others anywhere.
        const Point at = i < ACROSS * ACROSS ? Point{(float(i % ACROSS) + x) * CELL, (float(i / ACROSS) + y) * CELL} : Point{x * BIG, y * BIG};
        const float bend = round / (2 * CELL * 0.6f);
        around(high, at, 1.75 * double(CELL), [&](float& v, float dx, float dy) {
            const float z = (dx * dx + dy * dy) * bend - deep;
            if (z >= v) return;
            const size_t here = size_t(&v - high.at.data());
            v = z, gx.at[here] = 2 * bend * dx, gy.at[here] = 2 * bend * dy;
        });
    }
    const Field wobble = noise(30, 30, 3, 5202, BIG), other = noise(30, 30, 3, 5203, BIG), grit = sand(5204);
    Field f(BIG);
    each_slope(high, f, [&](float& v, float across, float down, size_t i) {
        // The light of a lamp in each bowl. Slopes over a ridge do not count, or each ridge would have a white line.
        const float hx = gx.at[i] + 0.1f * wobble.at[i], hy = gy.at[i] + 0.1f * other.at[i];
        const float u = hx * LEFT + hy * ABOVE - 0.46f, w = hx * ABOVE - hy * LEFT, lamp = 1 - (u * u + 0.5f * w * w) / 0.075f;
        const float inner = held(1.3f - 2 * (std::abs(across - gx.at[i]) + std::abs(down - gy.at[i])));
        const float sx = across + 0.1f * wobble.at[i], sy = down + 0.1f * other.at[i], to = sx * LEFT + sy * ABOVE;
        const float shine = 0.1f * eased(-1.6f, 0.4f, lamp) + 0.34f * eased(0.2f, 0.75f, lamp) * inner;
        v = 0.42f + 0.4f * leaning(1.4f * to) - 0.1f * (sx * sx + sy * sy) + shine + 0.016f * grit.at[i];
    });
    return settled(std::move(f), 0.005f);
}

// Raised lozenges that lie along one slant and the other in turn. The light comes more from above here, so that both have a bright side.
Field tread_plate() {
    constexpr float CELL = 64, LONG = 39, WIDTH = 9, FLANK = 4.5f, X = 0.36f, Y = 0.93f;
    const Field wear = noise(9, 9, 5, 5301, BIG), grit = sand(5302);
    Field high(BIG), on(BIG), level(BIG), shade(BIG);
    // How far inside of a lozenge a place is, in pixels.
    auto inside = [](int px, int py) {
        const int x = px & (BIG - 1), y = py & (BIG - 1);
        const float dx = float(x % 64) + 0.5f - CELL / 2, dy = float(y % 64) + 0.5f - CELL / 2, sign = (x / 64 + y / 64) % 2 ? 1.0f : -1.0f;
        const float along = (dx * sign + dy) * 0.70711f / LONG, across = std::abs(dx - dy * sign) * 0.70711f;
        return WIDTH * (1 - along * along) - across;
    };
    for (int y = 0; y < BIG; y++)
        for (int x = 0; x < BIG; x++) {
            const float in = inside(x, y), flank = held(in / FLANK);
            on.row(y)[x] = held(in + 0.5f);
            level.row(y)[x] = eased(0.55f, 1, flank);
            high.row(y)[x] = 6 * eased(flank) + 0.09f * std::max(in, 0.0f);
            shade.row(y)[x] = eased(-3, 2, std::max(inside(x - 1, y - 3), inside(x - 3, y - 6)));
        }
    Field scratches(BIG);
    Dice dice(5303);
    for (int i = 0; i < 2600; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), far = dice.roll(), way = dice.roll(), strong = dice.roll(), sign = dice.roll();
        scratch(scratches, x, y, double(way), 10 + 150 * far * far * far, 0, (sign < 0.4f ? -1.0f : 1.0f) * (0.15f + strong * strong));
    }
    Field f(BIG);
    each_slope(high, f, [&](float& v, float across, float down, size_t i) {
        const float to = leaning(across * X + down * Y), light = (to > 0 ? 0.5f : 0.42f) * to - 0.2f * (1 - on.at[i]) * shade.at[i];
        const float worn = level.at[i] * (0.07f + 0.16f * held(0.5f + 0.35f * wear.at[i]));  // shoes have rubbed the tops bright
        v = 0.44f + light + worn + 0.045f * wear.at[i] + 0.022f * grit.at[i] + 0.12f * scratches.at[i];
    });
    return settled(std::move(f), 0.004f);
}

// Thick scale that has come off in places, one layer after the other. What was below it is fresh, and fine like powder.
Field rust() {
    const Field big = noise(5, 5, 6, 5401, BIG), torn = noise(26, 26, 5, 5411, BIG), stain = noise(13, 13, 4, 5441, BIG), grit = sand(5421);
    Field high(BIG), thick(BIG);
    each(high, [&](float& v, float, float, size_t i) {
        const float a = big.at[i] + 0.28f * torn.at[i], b = big.at[i] - 0.45f * torn.at[i];
        const float first = eased(-0.1f, 0.04f, a), second = eased(0.7f, 0.82f, b);
        const float crack = eased(0.07f, 0.02f, std::abs(stain.at[i] + 0.3f * torn.at[i]));
        thick.at[i] = first * (0.5f + 0.5f * second);
        v = 2.8f * first + 2.6f * second - 1.6f * crack * first + (0.35f + 0.9f * first) * torn.at[i] + (0.22f + 0.2f * first) * grit.at[i];
    });
    Dice dice(5402);
    for (int i = 0; i < 6500; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), size = dice.roll(), luck = dice.roll();
        const float radius = 2.5f + 10 * size * size * size * size, there = thick.get(int(x), int(y)), crowd = stain.get(int(x), int(y));
        if (luck > 0.12f + 0.9f * there * held(0.5f + 0.5f * crowd)) continue;
        around(high, {x, y}, radius, [&](float& v, float dx, float dy) {
            const float r = (dx * dx + dy * dy) / (radius * radius);
            if (r < 1) v += 0.42f * radius * (1 - r) * (0.4f + 0.6f * there);
        });
    }
    for (int i = 0; i < 4200; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), size = dice.roll(), luck = dice.roll();
        const float radius = 1.2f + 4.5f * size * size * size * size, there = big.get(int(x), int(y)), crowd = torn.get(int(x), int(y));
        if (luck > 0.3f + 0.2f * there + 0.3f * crowd) continue;
        around(high, {x, y}, radius + 1, [&](float& v, float dx, float dy) { v -= 1.2f * radius * eased(radius + 1, radius * 0.3f, far(dx, dy)); });
    }
    Field low = high;
    soften(low, 5, 5);
    Field f(BIG);
    each_slope(high, f, [&](float& v, float across, float down, size_t i) {
        const float to = leaning(0.75f * (across * LEFT + down * ABOVE)), over = high.at[i] - low.at[i];
        // It is dull, so light makes less of it than shade does.
        const float light = (to > 0 ? 0.2f : 0.42f) * to + 0.05f * std::min(over, 1.5f);
        v = 0.5f + light - 0.11f * thick.at[i] + 0.045f * std::min(stain.at[i], 0.8f) + 0.022f * grit.at[i];
    });
    return settled(std::move(f), 0.004f);
}

Field scratched() {
    const Field sheen = noise(2, 3, 2, 5501, BIG), dull = noise(12, 12, 5, 5511, BIG), grit = sand(5521);
    Field fine(BIG), deep(BIG);
    Dice dice(5502);
    for (int i = 0; i < 7000; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), far = dice.roll(), way = dice.roll(), strong = dice.roll(), sign = dice.roll();
        const float bow = 7 * dice.swing(), length = 10 + 330 * far * far * far * far, much = 0.1f + 0.8f * strong * strong * strong * strong;
        scratch(fine, x, y, double(way), length, bow * length / 300, sign < 0.4f ? -much : much);
    }
    // Something rough has rubbed here: many hairs that go almost the same way.
    for (int i = 0; i < 60; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), way = dice.roll(), length = dice.roll(40, 170);
        const float bow = 14 * dice.swing(), wide = dice.roll(6, 22);
        const Point to = heading(double(way));
        for (int k = 0; k < 16; k++) {
            const float off = wide * dice.swing(), along = 0.25f * length * dice.swing(), much = dice.roll(0.1f, 0.6f), part = dice.roll(0.3f, 1);
            const float px = x - float(to.y) * off + float(to.x) * along, py = y + float(to.x) * off + float(to.y) * along;
            const float turned = way + 0.004f * dice.swing();
            scratch(fine, px, py, double(turned), length * part, bow * part * part, much);
        }
    }
    // The deep ones are dark, and their far edge shines.
    for (int i = 0; i < 110; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), far = dice.roll(), way = dice.roll(), swing = dice.swing();
        const float strong = dice.roll(0.5f, 1), length = 20 + 260 * far * far, bow = 0.03f * length * swing;
        scratch(deep, x, y, double(way), length, bow, -1.5f * strong);
        scratch(deep, x + 0.6f, y + 0.8f, double(way), length * 0.9f, bow, -1.1f * strong);
        scratch(deep, x + 1.3f, y + 1.7f, double(way), length * 0.95f, bow, 1.5f * strong);
    }
    Field high(BIG);
    for (int i = 0; i < 46; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), size = dice.roll(), radius = 2.5f + 9 * size * size, wide = dice.roll(0.55f, 1);
        const Point to = heading(double(dice.roll()));
        around(high, {x, y}, double(radius), [&](float& v, float dx, float dy) {
            const float along = dx * float(to.x) + dy * float(to.y), across = (dy * float(to.x) - dx * float(to.y)) / wide;
            const float left = held(1 - (along * along + across * across) / (radius * radius));
            v -= 0.42f * radius * left * left;
        });
    }
    Field f(BIG);
    each_slope(high, f, [&](float& v, float across, float down, size_t i) {
        const float to = across * LEFT + down * ABOVE, spots = eased(0.5f, 1.7f, dull.at[i]);
        v = 0.5f + 0.025f * sheen.at[i] + 0.4f * leaning(1.2f * to) + (0.17f - 0.1f * spots) * fine.at[i] + 0.22f * deep.at[i] - 0.07f * spots +
            0.012f * dull.at[i] + 0.016f * grit.at[i];
    });
    return settled(std::move(f), 0.003f);
}

// Foil that was crumpled and laid flat again: flat faces of many sizes, with sharp folds between them.
Field foil() {
    Dice dice(5801);
    Field high(BIG);
    float much = 1;
    for (const int across : {9, 21, 50}) {
        const float cell = float(BIG) / float(across);
        Field low(BIG, 1e9f);
        for (int i = 0; i < across * across; i++) {
            const float x = dice.roll(), y = dice.roll(), turned = dice.roll(), steep = dice.roll(0.65f, 1.3f);
            const float off = dice.roll(-0.25f, 0.25f), narrow = dice.roll(0.6f, 1);
            const Point way = heading(double(turned)), at{(float(i % across) + x) * cell, (float(i / across) + y) * cell};
            const float wx = float(way.x) * steep, wy = float(way.y) * steep;
            // A tent with four sides. Further out it gets steep, so that it ends below others and not where the loop does.
            around(low, at, 2.3 * double(cell), [&](float& v, float dx, float dy) {
                const float tent = std::max(std::abs(dx * wx + dy * wy), narrow * std::abs(dy * wx - dx * wy));
                v = std::min(v, tent + off * cell + 2.5f * std::max(tent - 0.62f * cell, 0.0f));
            });
        }
        for (size_t i = 0; i < high.at.size(); i++) high.at[i] += much * low.at[i];
        much *= 0.62f;
    }
    const Field wobble = noise(40, 40, 2, 5802, BIG), other = noise(40, 40, 2, 5803, BIG);
    Field f(BIG);
    each_slope(high, f, [&](float& v, float across, float down, size_t i) {
        const float gx = across + 0.1f * wobble.at[i], gy = down + 0.1f * other.at[i];
        const float to = gx * LEFT + gy * ABOVE, beside = gx * ABOVE - gy * LEFT, u = to - 0.55f, w = to + 0.75f;
        const float lamp = 1 - (u * u + 0.5f * beside * beside) / 0.2f, window = 1 - (w * w + 0.4f * beside * beside) / 0.12f;
        v = 0.4f + 0.3f * leaning(1.3f * to) - 0.08f * leaning(beside) + 0.42f * eased(0, 0.9f, lamp) + 0.25f * eased(0, 0.9f, window);
    });
    return settled(std::move(f), 0.006f);
}

// The round head of a nail or a rivet on its washer, and its shadow to the lower right.
void head(Field& high, Field& shade, Point at) {
    around(shade, plus(at, {3, 4}), 12, [&](float& v, float dx, float dy) { v = std::max(v, 0.8f * eased(10, 5, far(dx, dy))); });
    around(shade, at, 8, [&](float& v, float dx, float dy) { v *= eased(6, 7.5f, far(dx, dy)); });
    around(high, at, 8, [&](float& v, float dx, float dy) {
        const float away = far(dx, dy);
        v += 1.5f * eased(7.5f, 6, away) + 4 * eased(4.5f, 0.5f, away);
    });
}

// Sheets of a roof with waves that go down. Each lies on the next one below, nails hold it, and rain has left streaks under them.
Field corrugated() {
    constexpr int WAVES = 22, SHEETS = 4;
    constexpr float WAVE = float(BIG) / WAVES, SHEET = float(BIG) / SHEETS, APART = 6;
    const Field streaks = noise(170, 2, 3, 5951, BIG), cloud = noise(6, 9, 4, 5961, BIG), grit = sand(5981);
    Field high(BIG), shade(BIG), rain(BIG), gleam(BIG), dark(BIG);
    for (int y = 0; y < BIG; y++) {
        const int sheet = y * SHEETS / BIG;
        const float below = float(y) + 0.5f - float(sheet) * SHEET, above = SHEET - below;
        for (int x = 0; x < BIG; x++) {
            const size_t i = size_t(y) * BIG + size_t(x);
            // No two sheets lie quite the same.
            const float place = (float(x) + 0.5f + APART * float(sheet)) / WAVE, turn = place - std::floor(place);
            const float crest = std::abs(turn * 2 - 1);
            high.at[i] = 13 * eased(crest) + 0.05f * grit.at[i];
            // Each crest shines along its left side, and throws a shadow to the right that ends sharply in the valley.
            gleam.at[i] = eased(6, 0.5f, std::abs(turn - 0.84f) * WAVE);
            dark.at[i] = eased(0.04f, 0.2f, turn) * eased(0.6f, 0.55f, turn) * (1 - 0.5f * eased(0.2f, 0.6f, turn));
            // The end of the sheet above throws a shadow, and a longer one into the valleys. Its rim shines.
            const float reach = 5 + 11 * (1 - crest);
            shade.at[i] = eased(reach, 0.5f * reach, below) + 0.15f * eased(70, 0, below) - 0.6f * eased(2.6f, 1.2f, above);
        }
    }
    Dice dice(5991);
    for (int i = 0; i < SHEETS * WAVES / 2; i++) {
        const int sheet = i / (WAVES / 2);
        const float x = float(i % (WAVES / 2) * 2 + 1) * WAVE - APART * float(sheet), y = (float(sheet) + 0.93f) * SHEET;
        const Point at{double(x), double(y)};
        for (int k = 0; k < 14; k++) {
            const float off = dice.roll(-5, 5), far = dice.roll(), length = 20 + 110 * far * far;
            scratch(rain, x + off, y + length / 2, 0.25, length, 0, 0.3f);
        }
        around(gleam, at, 8, [&](float& v, float dx, float dy) { v *= eased(6, 7.5f, far(dx, dy)); });
        head(high, shade, at);
    }
    Field f(BIG);
    each_slope(high, f, [&](float& v, float across, float down, size_t i) {
        const float to = leaning(1.2f * (across * 0.8f + down * 0.6f)), bright = held(0.55f + 0.4f * cloud.at[i] + 0.25f * streaks.at[i]);
        v = 0.5f + 0.24f * to + 0.3f * bright * gleam.at[i] - 0.27f * dark.at[i] - 0.4f * shade.at[i] - 0.22f * std::min(rain.at[i], 1.0f) +
            0.025f * streaks.at[i] + 0.03f * cloud.at[i] + 0.012f * grit.at[i];
    });
    // The picture begins in the middle of a sheet, and not where one ends.
    std::rotate(f.at.begin(), f.at.begin() + BIG / SHEETS / 2 * BIG, f.at.end());
    return settled(std::move(f), 0.002f);
}

// Plates of a hull or a boiler, laid like bricks, with rivets along their sides. Dirt has gathered in the gaps and under the rivets.
Field riveted_plates() {
    constexpr int ACROSS = 4, ROWS = 6;
    constexpr float WIDTH = float(BIG) / ACROSS, HEIGHT = float(BIG) / ROWS, IN = 15;
    const Field grime = noise(8, 8, 6, 5951, BIG), stain = noise(60, 6, 4, 5952, BIG), grit = sand(5953);
    Field high(BIG), shade(BIG), rain(BIG), scratches(BIG), f(BIG);
    for (int y = 0; y < BIG; y++) {
        const int row = y * ROWS / BIG;
        const float below = float(y) + 0.5f - float(row) * HEIGHT;
        for (int x = 0; x < BIG; x++) {
            const size_t i = size_t(y) * BIG + size_t(x);
            const float place = (float(x) + 0.5f) / WIDTH + 0.5f * float(row % 2), plate = std::floor(place), along = (place - plate) * WIDTH;
            const float side = std::min(std::min(along, WIDTH - along), std::min(below, HEIGHT - below));
            high.at[i] = 3.5f * eased(1, 4, side) + 0.05f * grit.at[i];
            shade.at[i] = eased(2.2f, 0.8f, side);
            // Each plate leans a little another way. So one is brighter than the next.
            const uint32_t number = uint32_t(row * ACROSS + int(plate) % ACROSS);
            const float lean = sway(5954, number, Luck::Size), slant = sway(5954, number, Luck::Angle);
            f.at[i] = 0.07f * lean + 0.06f * slant * (along / WIDTH - 0.5f) - 0.09f * (below / HEIGHT - 0.5f) - 0.09f * eased(26, 3, side);
        }
    }
    Dice dice(5955);
    for (int i = 0; i < 2200; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), far = dice.roll(), way = dice.roll(), strong = dice.roll(), sign = dice.roll();
        scratch(scratches, x, y, double(way), 8 + 130 * far * far * far, 0, (sign < 0.4f ? -1.0f : 1.0f) * (0.15f + 0.8f * strong * strong * strong));
    }
    for (int i = 0; i < ROWS * ACROSS * 16; i++) {
        // Each plate has 16: six along its upper side, six along the lower one, and two more on the left and on the right.
        const int row = i / 16 / ACROSS, k = i % 16;
        const int column = k < 12 ? k % 6 : k % 2 * 5, line = k < 12 ? k / 6 * 3 : k / 2 - 5;
        const float x = (float(i / 16 % ACROSS) - 0.5f * float(row % 2)) * WIDTH + IN + float(column) / 5 * (WIDTH - 2 * IN);
        const float y = float(row) * HEIGHT + IN + float(line) / 3 * (HEIGHT - 2 * IN);
        for (int n = 0; n < 5; n++) {
            const float off = dice.roll(-4, 4), far = dice.roll(), length = 10 + 60 * far * far;
            scratch(rain, x + off, y + 3 + length / 2, 0.25, length, 0, 0.35f);
        }
        head(high, shade, {double(x), double(y)});
    }
    each_slope(high, f, [&](float& v, float across, float down, size_t i) {
        const float to = leaning(1.1f * (across * LEFT + down * ABOVE)), gleam = held(1 - 14 * (to - 0.45f) * (to - 0.45f));
        v += 0.5f + 0.4f * to + 0.14f * gleam - 0.42f * shade.at[i] - 0.16f * std::min(rain.at[i], 1.0f) + 0.045f * grime.at[i] +
             0.03f * stain.at[i] + 0.09f * scratches.at[i] + 0.012f * grit.at[i];
    });
    return settled(std::move(f), 0.003f);
}

// A fence of wires that go down in zigzag, and each hangs in the next one. There is nothing between them. That is black here, and the
// wires are not, so a brush can cut the holes out.
Field wire_fence() {
    constexpr float APART = 32, HALF_WIRE = 3.1f, HOOK = 2.6f;  // how far one is from the next, and how far they reach over each other
    const Field worn = noise(60, 60, 3, 5901, BIG);
    Field f(BIG);
    for (int y = 0; y < BIG; y++) {
        // Where a wire is in its zigzag: 1 at its corner on one side, and -1 on the other. The corners are round.
        const float turn = (float(y) + 0.5f) / (2 * APART), part = turn - std::floor(turn), zig = std::abs(part - 0.5f) * 4 - 1;
        const float bend = std::max(std::abs(zig) - 0.88f, 0.0f), swing = zig < 0 ? zig + 3 * bend * bend : zig - 3 * bend * bend;
        const float way = part < 0.5f ? 1.0f : -1.0f;
        const bool even_in_front = part < 0.25f || (part >= 0.5f && part < 0.75f);
        for (int x = 0; x < BIG; x++) {
            const int nearest = int(std::floor((float(x) + 0.5f) / APART));
            float& v = f.row(y)[x];
            for (int k = nearest - 1; k <= nearest + 1; k++) {
                const float side = k % 2 == 0 ? 1.0f : -1.0f, middle = (float(k) + 0.5f) * APART + side * swing * (APART / 2 + HOOK);
                const float t = (float(x) + 0.5f - middle) * 0.70711f / HALF_WIRE;
                if (std::abs(t) >= 1 || (v > 0 && (side > 0) != even_in_front)) continue;
                // It leans to one side or to the other here, and the light comes from the upper left.
                const bool steep = side * way < 0;
                const float day = steep ? -0.95f * t : 0.3f * t, off = t + (steep ? 0.4f : -0.1f), gleam = held(1 - 4 * off * off);
                const float light = 0.16f + 0.3f * std::sqrt(1 - t * t) + 0.3f * day + 0.4f * gleam * gleam + 0.06f * worn.get(x, y);
                v = held((1 - std::abs(t)) * HALF_WIRE + 0.2f) * (0.16f + 0.84f * held(light));
            }
        }
    }
    return f;
}

// Things that a brush drags along under its tip. The middle of the stroke is at the first row, and the sides of the stroke are where
// the picture is cut in half. Along the stroke nothing changes, or it comes again with the next piece that the brush lays.

// How far a row is from the middle of the stroke, from -1 to 1.
inline float beside(int y) { return (float((y + WIDE / 2) % WIDE) + 0.5f) / (WIDE / 2.0f) - 1; }
// Hairs along the stroke: a number for each row.
std::vector<float> rows(uint32_t seed) {
    std::vector<float> out;
    for (int y = 0; y < WIDE; y++) {
        const float slow = sway(seed, uint32_t(y / 6), Luck::Size), fast = sway(seed, uint32_t(y), Luck::Height);
        out.push_back(0.5f * slow + 0.6f * fast * fast * fast);
    }
    return out;
}

// A pipe that mirrors a bright sky, a dark horizon and a little of the ground. In the middle is the opening at its end, as wide as that of
// the tip "Open tube".
Field pipe() {
    constexpr float OPEN = 0.3f, HIGH = 0.97f;
    const std::vector<float> hair = rows(5601);
    Field f;
    for (int y = 0; y < WIDE; y++) {
        const float t = beside(y) / HIGH, front = std::sqrt(std::max(1 - t * t, 0.0f));
        const float gleam = eased(0.3f, 0, std::abs(t + 0.36f)), sky = 0.2f + 0.5f * eased(-1.05f, -0.55f, t) - 0.52f * eased(-0.2f, 0.55f, t);
        const float ground = 0.3f * eased(0.5f, 0.8f, t) * eased(1, 0.86f, t);
        const float outside = sky + 0.42f * gleam * gleam + ground - 0.12f * (1 - front) + 0.035f * hair[size_t(y)];
        for (int x = 0; x < WIDE; x++) {
            const float across = beside(x) / OPEN, away = far(across, t);
            // Light falls through the opening onto the far side of the wall.
            const float inside = 0.03f + 0.3f * eased(0.1f, 1.1f, 0.75f * t + 0.45f * across);
            // The edge is lost toward the sides of the pipe, or it would show as thin lines on the outside of a bend.
            const float edge = mixed(outside, 0.78f - 0.16f * t - 0.1f * across, eased(0.1f, 0.5f, front));
            f.row(y)[x] = mixed(mixed(inside, edge, eased(0.78f, 0.81f, away)), outside, eased(0.985f, 1.01f, away));
        }
    }
    return settled(std::move(f), 0.002f);
}

// How bright steel is that faces some way: a day side to the upper left with a gleam in it, and a dark one.
inline float steel(float nx, float ny, float nz) {
    const float k = 1 / std::sqrt(nx * nx + ny * ny + nz * nz);
    float gleam = held((0.875f * nz - 0.24f * nx - 0.42f * ny) * k);
    for (int i = 0; i < 4; i++) gleam *= gleam;
    return 0.36f - 0.36f * (0.42f * nx + 0.74f * ny - 0.53f * nz) * k + 0.5f * gleam;
}

// A rope of steel. Its strands wind around each other, so each is seen as an S, and each has wires of its own.
Field cable() {
    constexpr float STRANDS = 4, LEAN = 1.25f;  // so many are in the picture, and so far one goes from its middle to its end, in halves of it
    const Field worn = noise(30, 30, 3, 6301);
    Field f;
    for (int y = 0; y < WIDE; y++) {
        const float t = beside(y) / 0.98f, front = std::sqrt(std::max(1 - t * t, 0.0f)), turn = float(turns_of({double(front), double(t)})) * 4;
        for (int x = 0; x < WIDE; x++) {
            const float place = (float(x) + 0.5f) / WIDE * STRANDS + turn * LEAN * STRANDS / 2 + 8, part = (place - std::floor(place)) * 2 - 1;
            // How the strand is turned to the light: around itself, and around the rope.
            const float nx = part * 0.8f, ny = t * 0.85f + part * 0.5f;
            const float nz = 0.12f + std::sqrt(std::max(1 - part * part, 0.0f)) * (0.3f + 0.7f * front);
            const float wire = part * 2.5f + 0.5f, wires = std::abs(wire - std::floor(wire) - 0.5f) * 2;
            const float groove = eased(0.75f, 1, std::abs(part)), side = eased(0.88f, 1, std::abs(t));
            f.row(y)[x] = steel(nx, ny, nz) - 0.16f * eased(0.55f, 1, wires) - 0.3f * groove - 0.25f * side + 0.03f * worn.get(x % (WIDE / 4), y);
        }
    }
    return settled(std::move(f), 0.003f);
}

}  // namespace

std::span<const Maker> metal_grains() {
    static constexpr Maker all[] = {
        {{"grain-brushed-steel", "Brushed steel"}, brushed_steel, 2 * WIDE},
        {{"grain-rust", "Rust"}, rust, 2 * WIDE},
        {{"grain-hammered", "Hammered metal"}, hammered, 2 * WIDE},
        {{"grain-tread-plate", "Tread plate"}, tread_plate, 2 * WIDE},
        {{"grain-scratched", "Scratched metal"}, scratched, 2 * WIDE},
        {{"grain-foil", "Crumpled foil"}, foil, 2 * WIDE},
        {{"grain-corrugated", "Corrugated iron"}, corrugated, 2 * WIDE},
        {{"grain-riveted-plates", "Riveted plates"}, riveted_plates, 2 * WIDE},
        {{"grain-wire-fence", "Wire fence"}, wire_fence, 2 * WIDE},
        {{"grain-pipe", "Pipe"}, pipe},
        {{"grain-cable", "Steel cable"}, cable},
    };
    return all;
}

}  // namespace paint::formulas

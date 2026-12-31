// The grains that come with the app. They go on over their sides without a seam. The brightest places take paint first.
//
// All of them go from black to white and have a mean of a half. So a grain shows at a low depth already, and at full depth it
// leaves half of the paint. Most have a spread between 0.18 and 0.26. Lines are clearer, with about 0.39. Halftone dots and crossed
// lines have as much of each gray. So with "Hard mix" they cover as much of an area as the paint is strong: weak paint leaves
// points and thin lines, and they grow with it.
#include "paint/makers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

Field settled(Field f, float lost) {
    settle(f, lost);
    return f;
}
// Without all that is wider than so many pixels. Big spots would show where the picture begins again.
Field flattened(Field f, double wide) {
    Field big = f;
    soften(big, wide, wide);
    f = sum({{1, std::move(f)}, {-1, big}});
    balance(f);
    return f;
}
// A surface with light on it that comes from the upper left. What is high is brighter as well.
Field lit(const Field& high, float much) {
    Field light(high.side);
    for (int y = 0; y < high.side; y++)
        for (int x = 0; x < high.side; x++) light.row(y)[x] = high.get(x + 1, y + 1) - high.get(x - 1, y - 1);
    balance(light);
    return sum({{1, high}, {much, light}});
}
// Twice as big, so that the shapes in it come again later. Each place takes its number from about `by` pixels of the small one away.
Field twice(const Field& f, const Field& dx, const Field& dy, float by) {
    Field out(2 * f.side);
    for (int y = 0; y < out.side; y++)
        for (int x = 0; x < out.side; x++) {
            const float px = float(x) / 2 + by * dx.get(x, y), py = float(y) / 2 + by * dy.get(x, y);
            const float left = std::floor(px), top = std::floor(py);
            const int ix = int(left), iy = int(top);
            const float above = mixed(f.get(ix, iy), f.get(ix + 1, iy), px - left);
            const float below = mixed(f.get(ix, iy + 1), f.get(ix + 1, iy + 1), px - left);
            out.row(y)[x] = mixed(above, below, py - top);
        }
    return out;
}
// Short hairs that lie across each other.
Field hairs(int many, float least, float most, float thin, float thick, uint32_t seed) {
    Dice dice(seed);
    Field f;
    for (int i = 0; i < many; i++) {
        const float x = dice.roll(0, WIDE), y = dice.roll(0, WIDE), length = dice.roll(least, most), bend = 0.03f * dice.swing();
        const float wide = dice.roll(thin, thick), strength = dice.roll(0.1f, 1);
        Point at{x, y};
        float turns = dice.roll();
        for (float gone = 0; gone < length; gone += 8) {
            const Point next = plus(at, times(heading(turns), 8));
            line(f, {at, wide, strength}, {next, wide, strength});
            at = next;
            turns += bend;
        }
    }
    balance(f);
    return f;
}

// Paper

Field fine_paper() {
    const Field high = sum({{1, bumps(1.1, 1.1, 1001)}, {0.7f, bumps(2.2, 2.2, 1002)}, {0.6f, hairs(2600, 10, 30, 1, 2, 1003)}});
    return settled(flattened(lit(high, 0.7f), 14), 0.015f);
}

Field drawing_paper() {
    const Field tooth = sum({{1, bumps(2.2, 2.2, 1011)}, {0.6f, bumps(1.1, 1.1, 1012)}, {0.5f, bumps(4.5, 4.5, 1013)}});
    return settled(flattened(lit(sum({{1, tooth}, {0.4f, hairs(1800, 16, 48, 1.4f, 3, 1014)}}), 0.7f), 20), 0.015f);
}

Field rough_paper() {
    const Field big = sum({{1, bumps(4.5, 4.5, 1021)}, {0.5f, bumps(9, 9, 1024)}});
    const Field small = sum({{1, bumps(2.2, 2.2, 1022)}, {0.8f, bumps(1, 1, 1023)}});
    return settled(flattened(lit(sum({{1, big}, {0.7f, small}}), 0.75f), 30), 0.015f);
}

// Round hills with narrow valleys between them.
Field cold_press() {
    const Cells c = cells(26, 2031);
    Field hills;
    each(hills, [&](float& v, float, float, size_t i) { v = -c.first.at[i] * c.first.at[i]; });
    hills = bent(hills, noise(20, 20, 2, 2032), noise(20, 20, 2, 2033), 2.5f);
    soften(hills, 1.8, 1.8);
    balance(hills);
    return settled(flattened(lit(sum({{1, hills}, {0.6f, bumps(5, 5, 2034)}, {0.2f, bumps(1.2, 1.2, 2035)}}), 0.7f), 26), 0.015f);
}

// The wires of the sieve have left lines close together, and a few that go down.
Field laid_paper() {
    const Field drift = noise(4, 4, 2, 1121), tooth = lit(sum({{1, bumps(1.4, 1.1, 1122)}, {0.6f, bumps(4, 2.2, 1123)}}), 0.6f);
    constexpr float LINES = 64, CHAINS = 4;
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float down = (y + 1) / 2 * LINES + 0.1f * drift.at[i], beside = (down - std::floor(down)) * 2 - 1;
        const float across = (x + 1) / 2 * CHAINS + 0.006f * drift.at[i] + 0.5f, off = std::abs((across - std::floor(across)) * 2 - 1);
        v = 1 - 1.6f * beside * beside + 0.4f * tooth.at[i] - 0.7f * eased(0.06f, 0.015f, off);
    });
    return settled(std::move(f), 0.015f);
}

// The same on a picture that is twice as big.
Field enlarged(const Field& f) {
    Field out(2 * f.side);
    // The nearest place of the small picture is i / 2. This is the second nearest one.
    auto beside = [&](int i) { return f.inside(i % 2 == 0 ? i / 2 - 1 : i / 2 + 1); };
    std::vector<float> mix(size_t(f.side), 0);
    for (int y = 0; y < out.side; y++) {
        const float *const near = f.row(y / 2), *const next = f.row(beside(y));
        for (int x = 0; x < f.side; x++) mix[size_t(x)] = 0.75f * near[x] + 0.25f * next[x];
        for (int x = 0; x < out.side; x++) out.row(y)[x] = 0.75f * mix[size_t(x / 2)] + 0.25f * mix[size_t(beside(x))];
    }
    return out;
}
// The tooth of a sketchbook: bumps close together, without hairs or dents that would catch the eye in a shaded area. Such
// areas are big, so it is also far until it begins again. That makes a big picture, so the wide bumps are made on a small one,
// which takes half the time and looks the same.
Field sketch_paper() {
    const Field big = enlarged(flattened(sum({{1, bumps(1.15, 1.15, 1031)}, {0.5f, bumps(2.3, 2.3, 1032)}}), 9));
    Field small(big.side);
    for (int y = 0; y < small.side; y++)
        for (int x = 0; x < small.side; x++) small.row(y)[x] = sway(1033, uint32_t(x), Luck(uint32_t(y)));
    soften(small, 0.9, 0.9);
    balance(small);
    return settled(lit(sum({{1.1f, big}, {0.9f, small}}), 0.75f), 0.015f);
}

// Cloth

// From 1 to -1 and back over two threads.
float wave(float t) {
    const float half = t / 2 - std::floor(t / 2);
    return 1 - 2 * eased(1 - std::abs(half - 0.5f) * 2);
}
// How high a cloth is whose threads go over and under each other. Places are in threads. How much of its room a thread fills
// is `thick_across` for those that go across, and `thick_down` for the others.
float cloth(float x, float y, float thick_across, float thick_down) {
    const float row = std::floor(y), column = std::floor(x);
    const float beside_across = ((y - row) * 2 - 1) / thick_across, beside_down = ((x - column) * 2 - 1) / thick_down;
    const float across = std::sqrt(std::max(1 - beside_across * beside_across, 0.0f)) + 0.4f * wave(x - 0.5f + row);
    const float down = std::sqrt(std::max(1 - beside_down * beside_down, 0.0f)) - 0.4f * wave(y - 0.5f + column);
    return std::max(across, down);
}

Field canvas() {
    const Field dx = noise(10, 10, 2, 1101), dy = noise(10, 10, 2, 1102), across = bumps(7, 0.8, 1103), down = bumps(0.8, 7, 1104);
    constexpr int THREADS = 32;
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float tx = (x + 1) / 2 * THREADS + 0.07f * dx.at[i] + 1, ty = (y + 1) / 2 * THREADS + 0.07f * dy.at[i] + 1;
        const float one = chance(1106, uint32_t(ty) % THREADS, Luck::Height), other = chance(1106, uint32_t(tx) % THREADS, Luck::Width);
        v = cloth(tx, ty, 0.82f + 0.2f * one, 0.82f + 0.2f * other) + 0.05f * across.at[i] + 0.05f * down.at[i];
    });
    balance(f);
    return settled(lit(f, 0.5f), 0.012f);
}

Field linen() {
    // The threads are thick here and thin there.
    const Field across = sum({{1, bumps(60, 1.6, 1111)}, {0.5f, bumps(9, 0.9, 1112)}});
    const Field down = sum({{1, bumps(1.6, 60, 1113)}, {0.5f, bumps(0.9, 9, 1114)}});
    const Field dx = noise(24, 3, 2, 1115), dy = noise(3, 24, 2, 1116);
    constexpr int THREADS = 64;
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float tx = (x + 1) / 2 * THREADS + 0.22f * dx.at[i], ty = (y + 1) / 2 * THREADS + 0.22f * dy.at[i];
        v = cloth(tx, ty, 0.9f + 0.18f * across.at[i], 0.9f + 0.18f * down.at[i]) + 0.12f * across.at[i] + 0.12f * down.at[i];
    });
    balance(f);
    return settled(flattened(lit(f, 0.5f), 30), 0.012f);
}

Field felt() {
    const Field high = sum({{1, hairs(1500, 40, 130, 1.2f, 3.2f, 1131)}, {0.35f, bumps(1, 1, 1132)}});
    return settled(flattened(lit(high, 0.6f), 30), 0.012f);
}

// Stone and wood

Field concrete() {
    Field f = sum({{1, bumps(0.9, 0.9, 1201)}, {0.7f, bumps(2.2, 2.2, 1202)}, {0.7f, bumps(12, 12, 1203)}});
    // Air has left holes in it.
    Dice dice(1204);
    for (int i = 0; i < 900; i++) {
        const float x = dice.roll(0, WIDE), y = dice.roll(0, WIDE), big = dice.roll(), radius = 1.6f + 8 * big * big * big * big * big * big * big;
        around(f, {x, y}, radius, [&](float& v, float dx, float dy) { v -= (3.5f + 0.2f * radius) * eased(radius, radius * 0.4f, far(dx, dy)); });
    }
    balance(f);
    return settled(flattened(lit(f, 0.7f), 30), 0.012f);
}

// Strokes of a trowel, one over the other. Each is a little tilted, so that it leaves a ridge along one of its edges.
Field plaster() {
    Dice dice(42211);
    Field f;
    for (int i = 0; i < 1600; i++) {
        const float x = dice.roll(0, WIDE), y = dice.roll(0, WIDE), half_long = dice.roll(13, 35), half_wide = dice.roll(5, 13);
        const float high = 0.4f * dice.swing(), tilt = dice.roll(0.3f, 1.2f);
        const Point way = heading(dice.roll());
        const float wx = float(way.x), wy = float(way.y), more = std::max(std::abs(wx), std::abs(wy)), less = std::min(std::abs(wx), std::abs(wy));
        around(f, {x, y}, half_long * more + half_wide * less, [&](float& v, float dx, float dy) {
            const float along = dx * wx + dy * wy, across = dy * wx - dx * wy;
            const float in = std::min(half_long - std::abs(along), half_wide - std::abs(across));
            v = mixed(v, high + tilt * across / half_wide, eased(0, 4.5f, in));
        });
    }
    f = twice(f, noise(9, 9, 4, 42212), noise(9, 9, 4, 42213), 2.5f);
    balance(f);
    const Field fine = sum({{1, bumps(1, 1, 42214)}, {0.7f, bumps(3, 3, 42215)}});
    for (int y = 0; y < f.side; y++)
        for (int x = 0; x < f.side; x++) f.row(y)[x] += 0.16f * fine.get(x, y);
    return settled(flattened(lit(f, 0.6f), 30), 0.015f);
}

// The rings of a tree, cut along the trunk. Each one is light for long and gets dark at its end. It has fibers of its own, so they
// do not show that they come from a smaller picture. There may be knots, where branches have grown.
Field boards(int knots) {
    constexpr int BIG = 2 * WIDE, RINGS = 44;
    const Field slow = noise(1, 3, 2, 1221, BIG), wobble = noise(5, 52, 3, 1222, BIG), pores = bumps(9, 0.7, 1225);
    const Field fibers = sum({{1, bumps(26, 0.8, 1223)}, {0.7f, bumps(70, 1.8, 1224)}});
    Field rings(BIG), core(BIG);
    each(rings, [&](float& v, float, float y, size_t i) { v = (y + 1) / 2 * RINGS + 0.8f * slow.at[i] + 0.05f * wobble.at[i] + 2 * RINGS; });
    Dice dice(1228);
    for (int i = 0; i < knots; i++) {
        const float x = (float(i) + 0.5f) / float(knots) * BIG, y = float(i * 5 % 13) / 13 * BIG + 20 * dice.swing(), big = dice.roll(9, 20);
        const float high = (i % 2 ? 1.0f : -1.0f) * dice.roll(1.4f, 2.4f);
        around(rings, {x, y}, big * 9, [&](float& v, float dx, float dy) {
            const float left = held(1 - far(dx / 2, dy) / big / 3.4f);
            v += high * left * left * (1 + 2.2f * left);
        });
        around(core, {x, y}, big * 2, [&](float& v, float dx, float dy) { v = eased(1, 0.3f, far(dx / 1.4f, dy) / big); });
    }
    Field f(BIG);
    for (int y = 0; y < BIG; y++)
        for (int x = 0; x < BIG; x++) {
            const float ring = rings.get(x, y), part = ring - std::floor(ring), end = part * part * part * part * part * eased(1, 0.9f, part);
            const uint32_t mine = uint32_t(ring) % RINGS;
            const float strong = 0.45f + 0.75f * chance(1226, mine, Luck::Size);
            const int along = x + int(chance(1227, mine, Luck::Size) * WIDE);
            const float hollow = eased(1.5f, 2.3f, pores.get(along, y));
            f.row(y)[x] = -3 * end * strong + 0.42f * fibers.get(along, y) - 0.8f * hollow - 1.6f * core.get(x, y);
        }
    return settled(std::move(f), 0.012f);
}
Field wood() { return boards(0); }
Field knotty_wood() { return boards(5); }

// Round stones side by side, some lighter than others.
Field cobblestones() {
    constexpr int ACROSS = 18, NEAR = 15;  // stones in the picture that is made twice as big, and those that may be next to a place
    struct Near { float x[NEAR], y[NEAR], tone[NEAR]; };
    std::vector<Near> all(ACROSS * ACROSS);
    for (int i = 0; i < ACROSS * ACROSS * NEAR; i++) {
        const int k = i % NEAR, cell = i / NEAR, column = cell % ACROSS + k % 5 - 2, row = cell / ACROSS + k / 5 - 1;
        const auto cx = uint32_t(column + ACROSS) % ACROSS, cy = uint32_t(row + ACROSS) % ACROSS;
        all[size_t(cell)].x[k] = float(column) + (cy % 2 ? 0.75f : 0.25f) + 0.36f * sway(1241, cx, Luck(cy));
        all[size_t(cell)].y[k] = float(row) + 0.5f + 0.36f * sway(1242, cx, Luck(cy));
        all[size_t(cell)].tone[k] = chance(1247, cx, Luck(cy));
    }
    // How deep a place is inside of its stone, in cells. It is as far as the middle line to each neighbor, and near ones go
    // together, so the corners are round.
    Field deep, tones;
    each(deep, [&](float& v, float x, float y, size_t i) {
        const float px = (x + 1) / 2 * ACROSS, py = (y + 1) / 2 * ACROSS;
        const Near& near = all[size_t(int(py) * ACROSS + int(px))];
        float away[NEAR];
        int mine = 0;
        for (int k = 0; k < NEAR; k++) away[k] = (near.x[k] - px) * (near.x[k] - px) + (near.y[k] - py) * (near.y[k] - py);
        for (int k = 1; k < NEAR; k++) mine = away[k] < away[mine] ? k : mine;
        float sum = 0;
        for (int k = 0; k < NEAR; k++) {
            const float dx = near.x[k] - near.x[mine], dy = near.y[k] - near.y[mine], further = away[k] - away[mine];
            const float part = 4 * (dx * dx + dy * dy) / std::max(further * further, 1e-6f);  // 1 / (the way to that line)²
            sum += part * part;
        }
        v = 1 / std::sqrt(std::sqrt(sum));
        tones.at[i] = near.tone[mine];
    });
    // Their outlines are not quite even, and their tops are rough.
    const Field wx = noise(24, 24, 2, 1243), wy = noise(24, 24, 2, 1244), rough = sum({{1, bumps(1.3, 1.3, 1245)}, {0.8f, bumps(5, 5, 1246)}});
    const Field in = twice(deep, wx, wy, 0.9f), tone = twice(tones, wx, wy, 0.9f);
    Field high(in.side), f(in.side);
    for (int y = 0; y < f.side; y++)
        for (int x = 0; x < f.side; x++) {
            const float dome = held((in.get(x, y) - 0.04f) / 0.32f);
            high.row(y)[x] = eased(0.035f, 0.11f, in.get(x, y)) * (0.5f + 0.5f * dome * (2 - dome) + 0.02f * rough.get(x, y));
        }
    for (int y = 0; y < f.side; y++)
        for (int x = 0; x < f.side; x++) {
            const float light = std::min(std::max(high.get(x + 2, y + 2) - high.get(x - 2, y - 2), -0.2f), 0.2f);
            f.row(y)[x] = 0.75f * high.get(x, y) + 0.38f * eased(0.035f, 0.11f, in.get(x, y)) * tone.get(x, y) + 0.5f * light;
        }
    return settled(std::move(f), 0.012f);
}

// Noise

Field fine_noise() { return settled(bumps(0.6, 0.6, 1301), 0.03f); }
Field coarse_noise() { return settled(sum({{1, bumps(2.6, 2.6, 1311)}, {0.25f, bumps(0.8, 0.8, 1312)}}), 0.04f); }
// The same, but turned by an eighth. It still goes on without a seam.
Field turned(const Field& f) {
    Field out(f.side);
    for (int y = 0; y < f.side; y++)
        for (int x = 0; x < f.side; x++) out.row(y)[x] = f.get(x + y, y - x);
    return out;
}
// Twice as big as most, because big shapes show soon that they come again. Hills that lie in rows across and down would
// show as well, so half of them are turned. With this seed no place stands out.
Field clouds() { return settled(sum({{1, noise(10, 10, 6, 4280, 2 * WIDE)}, {1, turned(noise(7, 7, 3, 4290, 2 * WIDE))}}), 0.01f); }

// Marks

Field bristle_streaks() {
    const Field hair = sum({{1, bumps(80, 0.9, 1401)}, {0.8f, bumps(60, 2.6, 1402)}, {0.4f, bumps(12, 0.7, 1403)}});
    return settled(flattened(hair, 16), 0.02f);
}

Field sponge() {
    Field f = holes({11, 24, 52}, 0.44f, 1411);
    each(f, [&](float& v, float, float, size_t) { v = eased(-7, 5, v); });
    f = bent(f, noise(12, 12, 3, 1445), noise(12, 12, 3, 1446), 2.5f);
    balance(f);
    return settled(flattened(lit(sum({{1, f}, {0.3f, bumps(1.3, 1.3, 1447)}}), 0.35f), 40), 0.012f);
}

Field halftone() {
    constexpr int DOTS = 32;
    Field f;
    each(f, [&](float& v, float x, float y, size_t) {
        const float across = (x + 1) / 2 * DOTS, down = (y + 1) / 2 * DOTS, shift = int(down) % 2 == 1 ? 0.5f : 0.0f;
        const float place = across / 2 + shift, dx = (place - std::floor(place) - 0.5f) * 2, dy = down - std::floor(down) - 0.5f;
        // In the corners the dots of the rows above and below are nearer.
        const float ox = 1 - std::abs(dx), oy = 1 - std::abs(dy);
        v = -std::min(dx * dx + dy * dy, ox * ox + oy * oy);
    });
    even(f);
    return f;
}

Field lines() {
    constexpr int LINES = 40;
    const Field shake = noise(5, 5, 2, 1431), ink = noise(9, 9, 3, 1432);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float place = (x + y + 2) / 2 * LINES + 0.05f * shake.at[i];
        v = std::abs((place - std::floor(place)) * 2 - 1) + 0.03f * ink.at[i];
    });
    return settled(std::move(f), 0.2f);
}

// Lines of a pen in three directions. Those of the first take paint before the others do. So a light tone has lines side by side,
// a darker one has lines across them, and the darkest has all three.
Field crossed_lines() {
    struct Way { int across, down; float from, over; };  // how many lines there are from side to side, and when they begin and are full
    constexpr Way WAYS[] = {{32, 44, 0, 1}, {-52, 14, 0.3f, 0.9f}, {12, -53, 0.62f, 0.7f}};
    Field f(WIDE, -1e9f);
    uint32_t seed = 1461;
    for (const Way& w : WAYS) {
        const Field shake = noise(6, 6, 2, seed), ink = noise(14, 14, 3, seed + 1);
        seed += 10;
        each(f, [&](float& v, float x, float y, size_t i) {
            const float place = (x + 1) / 2 * float(w.across) + (y + 1) / 2 * float(w.down) + 0.12f * shake.at[i] + 200;
            const float beside = std::abs((place - std::floor(place)) * 2 - 1);
            v = std::max(v, -(w.from + w.over * beside + 0.07f * ink.at[i]));
        });
    }
    even(f);
    return f;
}

Field speckles() {
    Dice dice(1441);
    Field f(WIDE, 0.5f);
    for (int i = 0; i < 14000; i++) {
        const float x = dice.roll(0, WIDE), y = dice.roll(0, WIDE), small = dice.roll(), tone = dice.roll();
        const float radius = 0.8f + 3.8f * small * small * small * small;
        around(f, {x, y}, radius + 1, [&](float& v, float dx, float dy) { v = mixed(v, tone, held(radius - far(dx, dy) + 0.5f)); });
    }
    f = bent(f, noise(60, 60, 2, 1442), noise(60, 60, 2, 1443), 0.8f);
    return settled(sum({{1, std::move(f)}, {0.05f, bumps(0.8, 0.8, 1444)}}), 0.03f);
}

Field scratches() {
    Dice dice(1451);
    Field light, dark;
    for (int i = 0; i < 800; i++) {
        const float x = dice.roll(0, WIDE), y = dice.roll(0, WIDE), swing = dice.swing(), other_way = dice.roll() < 0.12f ? 0.2f : 0.0f;
        const float length = dice.roll(30, 240), strength = dice.roll(0.2f, 1), wide = dice.roll(0.8f, 2.2f);
        const Point from{x, y}, to = plus(from, times(heading(-0.09f + 0.05f * swing + other_way), length));
        line(i % 2 ? light : dark, {from, wide, strength}, {to, 0.5f, 0.2f});
    }
    const Field worn = sum({{1, bumps(8, 8, 1452)}, {0.85f, bumps(0.9, 0.9, 1453)}});
    return settled(flattened(sum({{1.6f, light}, {-1.6f, dark}, {0.14f, worn}}), 34), 0.02f);
}

}  // namespace

std::span<const Maker> grain_makers() {
    static constexpr Maker all[] = {
        {{"grain-fine-paper", "Fine paper"}, fine_paper},
        {{"grain-paper", "Drawing paper"}, drawing_paper},
        {{"grain-rough-paper", "Rough paper"}, rough_paper},
        {{"grain-cold-press", "Cold press paper"}, cold_press},
        {{"grain-laid-paper", "Laid paper"}, laid_paper},
        {{"grain-sketch-paper", "Sketch paper"}, sketch_paper, 2 * WIDE},
        {{"grain-canvas", "Canvas"}, canvas},
        {{"grain-linen", "Linen"}, linen},
        {{"grain-felt", "Felt"}, felt},
        {{"grain-concrete", "Concrete"}, concrete},
        {{"grain-plaster", "Plaster"}, plaster, 2 * WIDE},
        {{"grain-wood", "Wood"}, wood, 2 * WIDE},
        {{"grain-knotty-wood", "Wood with knots"}, knotty_wood, 2 * WIDE},
        {{"grain-cobblestones", "Cobblestones"}, cobblestones, 2 * WIDE},
        {{"grain-fine-noise", "Fine noise"}, fine_noise},
        {{"grain-coarse-noise", "Coarse noise"}, coarse_noise},
        {{"grain-clouds", "Clouds"}, clouds, 2 * WIDE},
        {{"grain-bristles", "Bristle streaks"}, bristle_streaks},
        {{"grain-sponge", "Sponge"}, sponge},
        {{"grain-halftone", "Halftone dots"}, halftone},
        {{"grain-lines", "Lines"}, lines},
        {{"grain-crossed-lines", "Crossed lines"}, crossed_lines},
        {{"grain-speckles", "Speckles"}, speckles},
        {{"grain-scratches", "Scratches"}, scratches},
    };
    return all;
}

}  // namespace paint::formulas

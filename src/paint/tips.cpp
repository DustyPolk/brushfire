// The tips that come with the app. A stroke goes to the right in all of them, so a flat brush stands upright.
#include "paint/makers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

constexpr float HALF = WIDE / 2.0f;
constexpr Point MIDDLE{HALF, HALF};

// How far inside of a box with round corners a place is.
float inside_box(float x, float y, float half_x, float half_y, float corner) {
    const float dx = std::abs(x) - half_x + corner, dy = std::abs(y) - half_y + corner;
    return corner - far(std::max(dx, 0.0f), std::max(dy, 0.0f)) - std::min(std::max(dx, dy), 0.0f);
}

// Ink

Field rough_nib() {
    const Field lumps = noise(9, 9, 3, 101), bits = noise(56, 56, 2, 102);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) { v = 0.94f - far(x, y) + 0.014f * lumps.at[i] + 0.008f * bits.at[i]; });
    cut_out(f);
    return fitted(f);
}

Field dry_ink() {
    const Field big = sum({{1, bumps(9, 9, 112)}, {0.8f, bumps(26, 26, 113)}});
    const Field small = sum({{1, bumps(3.2, 3.2, 111)}, {0.5f, bumps(1.3, 1.3, 114)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) { v = std::min((0.8f - far(x, y)) * 9, 3.1f) + small.at[i] + 0.9f * big.at[i]; });
    cut_out(f);
    return fitted(f);
}

Field flat_nib() {
    const Field lumps = noise(10, 10, 4, 121);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) { v = inside_box(x, y, 0.15f, 0.95f, 0.05f) + 0.0025f * lumps.at[i]; });
    cut_out(f);
    return fitted(f);
}

Field oval_nib() {
    Field f;
    each(f, [&](float& v, float x, float y, size_t) { v = 1 - far(x / 0.44f, y / 0.985f); });
    cut_out(f);
    return f;
}

// The end of a felt pen, cut at a slant. The felt has worn its corners round.
Field chisel() {
    const Field lumps = noise(5, 5, 3, 126);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) { v = inside_box(x, y, 0.32f, 0.95f, 0.2f) + 0.005f * lumps.at[i]; });
    cut_out(f, 8);
    return fitted(f);
}

// Dry

// How much paint a bump takes from a stick. The heights of the bumps go evenly from 0 to 1, and the highest touch it first:
// with a press of 0.3, three tenths of them do.
float touched(float press, float bump, float soft) { return held((press + bump - 1) / soft); }

Field pencil() {
    Field bump = sum({{1, bumps(3.4, 3.4, 131)}, {0.8f, bumps(1.5, 1.5, 132)}, {0.6f, bumps(9, 9, 133)}});
    even(bump);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float press = 1.4f * eased(0.99f, 0.05f, far(x, y));
        v = touched(press, bump.at[i], 0.3f) * (0.8f + 0.2f * touched(press, bump.at[i], 0.4f));
    });
    return fitted(f);
}

Field charcoal() {
    // Streaks along the way of the stroke, which are longer than the gap between two stamps. Round grains would come again
    // with each stamp, so the paper of a brush has to give them.
    const Field streaks = sum({{1, bumps(50, 2.5, 1161)}, {0.8f, bumps(90, 8, 1162)}, {0.7f, bumps(160, 30, 1163)}});
    const Field edge = sum({{1, bumps(7, 7, 1166)}, {0.6f, bumps(22, 22, 1167)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float half = 0.44f * std::sqrt(std::max(1 - y * y * y * y, 0.0f));
        const float in = std::min(half - std::abs(x), 0.95f - std::abs(y)) + 0.025f * edge.at[i];
        // One edge of the stick is pressed harder.
        v = eased(-0.03f, 0.25f, in) * held(0.68f + 0.14f * streaks.at[i] + 0.35f * x);
    });
    return fitted(f);
}

Field chalk() {
    Field bump = sum({{1, bumps(4, 4, 151)}, {0.7f, bumps(1.6, 1.6, 152)}, {0.75f, bumps(12, 12, 153)}, {0.3f, bumps(0.8, 0.8, 154)}});
    even(bump);
    const Field edge = noise(5, 5, 3, 155);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        // Between a disc and a square.
        const float away = (far(x, y) + std::sqrt(far(x * x, y * y))) / 2 + 0.035f * edge.at[i];
        v = touched(0.82f * eased(0.99f, 0.5f, away), bump.at[i], 0.09f);
    });
    return fitted(f);
}

Field crayon() {
    const Field dx = noise(20, 20, 2, 163), dy = noise(20, 20, 2, 164), wax = sum({{1, bumps(30, 5, 165)}, {0.6f, bumps(9, 2, 166)}});
    Field bump = bent(sum({{1, bumps(8, 5, 161)}, {0.7f, bumps(3.2, 2.2, 162)}, {0.3f, bumps(1.2, 1, 167)}}), dx, dy, 3);
    even(bump);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float press = 0.87f * eased(0.98f, 0.62f, far(x, y) + 0.015f * dx.at[i]);
        v = touched(press, bump.at[i], 0.12f) * held(0.84f + 0.1f * wax.at[i]);
    });
    return fitted(f);
}

Field pastel() {
    Field bump = sum({{1, bumps(1.9, 1.9, 171)}, {0.8f, bumps(0.9, 0.9, 172)}, {0.5f, bumps(7, 7, 173)}});
    even(bump);
    const Field edge = sum({{1, bumps(26, 26, 174)}, {0.7f, bumps(9, 9, 175)}}), loose = bumps(34, 34, 176);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float in = inside_box(x + 0.04f * y, y, 0.6f, 0.94f, 0.22f) + 0.025f * edge.at[i];
        const float press = 1.12f * eased(-0.03f, 0.42f, in) + 0.05f * loose.at[i];
        v = touched(press, bump.at[i], 0.45f) * (0.86f + 0.14f * bump.at[i]) * eased(-0.05f, 0.03f, in);
    });
    return fitted(f);
}

// The side of a lead lies on the paper from the point on, which is at the top. The farther from it, the lighter it is pressed.
Field side_of_lead() {
    const Field streaks = sum({{1, bumps(60, 3, 181)}, {0.8f, bumps(120, 12, 182)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float down = (y + 0.97f) / 1.94f, half = 0.42f * std::sqrt(held(down * (1 - down) * 4)) * (0.75f + 0.25f * down);
        if (half <= 0) return;
        const float across = eased(1, 0.1f, std::abs(x) / half), pressed = mixed(1, 0.25f, eased(down)) + 0.07f * streaks.at[i];
        v = across * held(pressed) * eased(0, 0.05f, down) * eased(1, 0.75f, down);
    });
    return fitted(f);
}

// Paint. Hairs are short lines along the way of the stroke. They are longer than the gap between two stamps, or a stroke would
// show dots.

// A hair leaves more paint where it touches first.
void hair(Field& f, Point at, double turns, float length, float wide, float strength) {
    const Point way = times(heading(turns), length / 2);
    line(f, {minus(at, way), wide, strength}, {plus(at, way), wide * 0.5f, strength * 0.7f}, 1.5f);
}

// How the hairs stand in a round brush: how long it is along the stroke as a part of its width, and times as many hairs.
struct Hairs {
    uint32_t seed;
    float narrow, many, thinnest, thickest;
};

// Tufts of hairs one below the other. The gaps between them stay open along a whole stroke, so that it has streaks.
Field tufts(Hairs h) {
    Dice dice(h.seed);
    Field f;
    for (float y = 0.045f * WIDE; y < 0.95f * WIDE;) {
        const float high = dice.roll(5, 17), full = h.many * dice.roll(1, 2.6f), strength = dice.roll(0.45f, 1), gap = dice.roll();
        const float off = (y + high / 2) / HALF - 1, half = h.narrow * 0.95f * std::sqrt(std::max(1 - off * off, 0.02f)) * HALF;
        const int hairs = int(high * full * half / HALF) + 2;
        for (int k = 0; k < hairs; k++) {
            const float length = std::min(dice.roll(26, 96), half * 1.6f), x = HALF + (half - length / 2) * dice.roll(-1, 1);
            const float down = dice.roll(0, high), turns = 0.008f * dice.swing();
            const float wide = dice.roll(h.thinnest, h.thickest), part = dice.roll(0.5f, 1);
            hair(f, {x, y + down}, turns, length, wide, strength * part);
        }
        y += high + 1 + 6 * gap * gap;
    }
    return fitted(f);
}

Field bristles() { return tufts({201, 1, 1, 2, 6.5f}); }

// Its hairs are close to the middle of the stroke, so they follow a tight turn. Those of a disc stand out there like fur.
Field oval_bristles() { return tufts({210, 0.55f, 1.2f, 3, 9}); }

Field flat_bristles() {
    Dice dice(211);
    Field f;
    for (float y = 0.02f * WIDE; y < 0.96f * WIDE;) {
        const float high = dice.roll(5, 20), full = dice.roll(0.7f, 1.6f), strength = dice.roll(0.45f, 1), gap = dice.roll();
        const float middle = HALF + 12 * dice.swing(), film = 0.25f * strength;
        // A film of paint between the hairs closes a tuft when the brush is pressed.
        line(f, {{middle - 24, y + high / 2}, high, film}, {{middle + 24, y + high / 2}, high, 0.7f * film}, 1.5f);
        for (int k = 0; k <= int(high * full); k++) {
            const float x = middle + 26 * dice.swing(), down = dice.roll(0, high), turns = 0.005f * dice.swing();
            const float length = dice.roll(44, 120), wide = dice.roll(1.8f, 5.5f), part = dice.roll(0.55f, 1);
            hair(f, {x, y + down}, turns, length, wide, strength * part);
        }
        // A gap that is thinner than a pixel would show as a row of dots, so most tufts touch, and the other gaps are wide.
        y += high + (gap < 0.6f ? -2 : 6 + 6 * gap);
    }
    return fitted(f);
}

Field fan() {
    Dice dice(221);
    Field f;
    // The tufts end on a ring around the handle, which is far to the left. Each hair lies along the stroke, or a stroke would
    // show slanted dashes instead of fine lines.
    const Point handle{-0.86 * HALF, HALF};
    constexpr int TUFTS = 26;
    for (int i = 0; i < TUFTS; i++) {
        const float turns = ((float(i) + 0.5f) / TUFTS - 0.5f) * 0.165f + 0.0015f * dice.swing(), strength = dice.roll(0.45f, 1);
        const float reach = 1.66f + 0.12f * dice.swing();
        const int hairs = int(dice.roll(5, 14));
        for (int k = 0; k < hairs; k++) {
            const float way = turns + 0.0016f * dice.swing(), out = HALF * (reach + 0.08f * dice.swing());
            const float length = dice.roll(34, 110), wide = dice.roll(1.4f, 3.8f), part = dice.roll(0.6f, 1);
            hair(f, plus(handle, times(heading(way), out)), 0, length, wide, strength * part);
        }
    }
    return fitted(f);
}

Field dry_brush() {
    Field streaks = sum({{1, bumps(40, 1.8, 231)}, {0.7f, bumps(14, 5, 232)}, {0.4f, bumps(1.5, 1.2, 233)}});
    even(streaks);
    const Field load = noise(2, 7, 4, 234), edge = noise(5, 40, 3, 235);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float in = inside_box(x, y, 0.5f, 0.95f, 0.2f) + 0.07f * edge.at[i];
        const float press = eased(-0.02f, 0.3f, in) * (0.58f + 0.17f * load.at[i]);
        v = touched(press, streaks.at[i], 0.15f) * (0.6f + 0.4f * streaks.at[i]);
    });
    return fitted(f);
}

Field palette_knife() {
    const Field ridge = noise(3, 7, 4, 241), scratch = noise(1, 70, 2, 242), skip = noise(3, 26, 3, 243), smear = noise(2, 34, 3, 244);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        // The blade is straight at the front, and the paint tears off behind it. Its ends are a little round, for square ones
        // would leave steps on the outside of a turn.
        const float front = 0.17f - x + 0.003f * smear.at[i], back = x + 0.15f + 0.03f * ridge.at[i] + 0.03f * skip.at[i];
        const float ends = 0.96f - std::abs(y) - 0.6f * x * x + 0.004f * ridge.at[i];
        const float whole = held(std::min({front / 0.008f, back / 0.014f, ends / 0.008f}) + 0.5f);
        const float torn = 1.15f + 0.9f * eased(-0.2f, 0.17f, x);  // more of it further back
        const float gaps = 1 - eased(torn, torn + 0.35f, skip.at[i]), lines = 1 - 0.7f * eased(1.5f, 2.1f, scratch.at[i]);
        v = whole * gaps * lines * held(0.95f + 0.08f * smear.at[i]);
    });
    return fitted(f);
}

Field gouache() {
    const Field lumps = noise(3, 3, 3, 251), hairs = sum({{1, bumps(110, 1.8, 262)}, {1, bumps(110, 5.8, 263)}});
    const Field thick = sum({{1, bumps(50, 4, 254)}, {0.6f, bumps(20, 1.6, 255)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        // At the front and at the back some hairs reach out further than others, so a stroke begins and ends dry. Its sides are smooth.
        const float torn = 0.8f * eased(0.25f, 0.95f, std::abs(x)) * eased(-0.9f, 2.2f, hairs.at[i]);
        const float in = 0.93f - far(x, y) + 0.012f * lumps.at[i] - torn;
        const float thin = 1 - eased(0, 0.3f, in);  // there is less paint further out
        v = eased(-0.004f, 0.02f, in) * held(1.03f + (0.03f + 0.2f * thin) * thick.at[i] - 0.06f * thin);
    });
    return fitted(f);
}

// Wet

Field watercolor() {
    const Field lobes = sum({{1, bumps(60, 60, 301)}, {0.35f, bumps(18, 18, 302)}}), wetness = bumps(70, 70, 303);
    const Field pools = sum({{1, bumps(44, 44, 304)}, {0.5f, bumps(16, 16, 305)}});
    const Field grains = sum({{1, bumps(1.3, 1.3, 306)}, {0.5f, bumps(4, 4, 307)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float in = 0.8f - far(x, y) + 0.055f * lobes.at[i] + 0.004f * grains.at[i];
        const float soft = eased(0.1f, 1.5f, wetness.at[i]);  // here the edge has run out into wet paper
        const float rim = (1 - eased(0, 0.075f, in)) * (1 - soft);
        const float paint = held(0.58f + 0.1f * pools.at[i] + 0.34f * rim + 0.035f * grains.at[i]);
        v = eased(-0.12f * soft, mixed(0.016f, 0.3f, soft), in) * paint;
    });
    return fitted(f);
}

// Water has pushed the paint outward, in lobes that have smaller lobes on them.
Field bloom() {
    Dice dice(311);
    Field in(WIDE, -1);
    auto lobe = [&](Point at, float radius) {
        around(in, at, radius * 1.5f, [&](float& v, float dx, float dy) { v = std::max(v, (radius - far(dx, dy)) / HALF); });
    };
    lobe(MIDDLE, 0.66f * HALF);
    constexpr int LOBES = 27;
    for (int i = 0; i < LOBES; i++) {
        const float radius = dice.roll(16, 52), turns = (float(i) + 0.6f * dice.roll()) / LOBES, out = HALF * (0.66f + 0.05f * dice.swing());
        const Point at = plus(MIDDLE, times(heading(turns), out));
        lobe(at, radius);
        for (int k = 0; k < 9; k++) {
            const float way = turns + 0.22f * dice.swing(), small = radius * dice.roll(0.12f, 0.36f);
            lobe(plus(at, times(heading(way), radius * 0.94f)), small);
        }
    }
    in = bent(in, noise(16, 16, 4, 312), noise(16, 16, 4, 313), 4);
    const Field pools = sum({{1, bumps(40, 40, 314)}, {0.6f, bumps(12, 12, 315)}}), grains = bumps(1.3, 1.3, 316);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float front = 1 - eased(0.004f, 0.045f, in.at[i]), behind = eased(0.1f, 0.85f, far(x, y));
        v = eased(-0.004f, 0.006f, in.at[i]) * held(0.12f + 0.3f * behind + 0.5f * front + 0.05f * pools.at[i] + 0.03f * grains.at[i]);
    });
    return fitted(f);
}

// A wide brush full of water. The paint gathers along both sides of the stroke, and melts away at the front and at the back.
Field wash() {
    const Field lobes = sum({{1, bumps(60, 60, 371)}, {0.4f, bumps(18, 18, 372)}});
    const Field streaks = sum({{1, bumps(120, 14, 373)}, {0.5f, bumps(90, 5, 374)}});
    const Field pools = bumps(40, 40, 375), grains = sum({{1, bumps(1.3, 1.3, 376)}, {0.5f, bumps(4, 4, 377)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        // Both sides are bowed, and short, or their dark rims would stand out like hooks where a stroke turns.
        const float side = 0.95f - std::abs(y) - 0.5f * x * x + 0.02f * lobes.at[i] + 0.003f * grains.at[i];
        const float end = 0.4f - std::abs(x) + 0.05f * lobes.at[i], gathered = 1 - eased(0, 0.11f, side);
        const float paint = held(0.42f + 0.6f * gathered + 0.05f * streaks.at[i] + 0.04f * pools.at[i] + 0.035f * grains.at[i]);
        v = eased(0, 0.02f, side) * eased(0, 0.3f, end) * paint;
    });
    return fitted(f);
}

// Spray

// A place that a drop of a spray falls on. The larger `close` is, the more of them stay near the middle, and an airbrush that
// rests keeps its loose rim for longer.
Point sprayed(Dice& dice, float reach, int close) {
    float left = 1 - dice.roll();
    for (int k = 0; k < close; k++) left = std::sqrt(left);
    const float away = std::sqrt(1 - left) * reach * HALF, turns = dice.roll();
    return plus(MIDDLE, times(heading(turns), away));
}

Field fine_spray() {
    Dice dice(401);
    Field f;
    for (int i = 0; i < 7500; i++) {
        const Point at = sprayed(dice, 0.98f, 1);
        const float radius = dice.roll(0.6f, 1.8f), strength = dice.roll(0.5f, 1);
        spot(f, at, radius, strength);
    }
    return fitted(f);
}

Field coarse_spray() {
    Dice dice(411);
    Field f;
    for (int i = 0; i < 1100; i++) {
        const Point at = sprayed(dice, 0.97f, 2);
        const float big = dice.roll(), strength = dice.roll(0.7f, 1);
        spot(f, at, 1.3f + 8 * big * big * big * big * big, strength);
    }
    return fitted(f);
}

Field splatter() {
    Dice dice(422);
    Field f;
    for (int i = 0; i < 320; i++) {
        const Point at = sprayed(dice, 0.95f, 2), out = minus(at, MIDDLE);
        const float away = std::sqrt(float(dot(out, out))), small = dice.roll();
        // A few big drops, and more of them the smaller they are. The further they fly, the longer is the tail they get.
        const float radius = i < 3 ? dice.roll(16, 27) : i < 24 ? dice.roll(6, 13) : 0.9f + 5 * small * small * small * small;
        const float tail = 1.6f * radius / HALF;
        if (away * (1 + tail) + radius * 1.2f > 0.96f * HALF) continue;
        line(f, {at, 2 * radius, 1}, {plus(at, times(out, tail)), 0.8f * radius, 1});
        if (radius < 6) continue;
        for (int k = 0; k < 7; k++) {
            // Big ones throw small ones on, some of them on a thread.
            const Point way = heading(dice.roll());
            const float reach = radius * dice.roll(1.15f, 1.9f), little = radius * dice.roll(0.05f, 0.2f);
            spot(f, plus(at, times(way, reach)), little, 1);
            if (k < 3) line(f, {plus(at, times(way, radius * 0.8f)), radius * 0.35f, 1}, {plus(at, times(way, reach)), little, 1});
        }
    }
    return fitted(f);
}

// Sprayed along a stencil: crisp at one side of the stroke, and fading out toward the other.
Field stencil() {
    Field f;
    each(f, [&](float& v, float x, float y, size_t) {
        // Both sides are bowed, or a turn would leave steps on the crisp one and rays on the other.
        const float in = y + 0.96f, bow = 0.5f * x * x;
        v = held((in - bow) * HALF / 2) * eased(1.7f, 0, in + bow) * eased(0.4f, 0.12f, std::abs(x));
    });
    return fitted(f);
}

// Texture and nature

Field sponge() {
    const Field lumps = sum({{1, bumps(50, 50, 501)}, {0.6f, bumps(14, 14, 502)}});
    const Field dry = sum({{1, bumps(2, 2, 503)}, {0.8f, bumps(6, 6, 504)}});
    const Field walls = bent(holes({7, 15, 34}, 0.4f, 505), noise(14, 14, 3, 541), noise(14, 14, 3, 542), 5);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        v = std::min((0.84f - far(x, y) + 0.05f * lumps.at[i]) * 4, walls.at[i] * 0.075f - 0.08f) + 0.16f * dry.at[i];
    });
    cut_out(f, 2);
    return fitted(f);
}

// A leaf that lies over what is there, with a gap around it.
void leaf(Field& f, Point middle, double turns, float length, float wide, float strength) {
    constexpr float GAP = 3;
    const Point way = heading(turns);
    around(f, middle, length / 2 + GAP + 2, [&](float& v, float dx, float dy) {
        const float along = (dx * float(way.x) + dy * float(way.y)) / length + 0.5f, across = std::abs(dy * float(way.x) - dx * float(way.y));
        const float t = held(along), half = wide * 1.3f * std::sqrt(t) * (1 - t) * (1 + 0.35f * t);
        const float beyond = std::abs(along - t) * length, in = half - across - beyond, vein = held(1.2f - across + 1.5f * (1 - t));
        v = std::max(v * (1 - held(in + GAP + 0.5f)), held(in + 0.5f) * strength * (1 - 0.6f * vein));
    });
}

Field foliage() {
    Dice dice(511);
    Field f;
    constexpr int LEAVES = 80;
    for (int i = 0; i < LEAVES; i++) {
        // Those outside are below, and most of them point outward.
        const float away = std::sqrt(1 - (float(i) + 0.5f) / LEAVES), place = float(i) * 0.381966f + 0.06f * dice.swing();
        const float turns = place + (0.1f + 0.4f * (1 - away)) * dice.swing(), strength = dice.roll(0.5f, 1);
        const float length = dice.roll(58, 104), wide = length * dice.roll(0.34f, 0.5f);
        leaf(f, plus(MIDDLE, times(heading(place), away * (0.96f * HALF - length / 2))), turns, length, wide, strength);
    }
    return fitted(f);
}

Field single_leaf() {
    const Field pale = sum({{1, bumps(24, 24, 521)}, {0.6f, bumps(5, 5, 522)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        // From its stalk at the left to its point at the right, a little bent.
        const float along = (x + 0.66f) / 1.62f, t = held(along), side = y - 0.13f * (t * t - 0.55f * t) - 0.09f * along * (1 - t);
        const float across = std::abs(side), half = 1.16f * std::sqrt(t) * (1 - t) * (1 + 0.5f * t);
        // The side veins bend forward to the rim, where each one ends in a tooth.
        const float place = (t - across * 0.4f - across * across * 0.75f + (side > 0 ? 0.045f : 0)) * 10.5f, part = place - std::floor(place);
        const float veins = 1 - eased(0.02f, 0.08f, std::min(part, 1 - part) + 0.03f * t + 0.1f * across);
        const float middle_vein = 1 - eased(0.012f, 0.022f, across + 0.014f * t), blade = half - across - 0.02f * part * (1 - 0.5f * t);
        v = held(blade * HALF + 0.5f) * held(0.88f + 0.05f * pale.at[i] - 0.12f * part) * (1 - 0.8f * std::max(middle_vein, 0.6f * veins));
        const bool stalk = along > -0.2f && along < 0.02f;
        if (stalk) v = std::max(v, held((0.016f + 0.02f * along - across) * HALF + 0.5f));
    });
    return fitted(f);
}

Field grass() {
    Dice dice(531);
    Field f;
    constexpr int BLADES = 38, PIECES = 14;
    for (int i = 0; i < BLADES; i++) {
        const float side = dice.swing() * 0.8f, step = dice.roll(190, 440) * (1 - 0.3f * std::abs(side)) / PIECES;
        const float wide = dice.roll(7, 15), strength = dice.roll(0.45f, 1), bend = (0.075f * side + 0.05f * dice.swing()) / PIECES;
        auto width = [&](float t) { return wide * (0.55f + 1.6f * t) * (1 - t) * (1 + 0.4f * t); };
        Point at{HALF * (1 + 0.3f * side), WIDE * 0.95f - 12 * dice.roll() - 14 * std::abs(side)};
        float turns = -0.25f + 0.035f * side + 0.015f * dice.swing();
        for (int k = 0; k < PIECES; k++) {
            const float before = float(k) / PIECES, after = float(k + 1) / PIECES;
            const Point next = plus(at, times(heading(turns), step));
            line(f, {at, width(before), strength}, {next, width(after), strength});
            at = next;
            turns += bend * (1 + 2.4f * before);
        }
    }
    return fitted(f);
}

// Billows of many sizes that lie on each other. A little of what is behind shows through each of them.
Field cloud() {
    Dice dice(711);
    Field f;
    for (int i = 0; i < 260; i++) {
        const float big = dice.roll(), radius = 12 + 58 * big * big, turns = dice.roll();
        const float away = std::sqrt(dice.roll()) * (0.8f * HALF - radius), strength = 0.35f * dice.roll(0.5f, 1);
        around(f, plus(MIDDLE, times(heading(turns), away)), radius, [&](float& v, float dx, float dy) {
            v = mixed(v, 1, strength * eased(1, 0.3f, far(dx, dy) / radius));
        });
    }
    f = bent(f, noise(12, 12, 4, 712), noise(12, 12, 4, 713), 5);
    each(f, [&](float& v, float x, float y, size_t) { v *= eased(0.99f, 0.7f, far(x, y)); });
    return fitted(f);
}

// A soft puff that eddies have stirred.
Field smoke() {
    const Field hills = noise(3, 3, 2, 611), big = bumps(20, 20, 612), small = bumps(7, 7, 613);
    // The air flows around the hills of a field, and never up or down. So it does not pile up anywhere.
    Field dx, dy, f;
    for (int y = 0; y < WIDE; y++)
        for (int x = 0; x < WIDE; x++) {
            dx.row(y)[x] = hills.get(x, y + 1) - hills.get(x, y - 1);
            dy.row(y)[x] = hills.get(x - 1, y) - hills.get(x + 1, y);
        }
    balance(dx);
    balance(dy);
    each(f, [&](float& v, float x, float y, size_t i) { v = eased(0.9f, 0, far(x, y)) * held(0.62f + 0.25f * big.at[i] + 0.12f * small.at[i]); });
    for (int i = 0; i < 4; i++) f = bent(f, dx, dy, 14);
    each(f, [&](float& v, float x, float y, size_t) { v = held(v * 1.15f) * eased(0.98f, 0.6f, far(x, y)); });
    return fitted(f);
}

// Every piece is a flat face with light of its own, and smaller pieces have broken off the big ones.
Field rock() {
    Field f;
    std::vector<bool> on(f.at.size());
    uint32_t seed = 561;
    float much = 0.55f;
    for (int count : {5, 11, 24}) {
        const Cells c = cells(count, seed);
        auto middle = [&](uint32_t cell) { return (float(cell) + 0.5f) * 2 / float(count) - 1; };
        each(f, [&](float& v, float x, float y, size_t i) {
            const uint32_t piece = c.which[i];
            const float mx = middle(piece % uint32_t(count)), my = middle(piece / uint32_t(count)), tone = chance(seed, piece, Luck::Size) - 0.5f;
            const float slope = sway(seed, piece, Luck::Width) * (x - mx) + sway(seed, piece, Luck::Height) * (y - my);
            const float gap = 1 - eased(0, 0.06f, c.second.at[i] - c.first.at[i]);
            v += much * (0.9f * tone + 0.27f * float(count) * slope - 0.35f * gap);
            // Whole pieces are missing around it, so its outline has corners.
            if (count == 11) on[i] = mx * mx + my * my < 0.66f;
        });
        seed += 2;
        much *= 0.62f;
    }
    const Field fine = sum({{1, bumps(1.2, 1.2, 571)}, {0.8f, bumps(3, 3, 572)}});
    each(f, [&](float& v, float, float, size_t i) { v = on[i] ? held(0.7f + 0.95f * v + 0.07f * fine.at[i]) : 0; });
    f = bent(f, noise(10, 10, 4, 573), noise(10, 10, 4, 574), 3.5f);
    return fitted(f);
}

// A crack that goes on by chance, gets thinner, and may split up.
void crack(Field& f, Dice& dice, Point at, float turns, float wide, float length, int splits) {
    while (length > 0 && wide > 0.6f) {
        const float step = dice.roll(8, 24), thinner = wide * (1 - 0.6f * step / length), way = turns + 0.09f * dice.swing();
        const Point next = plus(at, times(heading(way), step));
        line(f, {at, wide, 1}, {next, std::max(thinner, 0.6f), 1});
        at = next;
        wide = thinner * dice.roll(0.85f, 1.12f);
        length -= step;
        turns += 0.03f * dice.swing();
        if (splits == 0 || dice.roll() > 0.16f) continue;
        const float side = dice.roll() < 0.5f ? -1.0f : 1.0f, off = side * dice.roll(0.08f, 0.2f);
        crack(f, dice, at, turns + off, wide * 0.7f, length * 0.7f, splits - 1);
    }
}
Field cracks() {
    Dice dice(571);
    Field f;
    constexpr int ARMS = 6;
    for (int i = 0; i < ARMS; i++) {
        const float dx = 8 * dice.swing(), dy = 8 * dice.swing(), turns = float(i) / ARMS + 0.04f * dice.swing();
        const float wide = dice.roll(7, 12), length = dice.roll(190, 250);
        crack(f, dice, plus(MIDDLE, {dx, dy}), turns, wide, length, 2);
    }
    return fitted(f);
}

// Effects

Field sparkle() {
    Field f;
    each(f, [&](float& v, float x, float y, size_t) {
        const float away = far(x, y), fade_out = eased(0.98f, 0, away), p = (x + y) * 0.7071f, q = (x - y) * 0.7071f;
        const float rays = 0.012f / (0.012f + std::abs(x * y) * 6 + 0.012f * away) * (0.35f + 0.65f * fade_out);
        const float short_rays = 0.006f / (0.006f + std::abs(p * q) * 9 + 0.02f * away) * eased(0.55f, 0, away) * fade_out;
        v = held(1.5f * fade_out * std::max(rays, short_rays * 0.8f) + 0.9f * eased(0.16f, 0, away));
    });
    return fitted(f);
}

// Strokes of a pen side by side, as they come out of a hand.
void hatch(Field& f, Dice& dice, double turns) {
    const Point way = heading(turns), side{-way.y, way.x};
    constexpr int LINES = 11;
    for (int i = 0; i < LINES; i++) {
        const float off = ((float(i) + 0.5f) / LINES * 2 - 1) * 0.86f + 0.012f * dice.swing();
        const float half = std::sqrt(std::max(0.95f - off * off, 0.05f)) * dice.roll(0.86f, 1), bow = 5 * dice.swing(), wide = dice.roll(8, 12);
        const Point middle = plus(MIDDLE, times(side, off * HALF)), reach = times(way, half * HALF), top = plus(middle, times(side, bow));
        line(f, {minus(middle, reach), wide * 0.75f, 1}, {top, wide, 1});
        line(f, {top, wide, 1}, {plus(middle, reach), wide * 0.15f, 1});
    }
}
Field hatching() {
    Dice dice(611);
    Field f;
    hatch(f, dice, -0.125);
    return fitted(f);
}
Field cross_hatching() {
    Dice dice(621);
    Field f;
    hatch(f, dice, -0.125);
    hatch(f, dice, 0.125);
    return fitted(f);
}

Field halftone() {
    Field f;
    constexpr float GAP = 34;
    for (int row = -11; row <= 11; row++)
        for (int column = -11; column <= 11; column++) {
            // The rows are turned by an eighth, as in print.
            const float x = float(column - row) * GAP * 0.7071f, y = float(column + row) * GAP * 0.7071f, away = far(x, y) / HALF;
            if (away < 0.93f) spot(f, plus(MIDDLE, {x, y}), GAP * 0.62f * std::sqrt(1 - away), 1);
        }
    return fitted(f);
}

Field square() {
    Field f;
    for (int y = 2; y < WIDE - 2; y++) std::fill(f.row(y) + 2, f.row(y) + WIDE - 2, 1.0f);
    return f;
}

Field stitches() {
    Field f;
    each(f, [&](float& v, float x, float y, size_t) {
        const float along = x * 0.97f + y * 0.243f, across = y * 0.97f - x * 0.243f;
        const float in = 0.17f - far(std::max(std::abs(along) - 0.76f, 0.0f), across);
        const float twist = (along + across * 0.9f) * 7, part = twist - std::floor(twist), thread = eased(0, 0.35f, part) * eased(1, 0.7f, part);
        v = held(in * HALF + 0.5f) * (0.45f + 0.55f * thread) * (0.55f + 0.45f * eased(0, 0.1f, in));
    });
    return fitted(f);
}

}  // namespace

std::span<const Maker> tip_makers() {
    static constexpr Maker all[] = {
        {{"tip-rough-nib", "Rough nib"}, rough_nib},
        {{"tip-dry-ink", "Dry ink"}, dry_ink},
        {{"tip-flat-nib", "Flat nib"}, flat_nib},
        {{"tip-oval-nib", "Oval nib"}, oval_nib},
        {{"tip-chisel", "Chisel"}, chisel},
        {{"tip-pencil", "Pencil point"}, pencil},
        {{"tip-charcoal", "Charcoal"}, charcoal},
        {{"tip-chalk", "Chalk"}, chalk},
        {{"tip-crayon", "Crayon"}, crayon},
        {{"tip-pastel", "Pastel"}, pastel},
        {{"tip-side-of-lead", "Side of a lead"}, side_of_lead},
        {{"tip-bristles", "Round bristles"}, bristles},
        {{"tip-flat-bristles", "Flat bristles"}, flat_bristles},
        {{"tip-fan", "Fan brush"}, fan},
        {{"tip-dry-brush", "Dry brush"}, dry_brush},
        {{"tip-palette-knife", "Palette knife"}, palette_knife},
        {{"tip-gouache", "Gouache"}, gouache},
        {{"tip-oval-bristles", "Oval bristles"}, oval_bristles},
        {{"tip-watercolor", "Watercolor blot"}, watercolor},
        {{"tip-bloom", "Bloom"}, bloom},
        {{"tip-wash", "Wash"}, wash},
        {{"tip-fine-spray", "Fine spray"}, fine_spray},
        {{"tip-coarse-spray", "Coarse spray"}, coarse_spray},
        {{"tip-splatter", "Splatter"}, splatter},
        {{"tip-stencil", "Along a stencil"}, stencil},
        {{"tip-sponge", "Sponge"}, sponge},
        {{"tip-foliage", "Foliage"}, foliage},
        {{"tip-leaf", "Leaf"}, single_leaf},
        {{"tip-grass", "Grass"}, grass},
        {{"tip-cloud", "Cloud"}, cloud},
        {{"tip-smoke", "Smoke"}, smoke},
        {{"tip-rock", "Rock"}, rock},
        {{"tip-cracks", "Cracks"}, cracks},
        {{"tip-sparkle", "Sparkle"}, sparkle},
        {{"tip-hatching", "Hatching"}, hatching},
        {{"tip-cross-hatching", "Cross-hatching"}, cross_hatching},
        {{"tip-halftone", "Halftone dots"}, halftone},
        {{"tip-square", "Square"}, square},
        {{"tip-stitches", "Stitches"}, stitches},
    };
    return all;
}

}  // namespace paint::formulas

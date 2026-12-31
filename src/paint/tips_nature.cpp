// Tips for grass and leaves that are laid as stamps with light and shade, see `tip_light`: up to a quarter a picture is the rim and
// a shadow, five eighths leave the color of the paint as it is, and 1 is white.
#include <algorithm>

#include "paint/makers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

constexpr float HALF = WIDE / 2.0f;

// What lies on top of each other: how much of a place is covered, and how light it is there.
struct Heap {
    Field cover, light;
};
Field picture_of(const Heap& h) {
    Field f;
    each(f, [&](float& v, float, float, size_t i) { v = h.cover.at[i] * (0.25f + 0.75f * held(h.light.at[i])); });
    return f;
}

// A blade of grass, from its foot to its point. In the shade at its foot it is dark, and fades out into the ground.
struct Blade {
    Point foot;
    float turns, bend;  // which way it goes at its foot, and how far it turns until its point
    float length, wide;
    float tone;         // how light it is
    bool grows = true;  // out of the ground, and not on a stalk
};
constexpr int PIECES = 22;
struct Step {
    Point at;
    float turns;
};
std::vector<Step> way_of(const Blade& b) {
    std::vector<Step> out;
    Step now{b.foot, b.turns};
    for (int k = 0; k <= PIECES; k++) {
        out.push_back(now);
        now.at = plus(now.at, times(heading(now.turns), b.length / PIECES));
        now.turns += b.bend / PIECES * 2 * (float(k) / PIECES);  // it bends more toward its point
    }
    return out;
}
// One that would go over the side of the picture, and be cut off there, stands up more. It keeps so much `room` to the side.
void fit(Blade& b, double room) {
    auto fits = [&](const Step& s) { return s.at.x > room && s.at.x < WIDE - room && s.at.y > room; };
    for (int tries = 0; tries < 12; tries++) {
        const std::vector<Step> way = way_of(b);
        if (std::all_of(way.begin(), way.end(), fits)) return;
        b.bend *= 0.8f, b.length *= 0.96f;
    }
}
// Where a place is on a blade: how far from its middle, on which side of it, how far along, and how much its left half faces the light.
struct Near {
    float away = 1e9f, side = 0, along = 0, facing = 0;
};
// Lays it over what is there, with a shadow to its lower right. `all` has room for each place, and is left as it was.
void lay(Heap& to, const Blade& b, std::vector<Near>& all) {
    constexpr int SHADOW = 5;
    const std::vector<Step> way = way_of(b);
    int x0 = WIDE, x1 = 0, y0 = WIDE, y1 = 0;
    for (int k = 0; k < PIECES; k++) {
        const Point at = way[size_t(k)].at, step = minus(way[size_t(k) + 1].at, at), ahead = heading(way[size_t(k)].turns);
        const float sx = float(step.x), sy = float(step.y), share = 1 / (sx * sx + sy * sy);
        const float facing = -0.62f * float(ahead.y) + 0.78f * float(ahead.x);
        const double reach = b.wide + b.length / PIECES + 3;
        const int left = std::max(int(at.x - reach), 0), right = std::min(int(at.x + reach), WIDE - 1);
        const int top = std::max(int(at.y - reach), 0), low = std::min(int(at.y + reach), WIDE - 1);
        for (int y = top; y <= low; y++)
            for (int x = left; x <= right; x++) {
                const float dx = float(x + 0.5 - at.x), dy = float(y + 0.5 - at.y), along = held((dx * sx + dy * sy) * share);
                const float away = far(dx - along * sx, dy - along * sy);
                Near& n = all[size_t(y) * WIDE + size_t(x)];
                if (away < n.away) n = {away, dy * sx - dx * sy, (float(k) + along) / PIECES, facing};
            }
        x0 = std::min(x0, left), x1 = std::max(x1, right), y0 = std::min(y0, top), y1 = std::max(y1, low);
    }
    auto covered = [&](int x, int y, float more, float soft) {
        if (x < 0 || y < 0) return 0.0f;
        const Near& n = all[size_t(y) * WIDE + size_t(x)];
        if (n.away > 1e8f) return 0.0f;
        const float t = n.along, half = 0.5f * b.wide * eased(-0.35f, 0.4f, t) * (1 - t * t * t) + 0.3f;
        return held((half + more - n.away) / soft + 0.5f) * (b.grows ? eased(0, 0.16f, t) : 1.0f);
    };
    for (int y = y0; y <= std::min(y1 + SHADOW, WIDE - 1); y++)
        for (int x = x0; x <= std::min(x1 + SHADOW, WIDE - 1); x++) {
            float &cover = to.cover.row(y)[x], &light = to.light.row(y)[x];
            light *= 1 - 0.5f * covered(x - SHADOW, y - SHADOW + 1, 1, 6);
            const float in = covered(x, y, 0, 1.2f);
            if (in <= 0) continue;
            const Near& n = all[size_t(y) * WIDE + size_t(x)];
            // It is folded along its middle.
            const float t = n.along, fold = std::min(std::max(n.side > 0 ? n.away : -n.away, -1.5f), 1.5f) / 1.5f;
            const float up = b.grows ? mixed(0.1f, 1, eased(0, 0.7f, t)) : 1.0f;
            const float dry = 0.12f * t * t + (b.grows ? 0.3f * eased(0.65f, 1, t) : 0.0f);
            const float mine = (b.tone - 0.2f * fold * n.facing + 0.1f * std::abs(n.facing - 0.62f)) * up + dry;
            const float whole = in + cover * (1 - in);
            light = (mine * in + light * cover * (1 - in)) / whole;
            cover = whole;
        }
    for (int y = y0; y <= y1; y++) std::fill_n(all.begin() + y * WIDE + x0, x1 - x0 + 1, Near{});
}

// Blades that stand up, bend over and cross each other. Between them there may be stalks with ears.
Field tuft(int blades, int stalks, uint32_t seed) {
    Dice dice(seed);
    Heap heap;
    std::vector<Near> room(size_t(WIDE) * WIDE);
    // Two spikelets stand side by side, and the next two a little further up. The last one ends the ear.
    auto ear = [&](const Blade& stalk) {
        const std::vector<Step> way = way_of(stalk);
        for (int k = PIECES * 13 / 20; k <= PIECES; k++) {
            const Step& from = way[size_t(k)];
            const float little = 1 - 0.35f * eased(0.75f, 1, float(k) / PIECES);
            for (const float other : {-1.0f, 1.0f}) {
                const float off = dice.roll(0.035f, 0.07f), light = dice.roll(-0.12f, 0.12f), length = dice.roll(22, 32) * little;
                lay(heap, {from.at, from.turns + other * off, -other * 0.05f, length, 9 * little, (other < 0 ? 0.74f : 0.58f) + light, false}, room);
            }
            if (k == PIECES) lay(heap, {from.at, from.turns, 0, 26, 7, 0.7f, false}, room);
        }
    };
    int grown = 0;
    for (int i = 0; i < blades; i++) {
        const float front = float(i) / float(blades - 1);  // the first ones stand behind the others, and are in their shade
        // They stand at even distances, more or less, so there is no hole in the middle.
        const float place = float(i) * 0.618034f, side = 2 * (place - std::floor(place)) - 1 + 0.05f * dice.swing();
        const float down = dice.roll(), turned = dice.swing(), bent = dice.swing(), high = dice.roll(), thick = dice.roll();
        const float tone = dice.roll(-0.16f, 0.2f), droops = dice.roll();
        Blade b;
        b.foot = {HALF * (1 + 0.6f * side), WIDE * (0.8f + 0.08f * front - 0.05f * side * side) + 50 * down};
        b.turns = -0.25f + 0.02f * side + 0.03f * turned;
        b.bend = 0.03f * side + 0.15f * bent + (droops < 0.35f ? (bent > 0 ? 0.17f : -0.17f) : 0.0f);
        b.length = WIDE * (0.9f - 0.32f * front) * (0.55f + 0.45f * high) * (1 - 0.18f * side * side) * (stalks ? 0.8f : 1.0f);
        b.wide = stalks ? 6.5f + 8 * thick * thick : 8 + 9 * thick * thick;
        b.tone = 0.4f + 0.24f * front + tone;
        fit(b, 8);
        lay(heap, b, room);
        if (grown == stalks || float(grown + 1) / float(stalks + 1) > front) continue;
        const float across = (float(grown * 5 % stalks) + 0.5f) / float(stalks) * 2 - 1 + 0.08f * dice.swing();
        const float lean = dice.swing(), sways = dice.swing(), size = dice.roll();
        const Point foot{HALF * (1 + 0.62f * across), WIDE * 0.92f};
        Blade stalk{foot, -0.25f + 0.015f * across + 0.012f * lean, 0.03f * across + 0.09f * sways, WIDE * (0.62f + 0.2f * size), 5, 0.6f};
        fit(stalk, 36);
        lay(heap, stalk, room);
        ear(stalk);
        grown++;
    }
    return picture_of(heap);
}
Field tall_grass() { return tuft(74, 0, 5311); }
Field wheat() { return tuft(40, 11, 5411); }

// A leaf from a tree, with its stalk at the left. It is folded a little along its midrib, so one half has more light on it. Between
// the side veins it bulges. It lies on others, so there is a faint shadow around it.
Field fallen_leaf() {
    const Field drift = noise(3, 3, 3, 5321), spots = bumps(8, 8, 5322), fine = sum({{1, bumps(1.6, 1.6, 5323)}, {1, bumps(4, 4, 5324)}});
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float along = (x + 0.58f) / 1.5f, t = held(along);
        const float side = y - 0.17f * (t * t - 0.7f * t) - 0.12f * std::min(along, 0.0f) + 0.008f * drift.at[i];
        const float across = std::abs(side), half = 1.02f * std::sqrt(t) * (1 - t) * (1 + 0.65f * t) + 0.01f * drift.at[i] * t;
        // The side veins bend forward to the rim. There are three teeth from one to the next.
        constexpr float VEINS = 7;
        const float place = (t - across * 0.5f - across * across * 0.5f + (side > 0 ? 0.05f : 0)) * VEINS + 4, part = place - std::floor(place);
        const float teeth = place * 3 - std::floor(place * 3), tooth = teeth < 0.75f ? teeth / 0.75f : (1 - teeth) * 4;
        const float outline = half - across - std::abs(along - t), in = outline - 0.013f * tooth * eased(0, 0.15f, t);
        const float to_vein = std::min(part, 1 - part) / VEINS;
        const float vein = eased(0.017f, 0.006f, to_vein) * eased(0.99f, 0.8f, across / std::max(half, 0.01f));
        const float rib = eased(0.026f - 0.016f * t, 0.012f - 0.008f * t, across), under = side > 0 ? eased(0.08f, 0.02f, side) : 0;
        float light = (side < 0 ? 0.67f : 0.42f) + 0.22f * (side < 0 ? part - 0.5f : 0.5f - part) + 0.07f * drift.at[i] + 0.02f * fine.at[i];
        light += 0.14f * eased(0.06f, 0, in) * (side < 0 ? 1.0f : -1.2f) - 0.14f * under - 0.17f * eased(1.6f, 2.1f, spots.at[i]);
        light = mixed(light, side < 0 ? 0.9f : 0.7f, 0.55f * vein);
        light = mixed(light, 0.95f, 0.85f * rib);
        const float stalk = std::min(0.03f - along, along + 0.235f) * 1.5f, thick = 0.018f - 0.03f * std::min(along + 0.1f, 0.0f) - across;
        const float inside = std::max(in, std::min(stalk, thick)) * HALF;
        if (in * HALF < inside) light = 0.6f - 14 * side;
        // The shadow is less than a quarter, see above. It ends before the sides of the picture do.
        const float shadow = 0.1f * eased(-20, 0, std::max(inside, outline * HALF)) * eased(0.99f, 0.94f, std::max(std::abs(x), std::abs(y)));
        v = std::max(held(inside + 0.5f) * (0.25f + 0.75f * held(light)), shadow);
    });
    return f;
}

}  // namespace

std::span<const Maker> nature_tips() {
    static constexpr Maker all[] = {
        {{"tip-tall-grass", "Tall grass"}, tall_grass},
        {{"tip-fallen-leaf", "Fallen leaf"}, fallen_leaf},
        {{"tip-wheat", "Wheat"}, wheat},
    };
    return all;
}

}  // namespace paint::formulas

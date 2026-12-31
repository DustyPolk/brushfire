// Metal things that are laid one after the other along a stroke, with light of their own. A number up to a quarter is black paint that
// covers more and more. So it is the edge of a thing, or its shadow. From there on the thing is solid, and goes from black to white.
#include "paint/makers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

constexpr float HALF = WIDE / 2.0f;

struct Way { float x, y, z; };  // z is toward whoever looks

inline float along(Way a, Way b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Way unit(Way a) {
    const float k = 1 / std::sqrt(std::max(along(a, a), 1e-9f));
    return {a.x * k, a.y * k, a.z * k};
}
// How bright steel is that faces that way: light from the upper left with a sharp gleam, a dark side, and a little that comes
// back from the ground.
inline float steel(Way n) {
    constexpr Way LIGHT{-0.42f, -0.74f, 0.53f}, GLEAM{-0.24f, -0.42f, 0.875f};
    float gleam = std::max(along(n, GLEAM), 0.0f);
    for (int i = 0; i < 5; i++) gleam *= gleam;
    const float day = along(n, LIGHT), back = held(0.3f * n.x + 0.7f * n.y - 0.35f);
    return 0.3f + 0.36f * day + 0.55f * gleam + 0.42f * back * back;
}
// A place of a thing: how much of it is there, and how bright it is.
inline float solid(float there, float light) { return held(there) * (0.25f + 0.75f * held(light)); }

// How far a place is from the middle line of a ring with straight sides, and which way.
struct Off { float far, x, y; };
inline Off off_ring(float x, float y, float straight, float radius) {
    const float dx = x - std::min(std::max(x, -straight), straight), away = std::max(std::sqrt(dx * dx + y * y), 1e-6f), over = away - radius;
    return {over, dx / away, y / away};
}

// Two links: one seen flat, and before it one on edge, which goes through this one and through the last one of the stamp before.
Field chain() {
    // In halves of the picture. WIRE is half as thick as the wire, and a link has straight sides with a half ring at each end.
    constexpr float WIRE = 0.122f, PITCH = 6 * WIRE, STRAIGHT = 1.7f * WIRE, ROUND = 2.35f * WIRE;
    const Field worn = noise(24, 24, 4, 6101);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float grit = 0.035f * worn.at[i];
        // The one on edge is a bar whose ends bend away.
        const float bx = x + PITCH / 2, end = std::max(std::abs(bx) - (STRAIGHT + ROUND + 0.4f * WIRE), 0.0f);
        const float bar = 0.6f * WIRE - far(end, std::max(std::abs(y) - 0.4f * WIRE, 0.0f));
        if (bar > 0) {
            const float bent_away = held((std::abs(bx) - STRAIGHT) / (ROUND + WIRE)), across = std::min(std::max(y / WIRE, -1.0f), 1.0f);
            const float nx = (bx > 0 ? 1.1f : -1.1f) * bent_away * bent_away, nz = std::sqrt(1 - across * across) + 0.05f;
            v = solid(bar * HALF, steel(unit({nx, across, nz})) + grit);
            return;
        }
        const Off off = off_ring(x - PITCH / 2, y, STRAIGHT, ROUND);
        const float in = WIRE - std::abs(off.far), t = std::min(std::max(off.far / WIRE, -1.0f), 1.0f);
        if (in <= 0) {
            v = 0.12f * eased(-0.5f * WIRE, 0, std::max(in, bar)) * eased(0.99f, 0.95f, std::abs(x));  // a thin shadow all around
            return;
        }
        // The bar takes light from what is next to it.
        const float open = eased(-0.25f * WIRE, 0.9f * WIRE, -bar);
        v = solid(in * HALF, (steel({off.x * t, off.y * t, std::sqrt(1 - t * t)}) + grit) * (0.35f + 0.65f * open));
    });
    return f;
}

// The head of a rivet: a flat dome on a ring, with a short shadow to its lower right.
Field rivet() {
    constexpr float RING = 0.78f, HEAD = 0.64f;
    const Field worn = noise(16, 16, 5, 6201);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float px = x + 0.08f, py = y + 0.08f, away = std::max(far(px, py), 1e-6f), t = away / HEAD;
        const float shadow = 0.17f * eased(0.13f, -0.09f, far(px - 0.09f, py - 0.13f) - RING);
        const float steep = t < 1 ? 0.62f * t + 0.55f * t * t * t * t : 0.9f * eased(RING - 0.05f, RING, away), k = steep / away;
        const float groove = 0.3f * eased(0.05f, 0, std::abs(away - HEAD)), light = steel(unit({px * k, py * k, 1})) - groove + 0.03f * worn.at[i];
        v = std::max(solid((RING - away) * HALF, light), shadow);
    });
    return f;
}

// How far inside of an ellipse around the middle a place is, about, and below 0 outside of it.
inline float in_ellipse(float x, float y, float wide, float high) {
    const float dx = x / wide, dy = y / high, away = std::max(far(dx, dy), 1e-6f);
    return (1 - away) * away / std::max(far(dx / wide, dy / high), 1e-6f);
}

// One ring of a hose, and the opening in front of it. The next ring lies over that, so only the last one shows it.
Field hose() {
    constexpr float OPEN = 0.17f, HIGH = 0.95f, RIB = 0.2f;
    const Field worn = noise(26, 26, 4, 6402);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float t = y / HIGH;
        if (std::abs(t) >= 1) return;
        const float front = std::sqrt(1 - t * t), at = x + RIB + OPEN * front, hole = in_ellipse(x, y, OPEN, HIGH);
        const float in = std::max(std::min(at, -x), hole);
        if (in <= 0) return;
        if (hole > 0) {
            const float rim = eased(0.055f, 0.035f, hole), light = 0.05f + 0.22f * held(0.7f * t + 0.5f * x / OPEN);
            v = solid(in * HALF, mixed(light, 0.72f - 0.2f * t, rim));
            return;
        }
        const float round = std::min(at / RIB * 2 - 1, 1.0f);  // from one groove to the next
        const Way n = unit({0.75f * round, t, 0.15f + front * std::sqrt(1 - 0.8f * round * round)});
        v = solid(in * HALF, steel(n) - 0.25f * eased(0.35f, 1, std::abs(round)) + 0.03f * worn.at[i]);
    });
    return f;
}

// A short piece of a tube that is open in front. It has no light of its own.
Field tube() {
    constexpr float OPEN = 0.3f, HIGH = 0.97f, PIECE = 0.1f;
    Field f;
    each(f, [&](float& v, float x, float y, size_t) {
        const float t = y / HIGH;
        if (std::abs(t) >= 1) return;
        const float body = std::min({x + PIECE + OPEN * std::sqrt(1 - t * t), -x, HIGH - std::abs(y)});
        v = held(std::max(body, in_ellipse(x, y, OPEN, HIGH)) * HALF + 0.5f);
    });
    return f;
}

// A piece of round wire from one place to another, over what is there. It gets thinner from its middle on if it is `sharp`.
void wire(Field& f, Point from, Point to, float half, bool sharp, const Field& worn) {
    const Point way = minus(to, from);
    const float whole = float(std::sqrt(dot(way, way))), wx = float(way.x) / whole, wy = float(way.y) / whole;
    each(f, [&](float& v, float x, float y, size_t i) {
        const float dx = x - float(from.x), dy = y - float(from.y), at = dx * wx + dy * wy, across = dy * wx - dx * wy;
        const float wide = sharp ? half * held((whole - at) / whole * 1.6f) : half;
        const float beyond = std::max(std::max(-at, sharp ? 0.0f : at - whole), 0.0f), in = wide - far(beyond, across);
        if (in < -2 / HALF || wide <= 0) return;
        const float t = std::min(std::max(across / wide, -1.0f), 1.0f), there = held(in * HALF);
        const Way n{-wy * t, wx * t, std::sqrt(1 - t * t)};
        v = there > 0 ? solid(there, steel(n) + 0.04f * worn.at[i]) : 0.25f * std::max(held(4 * v) * held(-in * HALF - 0.5f), 0.0f);
    });
}
// Two wires around each other, from one barb to the next. The barb lies where this piece begins, so it hides where the one before ends.
// The piece goes back a little farther than ahead, as the brush turns a little late. So its ends meet in a bend.
Field barbed_wire() {
    constexpr float HALF_WIRE = 0.036f, SWING = 0.036f, TURNS = 2, PERIOD = 1.4f, BARB = -0.75f;
    const Field worn = noise(40, 40, 3, 6501);
    Field f;
    each(f, [&](float& v, float x, float y, size_t i) {
        if (x < BARB || x > BARB + PERIOD + 0.02f) return;
        const Point round = heading(double((x - BARB) * TURNS / PERIOD) + 0.125);
        for (const float side : {-1.0f, 1.0f}) {
            const float front = side * float(round.x), slope = side * SWING * 6.2832f * TURNS / PERIOD * float(round.x);
            const float across = (y - side * SWING * float(round.y)) / std::sqrt(1 + slope * slope) / HALF_WIRE;
            if (std::abs(across) >= 1) continue;
            const Way n = unit({-slope * across, across, std::sqrt(1 - across * across)});
            const float light = solid((1 - std::abs(across)) * HALF_WIRE * HALF, steel(n) - (front > 0 ? 0 : 0.12f) + 0.04f * worn.at[i]);
            if (front > 0 || v == 0) v = light;
        }
    });
    auto barb = [&](double x0, double y0, double x1, double y1, float half, bool sharp) {
        wire(f, {double(BARB) + x0, y0}, {double(BARB) + x1, y1}, half, sharp, worn);
    };
    barb(-0.05, -0.08, -0.24, -0.3, 0.032f, true);
    barb(0.08, 0.08, 0.26, 0.31, 0.032f, true);
    barb(-0.045, 0.085, -0.2, 0.32, 0.032f, true);
    barb(0.075, -0.085, 0.23, -0.31, 0.032f, true);
    for (const double x : {-0.06, 0.0, 0.06}) barb(x - 0.012, -0.085, x + 0.03, 0.085, 0.031f, false);
    return f;
}

// A short piece of something that is as wide as the stroke, without light. Two thirds of it are straight, and that is how far it is to the next piece.
// Beyond that its corners are round, or they would stick out in a bend.
Field short_piece() {
    constexpr float STRAIGHT = 2.0f / 3, ROUND = 0.16f;
    Field f;
    each(f, [](float& v, float x, float y, size_t) {
        const float t = held((std::abs(y) - STRAIGHT) / (1 - STRAIGHT)), wide = 1 - ROUND * (1 - std::sqrt(1 - t * t));
        v = held((std::min(wide - std::abs(x), 1 - std::abs(y))) * HALF - 1);
    });
    return f;
}

}  // namespace

std::span<const Maker> metal_tips() {
    static constexpr Maker all[] = {
        {{"tip-chain", "Chain"}, chain},
        {{"tip-rivet", "Rivet"}, rivet},
        {{"tip-hose", "Metal hose"}, hose},
        {{"tip-tube", "Open tube"}, tube},
        {{"tip-short-piece", "Short piece"}, short_piece},
        {{"tip-barbed-wire", "Barbed wire"}, barbed_wire},
    };
    return all;
}

}  // namespace paint::formulas

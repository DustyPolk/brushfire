#include "paint/finish.hpp"

#include <array>
#include <optional>
#include <utility>

#include "paint/pixels.hpp"
#include "paint/sample.hpp"

namespace paint {

namespace {

constexpr float SMALL = 1.0e-6f;  // what is divided by is never less

inline F8 zero_to_one(F8 x) { return within(x, all(0.0f), all(1.0f)); }
// From 0 at 0 to 1 at `end`, with soft ends.
inline F8 rise(F8 x, float end) {
    const F8 t = zero_to_one(x * (1.0f / end));
    return t * t * (3.0f - 2.0f * t);
}

// The tones, as the W3C's "Compositing and Blending" has them, and the others as they are known from Photoshop. The paint
// `s` goes over the color `b`, both straight and from 0 to 1. What comes out may be beyond that.

struct Color { F8 r, g, b; };

inline F8 burn(F8 b, F8 s) { return 1.0f - (1.0f - b) / most(s, all(SMALL)); }
inline F8 dodge(F8 b, F8 s) { return b / most(1.0f - s, all(SMALL)); }
inline F8 screen(F8 b, F8 s) { return b + s - b * s; }
inline F8 hard_light(F8 b, F8 s) { return s <= 0.5f ? 2.0f * b * s : screen(b, 2.0f * s - 1.0f); }
inline F8 soft_light(F8 b, F8 s) {
    const F8 d = b <= 0.25f ? ((16.0f * b - 12.0f) * b + 4.0f) * b : root(b);
    return b + (2.0f * s - 1.0f) * (s <= 0.5f ? b * (1.0f - b) : d - b);
}

inline F8 light_of(Color c) { return 0.3f * c.r + 0.59f * c.g + 0.11f * c.b; }
inline F8 least_of(Color c) { return least(least(c.r, c.g), c.b); }
inline F8 most_of(Color c) { return most(most(c.r, c.g), c.b); }
// The same color as light as that. What does not fit between 0 and 1 gets grayer until it does.
Color lit(Color c, F8 light) {
    const F8 more = light - light_of(c);
    c = {c.r + more, c.g + more, c.b + more};
    const F8 low = least_of(c), high = most_of(c);
    F8 k = low < 0.0f ? light / most(light - low, all(SMALL)) : all(1.0f);
    k = high > 1.0f ? (1.0f - light) / most(high - light, all(SMALL)) : k;
    return {light + (c.r - light) * k, light + (c.g - light) * k, light + (c.b - light) * k};
}
// The same hue, as colorful as `like` is.
Color colorful(Color c, Color like) {
    const F8 low = least_of(c), k = (most_of(like) - least_of(like)) / most(most_of(c) - low, all(SMALL));
    return {(c.r - low) * k, (c.g - low) * k, (c.b - low) * k};
}

// Those that go by one channel at a time.
template <Tone tone> inline F8 mixed(F8 b, F8 s) {
    if constexpr (tone == Tone::Multiply) return b * s;
    if constexpr (tone == Tone::Darken) return least(b, s);
    if constexpr (tone == Tone::ColorBurn) return burn(b, s);
    if constexpr (tone == Tone::LinearBurn) return b + s - 1.0f;
    if constexpr (tone == Tone::Lighten) return most(b, s);
    if constexpr (tone == Tone::Screen) return screen(b, s);
    if constexpr (tone == Tone::ColorDodge) return dodge(b, s);
    if constexpr (tone == Tone::Add) return b + s;
    if constexpr (tone == Tone::Overlay) return hard_light(s, b);
    if constexpr (tone == Tone::SoftLight) return soft_light(b, s);
    if constexpr (tone == Tone::HardLight) return hard_light(b, s);
    if constexpr (tone == Tone::VividLight) return s <= 0.5f ? burn(b, 2.0f * s) : dodge(b, 2.0f * s - 1.0f);
    if constexpr (tone == Tone::LinearLight) return b + 2.0f * s - 1.0f;
    if constexpr (tone == Tone::PinLight) return s <= 0.5f ? least(b, 2.0f * s) : most(b, 2.0f * s - 1.0f);
    // Levels go from 0 to 255, so half of one is no difference.
    if constexpr (tone == Tone::HardMix) return b + s > 1.0f - 0.5f / 255.0f ? all(1.0f) : all(0.0f);
    if constexpr (tone == Tone::Difference) return most(b - s, s - b);
    if constexpr (tone == Tone::Exclusion) return b + s - 2.0f * b * s;
    if constexpr (tone == Tone::Subtract) return b - s;
    if constexpr (tone == Tone::Divide) return b / most(s, all(SMALL));
    return s;
}

template <Tone tone> inline Color mixed(Color b, Color s) {
    Color out;
    if constexpr (tone == Tone::DarkerColor || tone == Tone::LighterColor) {
        const auto takes = tone == Tone::DarkerColor ? light_of(s) < light_of(b) : light_of(s) > light_of(b);
        out = {takes ? s.r : b.r, takes ? s.g : b.g, takes ? s.b : b.b};
    } else if constexpr (tone == Tone::Hue) out = lit(colorful(s, b), light_of(b));
    else if constexpr (tone == Tone::Saturation) out = lit(colorful(b, s), light_of(b));
    else if constexpr (tone == Tone::Color) out = lit(s, light_of(b));
    else if constexpr (tone == Tone::Luminosity) out = lit(b, light_of(s));
    else out = {mixed<tone>(b.r, s.r), mixed<tone>(b.g, s.g), mixed<tone>(b.b, s.b)};
    return {zero_to_one(out.r), zero_to_one(out.g), zero_to_one(out.b)};
}

// A row of a tile while it is painted.
struct Row {
    uint32_t* to;
    const uint32_t* before;   // null if there was nothing
    const float* much;        // how far each pixel goes toward the paint
    float (*ink)[SIDE];       // red, green and blue of the paint, from 0 to 255
    const float* alpha;       // and 255, or 0 to rub out. Thin paint has less, and its colors are times that
    bool keeps;
    const Noise* noise;
    uint32_t y;
};

// `blend` for one row, with a tone.
template <Tone tone> void lay_row(const Row& row, int from, int end) {
    const float fixed = row.keeps ? 0.0f : 1.0f, scaled = row.keeps ? 1.0f / 255.0f : 0.0f;
    for (int x = from; x < end; x += 8) {
        const U8 old = row.before ? load(row.before + x) : all(0u);
        const F8 k = load(row.much + x);
        if (is_zero(k)) {
            store(row.to + x, old);
            continue;
        }
        const F8 round = row.noise ? rough_half(row.noise->x + uint32_t(x), row.noise->y + row.y, row.noise->seed) : all(0.5f);
        const F8 a = channel8(old, 24), share = fixed + a * scaled;
        const F8 c[3] = {channel8(old, 0), channel8(old, 8), channel8(old, 16)};
        const F8 ink[3] = {load(row.ink[0] + x), load(row.ink[1] + x), load(row.ink[2] + x)};
        U8 out = cut(a + (load(row.alpha + x) * share - a) * k + round) << 24;
        if constexpr (tone == Tone::Normal) {
            for (int i = 0; i < 3; i++) out |= cut(c[i] + (ink[i] * share - c[i]) * k + round) << (i * 8);
        } else {
            // The tone counts as far as there is something below. Beside that it is the paint itself, if it may go there.
            const F8 bare = fixed * (1.0f - a * (1.0f / 255.0f)), solid = most(a, all(1.0f));
            const Color mix = mixed<tone>(Color{c[0] / solid, c[1] / solid, c[2] / solid},
                                          Color{ink[0] * (1.0f / 255.0f), ink[1] * (1.0f / 255.0f), ink[2] * (1.0f / 255.0f)});
            const F8 goal[3] = {ink[0] * bare + mix.r * a, ink[1] * bare + mix.g * a, ink[2] * bare + mix.b * a};
            for (int i = 0; i < 3; i++) out |= cut(c[i] + (goal[i] - c[i]) * k + round) << (i * 8);
        }
        store(row.to + x, out);
    }
}

// Lays the paint over itself, `much` of the way.
template <Tone tone> void burn_row(float (*ink)[SIDE], const float* much, int from, int end) {
    for (int x = from; x < end; x += 8) {
        const Color s{load(ink[0] + x) * (1.0f / 255.0f), load(ink[1] + x) * (1.0f / 255.0f), load(ink[2] + x) * (1.0f / 255.0f)};
        const Color twice = mixed<tone>(s, s);
        const F8 k = load(much + x) * 255.0f;
        store(ink[0] + x, load(ink[0] + x) + (twice.r - s.r) * k);
        store(ink[1] + x, load(ink[1] + x) + (twice.g - s.g) * k);
        store(ink[2] + x, load(ink[2] + x) + (twice.b - s.b) * k);
    }
}

// These loops for every tone, in the order of `Tone`.
using Tones = std::make_index_sequence<size_t(Tone::Luminosity) + 1>;
constexpr auto LAY_ROW = []<size_t... i>(std::index_sequence<i...>) { return std::array{lay_row<Tone(i)>...}; }(Tones());
constexpr auto BURN_ROW = []<size_t... i>(std::index_sequence<i...>) { return std::array{burn_row<Tone(i)>...}; }(Tones());

}  // namespace

void finish(uint32_t* to, const Pixels& before, const Planes& planes, const float* second, Patch on, const Finish& how, const uint32_t* beside) {
    const bool rubs = !planes.color && how.paint == 0, burns = planes.rim && how.burnt > 0 && !rubs, shades = how.grain && how.light > 0 && !rubs;
    const Cutter cut_second = cutter(how.second), cut_grain = cutter(how.cut);
    // Where there was nothing, every tone leaves the paint itself.
    const auto lay = LAY_ROW[size_t(rubs || before.empty() ? Tone::Normal : how.tone)];
    std::optional<Reader> under;
    if (how.grain && (how.depth > 0 || shades)) under.emplace(*how.grain, true, how.lies, 1, Point{}, Point{how.grain_x, how.grain_y});
    // At least so steep that what is not covered stays bare, and what is covered fully stays solid.
    const float level = std::min(how.level, 0.998f), sharp = level > 0 ? std::max({how.sharp, 0.5f / level, 0.5f / (1.0f - level)}) : 0;

    alignas(32) float much[SIDE], other[SIDE], shade[SIDE], ink[3][SIDE], alpha[SIDE];
    auto fill_ink = [&](int from, int end) {
        for (int i = 0; i < 3; i++) std::fill(ink[i] + from, ink[i] + end, channel(how.paint, i * 8));
    };
    fill_ink(0, SIDE);
    std::fill(alpha, alpha + SIDE, planes.color ? 255.0f : channel(how.paint, 24));

    const int x0 = on.x0 & ~7, x1 = (on.x1 + 7) & ~7;
    for (int y = on.y0; y < on.y1; y++) {
        const int at = y * SIDE;
        const float* const amount = planes.amount + at;
        const uint32_t* const old = before.empty() ? nullptr : before.data() + at;
        // What the stroke does not cover is as it was.
        int from = x0, end = x1;
        while (from < end && is_zero(load(amount + from))) from += 8;
        while (from < end && is_zero(load(amount + end - 8))) end -= 8;
        for (const auto& [a, b] : {std::pair{x0, from}, std::pair{end, x1}}) {
            if (old) std::copy(old + a, old + b, to + at + a);
            else std::fill(to + at + a, to + at + b, 0u);
        }
        if (from == end) continue;

        std::copy(amount + from, amount + end, much + from);
        auto change = [&](auto f) {
            for (int x = from; x < end; x += 8) store(much + x, f(x, load(much + x)));
        };
        const float* const rim = planes.rim ? planes.rim + at : nullptr;
        if (rim && how.wet > 0) change([&](int x, F8 c) { return c * rise(load(rim + x), 0.6f * how.wet); });
        if (second) cut_second(much, second + at, from, end, 1, 1, 0);
        if (under) {
            under->read(y, from, end, other);
            if (shades) for (int x = from; x < end; x += 8) store(shade + x, shade_of(load(other + x) * how.grain_gain + how.grain_lift, how.light));
            if (how.depth > 0) cut_grain(much, other, from, end, how.depth, how.grain_gain, how.grain_lift);
        }
        if (how.paper.grain) change([&](int x, F8 c) { return on_hills(c, load(how.paper.grain + at + x), how.paper.deep); });
        if (level > 0) change([&](int, F8 c) { return zero_to_one((c - level) * sharp + 0.5f); });
        change([&](int, F8 c) { return c * how.opacity; });
        if (beside) change([&](int x, F8 c) { return c * (1.0f - channel8(load(beside + at + x), 24) * (1.0f / 255.0f)); });

        if (planes.color) {
            const float* const color = planes.color + at;
            for (int x = from; x < end; x += 8) {
                const F8 all_of_it = most(load(color + x + 3 * AREA), all(1.0e-20f));
                for (int i = 0; i < 3; i++) store(ink[i] + x, least(load(color + x + i * AREA) / all_of_it, all(255.0f)));
            }
        } else if (burns || shades) fill_ink(from, end);
        if (shades)
            for (int i = 0; i < 3; i++)
                for (int x = from; x < end; x += 8) store(ink[i] + x, shaded(load(ink[i] + x), load(shade + x)));
        if (burns) {
            for (int x = from; x < end; x += 8) store(other + x, how.burnt * (1.0f - rise(load(rim + x), 0.1f + 0.4f * how.burnt)));
            BURN_ROW[size_t(how.burnt_tone)](ink, other, from, end);
        }
        if (how.mixes)
            for (int x = from; x < end; x += 8) {
                const F8 solid = least(load(planes.color + at + x + 3 * AREA) / most(load(amount + x), all(1.0e-20f)), all(1.0f));
                if (how.keeps) {  // where there is little to see of a color, it changes little
                    store(much + x, load(much + x) * solid);
                    continue;
                }
                store(alpha + x, solid * 255.0f);
                for (int i = 0; i < 3; i++) store(ink[i] + x, load(ink[i] + x) * solid);
            }
        lay({to + at, old, much, ink, alpha, how.keeps, how.noise, uint32_t(y)}, from, end);
    }
}

}  // namespace paint

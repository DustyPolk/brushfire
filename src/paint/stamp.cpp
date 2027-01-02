#include "paint/stamp.hpp"

#include <vector>

#include "paint/numbers.hpp"
#include "paint/sample.hpp"

namespace paint {

namespace {
constexpr float WORTH_A_LOOK = 32;  // in so many pixels around a stamp there are blocks enough that may be full
bool is_uniform(Glaze g) { return g == Glaze::Uniform || g == Glaze::UniformBlending; }
}

bool lay_stamp(const Planes& to, Patch on, const Kit& kit, const Stamp& stamp, double ox, double oy) {
    if (!(stamp.flow > 0 && stamp.opacity > 0)) return false;
    const bool light = kit.glaze == Glaze::Light, uniform = is_uniform(kit.glaze);
    // Uniform goes toward the opacity. The others go toward the whole, and are weaker by the opacity.
    const float most_paint = uniform ? stamp.opacity : 1;
    const F8 goal = all(most_paint);
    const float flow = uniform ? stamp.flow : stamp.flow * stamp.opacity, tint = uniform ? stamp.opacity : 1.0f;
    const int halvings = clamp(stamp.halvings - (kit.glaze == Glaze::Heavy ? 1 : 0), -24, 24);
    if (!kit.tip && !kit.grain && !to.color && !to.rim && stamp.gain == 1) {
        // Nothing but a round tip. All of it in one go is twice as fast as one step after the other. Only whole blocks can go that way,
        // or a patch with all of the tip.
        const Dab dab{float(stamp.x - ox), float(stamp.y - oy), stamp.round, flow, most_paint, light ? 0 : halvings, light};
        const float left = dab.x - stamp.round.extent - 1, right = dab.x + stamp.round.extent + 1;
        if ((on.x0 % 8 == 0 || float(on.x0) <= left) && (on.x1 % 8 == 0 || float(on.x1) >= right))
            return lay_dab(to.amount, on, dab, {float(stamp.done.x - ox), float(stamp.done.y - oy), float(stamp.done.radius)});
    }
    const float ink[4] = {stamp.ink[0], stamp.ink[1], stamp.ink[2], 1.0f};
    Stamp here = stamp;
    // Where there is as much paint as a stamp allows, it still changes the color and the rim.
    if (to.color || to.rim) here.done = {};
    Strength strength(on, kit, here, ox, oy, to.rim != nullptr);
    const bool shades = strength.shades();
    // Colors and the rim still change where there is no more paint to come.
    Lies lies;
    if (!to.color && !to.rim && stamp.extent > WORTH_A_LOOK) lies = {to.amount, light ? flow * strength.most_of_it() : most_paint};
    return strength.each([&](int at, F8 much, F8 deep) {
        const F8 was = load(to.amount + at);
        F8 v = much * flow;
        if (light) store(to.amount + at, most(was, v));  // however many there are, only the strongest one counts
        else {
            v = part(v, halvings);
            store(to.amount + at, most(was, v < 1.0f ? was + v * (goal - was) : goal));
        }
        if (to.color) {
            const F8 k = v * tint, shade = shades ? strength.shade(at % SIDE) : all(0.0f);
            for (int i = 0; i < 4; i++) {
                const F8 old = load(to.color + at + i * AREA), goal_ink = shades && i < 3 ? shaded(all(ink[i]), shade) : all(ink[i]);
                store(to.color + at + i * AREA, old + (goal_ink - old) * k);
            }
        }
        if (to.rim) store(to.rim + at, most(load(to.rim + at), deep));
    }, lies);
}

namespace {

constexpr int ROUND = 512;  // pixels on a side of the round picture

std::vector<uint8_t> round_pixels(float hard) {
    constexpr float HALF = ROUND / 2;
    const Tip tip = tip_of(HALF * HALF / tip_of(HALF, hard).extent, hard);  // so large that it ends at the sides
    std::vector<uint8_t> pixels;
    for (int y = 0; y < ROUND; y++) for (int x = 0; x < ROUND; x += 8) {
        const F8 ux = float(x) - HALF + MIDDLES, uy = all(float(y) - HALF + 0.5f);
        // Rounded by a pattern of noise, or many soft stamps would show rings.
        const U8 much = cut(falloff(tip, root(ux * ux + uy * uy)) * 255.0f + rough_half(uint32_t(x), uint32_t(y), 0));
        for (int i = 0; i < 8; i++) pixels.push_back(uint8_t(much[i]));
    }
    return pixels;
}

}  // namespace

Picture round_picture(float hard) {
    // One for each percent. All of them are there at once, as several threads may ask at the same time. Their pixels come later, see `Gray`.
    static const std::vector<Picture> kept = [] {
        std::vector<Picture> out;
        for (int percent = 0; percent <= 100; percent++)
            out.push_back(std::make_shared<const Gray>(ROUND, ROUND, [percent] { return round_pixels(float(percent) / 100); }, "Round"));
        return out;
    }();
    return kept[size_t(clamp(hard, 0.0f, 1.0f) * 100 + 0.5f)];
}

}  // namespace paint

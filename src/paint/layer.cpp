#include "paint/layer.hpp"

#include "paint/eight.hpp"

namespace paint {

namespace {

// `over` for eight pixels, or `atop`.
template <bool multiply, bool on_paint> void lay_as(uint32_t* to, const uint32_t* top, float opacity) {
    const float part = 1.0f / 255.0f;
    for (int at = 0; at < AREA; at += 8) {
        const U8 low8 = load(to + at), top8 = load(top + at);
        F8 t[4], l[4], o[4];
        for (int i = 0; i < 4; i++) {
            t[i] = channel8(top8, i * 8) * opacity;
            l[i] = channel8(low8, i * 8);
        }
        const F8 left = 1.0f - t[3] * part, bare = 1.0f - l[3] * part;
        for (int i = 0; i < 3; i++) {
            if constexpr (on_paint) o[i] = t[i] * (multiply ? l[i] : l[3]) * part + l[i] * left;
            else if constexpr (multiply) o[i] = t[i] * bare + l[i] * left + t[i] * l[i] * part;
            else o[i] = t[i] + l[i] * left;
        }
        o[3] = on_paint ? l[3] : t[3] + l[3] * left;
        store(to + at, whole8(o[0], o[1], o[2], o[3]));
    }
}

}  // namespace

void lay(uint32_t* to, const uint32_t* top, float opacity, Mix mix) {
    if (mix == Mix::Multiply) lay_as<true, false>(to, top, opacity);
    else lay_as<false, false>(to, top, opacity);
}

void lay_atop(uint32_t* to, const uint32_t* top, float opacity, Mix mix) {
    if (mix == Mix::Multiply) lay_as<true, true>(to, top, opacity);
    else lay_as<false, true>(to, top, opacity);
}

void fade(uint32_t* to, float opacity) {
    for (int at = 0; at < AREA; at += 8) {
        const U8 p = load(to + at);
        store(to + at, whole8(channel8(p, 0) * opacity, channel8(p, 8) * opacity, channel8(p, 16) * opacity,
                              channel8(p, 24) * opacity));
    }
}

std::vector<Old> melt(Layer& low, const Layer& top) {
    std::vector<Old> old;
    const bool faded = low.opacity != 1;
    if (faded) {
        for (Key key : low.sheet.sorted_keys()) {
            old.push_back(low.sheet.copy_of(key));
            low.sheet.edit(key, [&](uint32_t* px) { fade(px, low.opacity); });
        }
        low.opacity = 1;
    }
    for (Key key : top.sheet.sorted_keys()) {
        if (!(faded && low.sheet.tile(0, key))) old.push_back(low.sheet.copy_of(key));
        low.sheet.edit(key, [&](uint32_t* px) { lay(px, top.sheet.tile(0, key)->pixels.data(), top.opacity, top.mix); });
    }
    // What cannot be seen at all is no tile.
    for (const Old& o : old)
        if (const Tile* t = low.sheet.tile(0, o.key); t && is_blank(t->pixels)) low.sheet.exchange(o.key, {});
    return old;
}

std::vector<Old> melt_atop(Layer& base, const Layer& top) {
    std::vector<Old> old;
    for (Key key : top.sheet.sorted_keys()) {
        if (!base.sheet.tile(0, key)) continue;
        old.push_back(base.sheet.copy_of(key));
        base.sheet.edit(key, [&](uint32_t* px) { lay_atop(px, top.sheet.tile(0, key)->pixels.data(), top.opacity, top.mix); });
    }
    return old;
}

}  // namespace paint

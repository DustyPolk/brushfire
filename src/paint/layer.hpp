// The layers of a drawing. They lie on top of each other, and one sees through each as far as it lets one.
#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "paint/sheet.hpp"

namespace paint {

// How the paint of a layer goes together with what is under it. Multiply is like ink on glass: it only makes darker.
enum class Mix { Normal, Multiply };

struct Layer {
    uint64_t id = 0;  // kept as long as the drawing is open, wherever the layer goes
    std::string name;
    float opacity = 1;  // 0..1
    bool shown = true;
    bool locked = false;  // paint only goes on what is there already
    bool clipped = false;  // it is only seen where its base has paint
    Mix mix = Mix::Normal;
    Sheet sheet;
    bool shows() const { return shown && opacity > 0; }
};

// The base of a clipped layer is the next one below it that is not clipped itself. So the lowest layer never is, whatever
// it says. A base and all that is clipped to it are one thing, which is as strong and mixes as the base does.
inline bool is_clipped(const std::vector<Layer>& all, size_t i) { return i > 0 && i < all.size() && all[i].clipped; }
inline size_t base_of(const std::vector<Layer>& all, size_t i) {
    while (is_clipped(all, i)) i--;
    return i;
}
// Whether one sees a layer at all.
inline bool shows(const std::vector<Layer>& all, size_t i) { return all[i].shows() && all[base_of(all, i)].shows(); }

// Lays a whole tile over another one, `opacity` as strong as it would be.
void lay(uint32_t* to, const uint32_t* top, float opacity, Mix mix);
// The same, but only as far as the other one has paint: that stays as see-through as it was.
void lay_atop(uint32_t* to, const uint32_t* top, float opacity, Mix mix);
// Puts a tile of the lowest `n` layers together on `to`. `tile_of(i)` gives that of a layer, or nullptr. If there is
// nothing on it, says false and leaves `to` alone.
template <class F> bool pile(const std::vector<Layer>& all, size_t n, F tile_of, uint32_t* to) {
    bool any = false;
    Pixels group;
    for (size_t i = 0, end = 0; i < n; i = end) {
        for (end = i + 1; end < n && all[end].clipped; end++) {}
        const Tile* t = all[i].shows() ? tile_of(i) : nullptr;
        if (!t) continue;
        const uint32_t* px = t->pixels.data();
        for (size_t k = i + 1; k < end; k++) {
            const Tile* on = all[k].shows() ? tile_of(k) : nullptr;
            if (!on) continue;
            if (px != group.data()) {
                group.assign(px, px + AREA);
                px = group.data();
            }
            lay_atop(group.data(), on->pixels.data(), all[k].opacity, all[k].mix);
        }
        if (!any) std::fill_n(to, AREA, 0u);
        any = true;
        lay(to, px, all[i].opacity, all[i].mix);
    }
    return any;
}
// Makes the pixels of a tile weaker.
void fade(uint32_t* to, float opacity);

// Paints `top` onto the layer under it, so that the two together look as they did. The lower one takes on its own
// opacity and is then opaque itself. Gives the tiles as they were before.
std::vector<Old> melt(Layer& low, const Layer& top);
// The same for a layer that is clipped to the one under it, whose opacity stays.
std::vector<Old> melt_atop(Layer& base, const Layer& top);

}  // namespace paint

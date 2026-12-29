// The layers of a drawing. They lie on top of each other, and one sees through each as far as it lets one.
#pragma once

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
    Mix mix = Mix::Normal;
    Sheet sheet;
    bool shows() const { return shown && opacity > 0; }
};

// Lays a whole tile over another one, `opacity` as strong as it would be.
void lay(uint32_t* to, const uint32_t* top, float opacity, Mix mix);
// Makes the pixels of a tile weaker.
void fade(uint32_t* to, float opacity);

// Paints `top` onto the layer under it, so that the two together look as they did. The lower one takes on its own
// opacity and is then opaque itself. Gives the tiles as they were before.
std::vector<Old> melt(Layer& low, const Layer& top);

}  // namespace paint

#include "paint/shipped.hpp"

namespace paint {

std::vector<Library::Shipped> shipped_brushes() {
    Ships out = {
        {"ink", "Basics", basic(Tool::Ink)},
        {"pencil", "Basics", basic(Tool::Pencil)},
        {"marker", "Basics", basic(Tool::Marker)},
        {"airbrush", "Basics", basic(Tool::Air)},
        {"eraser", "Basics", basic(Tool::Eraser)},
        {"blend", "Basics", basic(Tool::Blend)},
    };
    for (Ships (*brushes)() : {inking_brushes, sketching_brushes, painting_brushes, wet_brushes, air_brushes, texture_brushes, metal_brushes,
                               stone_brushes, nature_brushes, effect_brushes})
        for (Library::Shipped& s : brushes()) out.push_back(std::move(s));
    return out;
}

}  // namespace paint

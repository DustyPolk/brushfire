// The brushes that come with the app.
#include "paint/library.hpp"

namespace paint {

std::vector<Library::Shipped> shipped_brushes() {
    return {
        {"ink", "Basics", basic(Tool::Ink)},
        {"pencil", "Basics", basic(Tool::Pencil)},
        {"marker", "Basics", basic(Tool::Marker)},
        {"airbrush", "Basics", basic(Tool::Air)},
        {"eraser", "Basics", basic(Tool::Eraser)},
        {"blend", "Basics", basic(Tool::Blend)},
    };
}

}  // namespace paint

// The brushes of the library, as the panels show them.
#include "app/app.hpp"

namespace app {

using namespace paint;

std::vector<std::string> App::brush_rows() const {
    std::vector<std::string> out = library.pins();
    if (!library.is_pinned(in_hand)) out.push_back(in_hand);
    return out;
}

std::vector<Previews::Want> App::strokes_in_sight() const {
    std::vector<Previews::Want> out;
    if (frame(Panel::Brushes))
        for (const std::string& id : brush_rows()) out.push_back({library.find(id)->brush.make, SAMPLE_W, TOOL_H, scale});
    return out;
}

}  // namespace app

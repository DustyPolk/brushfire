// Pictures of drawings for other programs.
#pragma once

#include <optional>
#include <string>

#include "files/images.hpp"
#include "paint/drawing.hpp"

namespace files {

struct Picture {
    Image image;
    int shrunk;  // how many places, side by side, became one pixel
};
// A picture of all that is seen of a drawing with a margin around it, or of exactly one part of the canvas. It is on
// white paper, unless it is to be `bare`. What is too big is shown smaller. Reference images are never in it. Throws
// BadFile.
Picture picture(paint::Drawing& d, const std::optional<paint::Area>& part = {}, bool bare = false);

// Writes a PNG of that, and gives `shrunk`.
int export_picture(paint::Drawing& d, const std::string& path, const std::optional<paint::Area>& part = {}, bool bare = false);

// What the marked layer has in the selected area, or all of it if there is none, with nothing behind it. It is as big as
// the area, or only as what is in there if it is to be `trimmed`. What is longer than `most` on a side is shown smaller.
// Throws BadFile.
Image cut_out(paint::Drawing& d, bool trimmed, int64_t most);

}  // namespace files

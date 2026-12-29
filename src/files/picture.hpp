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

}  // namespace files

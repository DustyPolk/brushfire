// Reference images on the canvas. They sit beside, over or behind the paint, no brush alters them, and they are left
// out of exported pictures.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "paint/pose.hpp"

namespace paint {

struct Reference {
    uint64_t id = 0;
    std::string name;
    Pose pose;  // half sizes in places
    float opacity = 1;
    bool shown = true;
    bool above = true;            // in front of the painted layers, or behind them
    uint32_t w = 0, h = 0;        // pixels of the image
    std::vector<uint8_t> pixels;  // straight RGBA, w * h * 4 bytes
    std::vector<uint8_t> raw;     // the image file as it was, for saving

    bool shows() const { return shown && opacity > 0; }
    // The pixel at a place on the canvas, premultiplied and faded by `opacity`. 0 outside of it, or if it does not show.
    uint32_t pixel_at(double x, double y) const;
    // How many tiles of room it takes up in the history.
    uint64_t weight() const { return (pixels.size() + raw.size() + 262143) / 262144; }
};

}  // namespace paint

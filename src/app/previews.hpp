// Strokes of the brushes, for the lists that they are in. The engine paints them, so that they show what a brush is like.
#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "paint/recipe.hpp"

namespace app {

// A picture of a stroke, premultiplied and 0xAABBGGRR.
struct Preview {
    int w = 0, h = 0;  // in pixels
    std::vector<uint32_t> pixels;
};

class Previews {
public:
    // The stroke of a brush in a row that has `w` by `h` units for it.
    struct Want {
        paint::Make make;
        double w = 0, h = 0, scale = 1;
    };
    // nullptr if it is not painted yet.
    std::shared_ptr<const Preview> find(const Want& want) const;
    // Paints what is missing of these, one after the other, until some milliseconds are over. Says whether all are there.
    bool paint(const std::vector<Want>& wanted);

private:
    std::unordered_map<uint64_t, std::shared_ptr<const Preview>> kept_;  // by what the brush is like, and how big they are
};

// How wide a brush is shown in a row of some height, in units. A small one is shown as it is. The wider it is, the less it
// gains by that, so that every one fits.
double shown_size(const paint::Recipe& r, double h);

}  // namespace app

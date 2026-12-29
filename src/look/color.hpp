// Colors the way the wheel shows them, and the places on the wheel that stand for them. Colors are 0xRRGGBB here.
#pragma once

#include <cstdint>

#include "look/board.hpp"

namespace look {

// A color by its hue, how strong it is, and how bright, all from 0 to 1.
struct Hsv {
    double h = 0, s = 0, v = 0;
    bool operator==(const Hsv&) const = default;

    uint32_t rgb() const;
    // Greys have no hue, and black has no strength either, so those stay as they are in `now`.
    static Hsv of(uint32_t rgb, Hsv now);
};

struct At {
    double x, y;
};

// A ring of hues around a triangle whose corners are the pure hue, white and black.
struct Wheel {
    double x, y;          // the middle
    double outer, inner;  // the two edges of the ring
    double corner;        // how far the corners of the triangle are from the middle

    double hue_at(double px, double py) const;  // red is on the right, and yellow follows below it
    At place_of_hue(double h) const;            // in the middle of the ring
    At place_of(Hsv c) const;                   // in the triangle
    double depth(double px, double py) const;   // how far inside of the triangle, below 0 outside
    // The color at a place in the triangle, or at the place of it that is nearest.
    Hsv color_at(double h, double px, double py) const;
    // Draws it for the triangle of one hue.
    void draw(Board& b, double h) const;

private:
    struct Mix {
        double pure, white, black;
    };
    Mix mix_at(double px, double py) const;  // outside of the triangle some are below 0
    At nearest(double px, double py) const;  // on the edge of the triangle
};

}  // namespace look

// Lines, rings and handles in the window, made of triangles. Places are in pixels.
//
// A line is a pixel wide and fades out over a pixel on both sides.
#pragma once

#include <SDL3/SDL_render.h>

#include <vector>

#include "paint/point.hpp"

namespace app {

struct Mesh {
    std::vector<SDL_Vertex> corners;  // three to a triangle

    // A line that is some pixels to the side. `light` is its gray, from 0 to 1.
    void line(paint::Point from, paint::Point to, double off, float light, float alpha);
    // A dark line beside a light one, which can be seen on every color.
    void double_line(paint::Point from, paint::Point to, float alpha);
    void disc(paint::Point mid, double r, float light);
    void ring(paint::Point mid, double r, float light, float alpha);
    void double_ring(paint::Point mid, double r);
    void arrows(paint::Point mid, double r);  // a cross with an arrow at each of its ends

private:
    void quad(SDL_Vertex a, SDL_Vertex b, SDL_Vertex c, SDL_Vertex d);
};

}  // namespace app

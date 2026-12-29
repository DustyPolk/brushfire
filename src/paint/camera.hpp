// Where on the canvas the window looks, and from how close.
#pragma once

#include "paint/point.hpp"
#include "paint/sheet.hpp"

namespace paint {

constexpr double MIN_ZOOM = 0.05, MAX_ZOOM = 32;
// The canvas goes on for this many places each way. Farther out, they could not be told apart to a thousandth.
constexpr double REACH = 1.0e10;

struct Camera {
    double x = 0, y = 0;   // the place in the window's top left corner
    double zoom = 1;       // px a place takes up along its side
    double turn = 0;       // radians clockwise on the screen, within half a turn each way
    bool flipped = false;  // mirrored left to right, before it is turned
    bool operator==(const Camera&) const = default;

    Point to_canvas(double wx, double wy) const;  // the place under a pixel of the window
    Point to_window(double px, double py) const;  // the pixel of the window that shows a place

    void pan(double dx, double dy);                    // moves the canvas along by some px
    void zoom_to(double wx, double wy, double z);      // what is under the pixel of the window stays there
    void turn_to(double wx, double wy, double t);      // turns around the pixel of the window
    void turn_on(double wx, double wy, double steps);  // by steps of 15 degrees, to an exact one
    void flip(double wx, double wy);                   // in a mirror that goes up and down through the pixel

    bool is_upright() const { return turn == 0 && !flipped; }
    // How far something on the canvas has to be turned to be upright on the screen.
    double lean() const { return flipped ? turn : -turn; }
    // A look at the same place without a turn or a mirror, in a window of w by h px.
    Camera upright(double w, double h) const;
    // A look at all of an area, in the middle of a window of w by h px, but no closer than life size.
    static Camera fit_of(Area a, double w, double h);
    // Which copy of the canvas to show: the smallest one that still has a pixel for each px.
    int level() const;

private:
    Point way(double dx, double dy) const;                     // how far a way across the window goes on the canvas
    void put(double wx, double wy, double px, double py);  // moves so that the pixel shows the place
};

}  // namespace paint

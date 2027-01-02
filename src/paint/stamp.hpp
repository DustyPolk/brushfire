// One stamp of a brush with everything about it decided, and what it leaves on a tile.
//
// The walker decides where stamps lie and what they are like. In here they only turn into numbers: how much of each pixel
// the stroke covers and, for the brushes that need it, in which color and how far from the rim.
#pragma once

#include "paint/cover.hpp"
#include "paint/gray.hpp"
#include "paint/point.hpp"
#include "paint/recipe.hpp"

namespace paint {

// Turns a way on the canvas, in places, into one on a picture: u = xx * x + xy * y, and v = yx * x + yy * y.
struct Turned { float xx = 0, xy = 0, yx = 0, yy = 0; };

// What a stamp of wet paint does besides, see wet.hpp.
struct Wet {
    static constexpr int KNOTS = 5;
    Point along{1, 0};        // which way the stroke goes
    float gap = 0;            // how far it is from the place before, in places
    float seam = 0;           // over how much of its end it goes over into the stamp there, 0 if each is meant to be seen
    bool moved = false;       // the brush is not where it was set down any more
    bool builds = false;      // only several stamps on a place come to all that sticks there
    float fresh[KNOTS] = {};  // how much of what it lays is new paint, and not what the brush carries: at places across the stroke
    float stains = 0;         // how much that paint takes on the color of what the brush carries
    float swaps = 0;          // how much of what it carries it changes here for what is on the canvas
    float fills = 0;          // the same where it carries nothing yet
    float grade = 0;          // above 0 the marks of the tip and its grain stand out, below 0 they get smooth
    float blur = 0;           // how far paint runs into what is around it, in places
    float blurs = 0;          // how much of the way it goes there
};

struct Stamp {
    double x = 0, y = 0;   // its middle, on the canvas
    float extent = 0;      // next to nothing of it is farther from there than this, in places
    Tip round;             // what it looks like if the brush has no picture
    Turned tip;            // or how the picture lies there. The sides of a picture are 1 from its middle
    float flow = 1;        // how much of the way to the opacity it goes
    float opacity = 1;
    int halvings = 0;      // it is a half, a quarter ... of a stamp. Below 0 it stands for two, four ...
    float gain = 1;        // makes the faint parts stronger: the tip and its grain times this, and at most 1
    float ink[3] = {};     // red, green and blue from 0 to 255, for a brush whose stamps have colors of their own
    Turned grain;          // from the canvas to pixels of the grain, those of the first of its copies
    float grain_x = 0, grain_y = 0;  // the pixel of the grain that is in the middle of the stamp
    float depth = 1;       // of the grain
    // A circle on the canvas that needs no more, see `Disc`. It does not count with colors or a rim, which still change in there.
    struct Core { double x = 0, y = 0, radius = 0; } done;
    Wet wet;
    float keeps = 0;       // of a brush that blends: how much of what it carries stays in it, see smear.hpp
    float takes = 0;       // and how far from its middle it takes up what is there. That can be farther than it lays anything
};

// What the stamps of a stroke have in common.
struct Kit {
    Glaze glaze = Glaze::Uniform;  // those that blend are like Uniform and Intense here
    const Copies* tip = nullptr;   // the picture, none for a round tip
    const Copies* depth = nullptr; // how deep inside of the picture each place is, if the rim is wanted
    const Copies* grain = nullptr; // only one that goes along with the stamps
    Cut cut = Cut::Multiply;       // what that does to them
    float grain_gain = 1, grain_lift = 0;  // its brightness and contrast: each of its numbers times this, and so much more
    float across = 1, down = 1;    // how far from its middle the tip has anything to the sides and up and down. The sides of its picture are at 1
    const Copies* light = nullptr; // for a tip that is light and shade. That one and `tip` are the two parts of `Gray::Lit` then
    float tip_light = 0, grain_light = 0;  // how much lighter and darker the tip and the grain make the paint
};

// The planes that a brush needs of a tile, AREA numbers each.
struct Planes {
    float* amount = nullptr;  // how much of each pixel is covered
    float* color = nullptr;   // four of them: red, green and blue times the fourth, which says how much color is there
    float* rim = nullptr;     // how far inside of the stroke a pixel is: 0 at its rim, and 1 in the middle of a stamp
    Marks* marks = nullptr;   // of wet paint and of brushes that blend: where something changes. Then the planes are `many` in a row
    int many = 1;

    // Before a block is written in which something is `different`. Says whether it has to be.
    bool touch(int at, bool different) const {
        if (!marks) return true;
        if (different) marks->touch(amount, many, at);
        return different;
    }
};

// Lays a stamp on a tile whose corner is at `ox`, `oy` on the canvas. Says whether it is on it at all.
bool lay_stamp(const Planes& to, Patch on, const Kit& kit, const Stamp& stamp, double ox, double oy);

// A round tip as a picture, for stamps that are flattened. Each hardness is made once and kept. A soft tip goes on beyond its
// radius, and all of that is in the picture. So how large it has to be goes by where a quarter is left, see `Gray::reach`.
Picture round_picture(float hard);

}  // namespace paint

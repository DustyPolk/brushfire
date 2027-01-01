// The mouse or the pen, as the app and the studio are told about it.
#pragma once

#include <cstdint>
#include <optional>

#include "paint/camera.hpp"

namespace app {

// `Pick` takes up a color from the canvas. A mouse has no button for it, but a pen has a switch.
enum class Button { Left, Middle, Right, Pick };

// Where the mouse or the pen is, in pixels of the window.
struct Hand {
    double x = 0, y = 0;
    std::optional<float> pressure = {};  // none if it cannot be told, as by a mouse
    float tilt = 0;                      // of a pen, in degrees from upright
    bool eraser = false;                 // the pen is held the other way round
    uint64_t at_ns = 0;
    float toward = 0;                    // which way the top of the pen leans: 0 to the right, a quarter down, and so on
    float twist = 0;                     // how far it is turned around itself, clockwise, in whole turns as well
};

enum class Cursor { Arrow, Cross, Move };

// The outline of a brush around the pointer.
struct Ring {
    paint::Point at;
    double r;
    bool operator==(const Ring&) const = default;
};

constexpr uint64_t TWICE_NS = 400'000'000;  // two presses that are no farther apart than this belong together

// Looks closer by a factor at what is under a pixel, and stops for a moment where the canvas is as big as life.
void look_closer(paint::Camera& camera, double factor, double x, double y);

}  // namespace app

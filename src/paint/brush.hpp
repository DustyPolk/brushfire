// The tools that the user paints with, and what each of them is like.
#pragma once

#include <array>

namespace paint {

enum class Tool { Ink, Pencil, Marker, Air, Eraser, Blend };  // in the order of the panel and of keys 1 to 6
constexpr int TOOLS = 6;

struct Brush {
    Tool tool = Tool::Ink;
    float size = 8;  // places wide, 1 to 500
    float opacity = 1;
    float smooth = 0;
    float hard = 1;  // 0 for a tip that fades out from its middle
    float flow = 1;  // how much each dab leaves of what the opacity allows
    bool operator==(const Brush&) const = default;
};

struct Feel {              // what a tool is like; not for the user to change
    float width = 0;       // how much of the width follows the pressure
    float strength = 0;    // how much of the strength follows the pressure
    float soft = 0;        // how much of the radius fades out at the edge
    bool grain = false;    // feels the paper
    bool piles = false;    // goes on in puffs that add up (airbrush)
    bool blends = false;   // moves paint instead of adding it
    float side = 1;        // how many times wider with its side
    float fades = 0;       // how much weaker with its side
    float mouse = 1;       // the pressure of a mouse
    bool even = false;     // a mouse presses the same at any speed
};
Feel feel_of(Tool t);

// The part of its side that a tool paints with, by its tilt in degrees from upright.
float side_at(float tilt);
// How far a radius reaches with the tool tilted.
float widened(const Feel& f, float radius, float tilt);
// The radius under full pressure. The ring around the pointer shows it.
float reach(const Brush& b, float tilt);

// What each tool starts with, in the order of `Tool`.
extern const std::array<Brush, TOOLS> FRESH;
const char* name_of(Tool t);
inline bool takes_color(Tool t) { return t != Tool::Eraser && t != Tool::Blend; }

}  // namespace paint

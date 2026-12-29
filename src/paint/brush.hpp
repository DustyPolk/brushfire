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

struct Feel {                 // what a tool is like; not for the user to change
    float gap = 0.25f;        // from one dab to the next, as a part of the width
    float least_width = 1;    // what is left of these without pressure
    float least_opacity = 1;
    float least_flow = 1;
    float grain = 0;          // how deep it gets into the paper, 0 for smooth tools
    bool builds = false;      // goes on while it rests (airbrush)
    bool blends = false;      // moves paint instead of adding it
    float side = 1;           // how many times wider with its side
    float fades = 0;          // how much weaker with its side
};
Feel feel_of(Tool t);

// The part of its side that a tool paints with, by its tilt in degrees from upright.
float side_at(float tilt);
// How far a radius reaches with the tool tilted.
float widened(const Feel& f, float radius, float tilt);
// The radius of the ring around the pointer: where the tip under full pressure is half as strong as in its middle.
float reach(const Brush& b, float tilt);

// What each tool starts with, in the order of `Tool`.
extern const std::array<Brush, TOOLS> FRESH;
const char* name_of(Tool t);
inline bool takes_color(Tool t) { return t != Tool::Eraser && t != Tool::Blend; }
inline bool has_flow(Tool t) { return !feel_of(t).blends; }

}  // namespace paint

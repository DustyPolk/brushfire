// A brush as the user holds it, and the six that everybody begins with.
#pragma once

#include <array>

#include "paint/recipe.hpp"

namespace paint {

enum class Tool { Ink, Pencil, Marker, Air, Eraser, Blend };  // in the order of the panel and of keys 1 to 6
constexpr int TOOLS = 6;
const Make& basic(Tool t);  // what each of them is like

struct Brush {
    Make make = basic(Tool::Ink);
    float size = 8;  // places wide, 1 to 500
    float opacity = 1;
    float smooth = 0;
    float hard = 1;  // 0 for a round tip that fades out from its middle
    float flow = 1;  // how much each stamp leaves of what the opacity allows
    bool operator==(const Brush&) const = default;
};
// A brush that was never held before: its sliders stand where its maker put them, as far as its limits allow.
Brush fresh(const Make& make);
extern const std::array<Brush, TOOLS> FRESH;  // of the six, in the order of `Tool`

// What is left of something under an influence `x` from 0 to 1: with an amount above 0 it takes all of `x` to keep the
// whole, with one below 0 none of it. At 1 and -1 the other end of `x` leaves nothing.
float swayed(float amount, float x);
// The part of its tilt that counts for a brush, 0 to 1, by the tilt in degrees from upright.
float lean_of(const Recipe& r, float tilt);
// How far a radius reaches with the pen tilted.
float widened(const Recipe& r, float radius, float tilt);
// The radius of the ring around the pointer: where the tip under full pressure is half as strong as in its middle.
float reach(const Brush& b, float tilt);

inline bool takes_color(const Recipe& r) { return r.does == Does::Paint; }

constexpr float FINGER = 0.05f;  // the gaps of a finger, as a part of its width
// Whether this is a plain round brush that blends. It has a finger, see smear.hpp: that stays as large as it was set down, nothing is cut
// out of it, and only how strongly it rubs may change on the way.
bool has_finger(const Recipe& r);
// Whether there is a slider for the flow. A finger has none, as in Photoshop.
inline bool has_flow(const Recipe& r) { return !has_finger(r); }
// Whether there is one for the hardness. A picture is as sharp as it is.
inline bool has_hardness(const Recipe& r) { return !r.tip; }

}  // namespace paint

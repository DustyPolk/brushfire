// Turns what SDL tells about the mouse, the pen and the keys into what the app understands. It only reads SDL's events,
// and calls none of its functions.
#pragma once

#include <SDL3/SDL_events.h>

#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

#include "app/app.hpp"

namespace app {

// For events that are made by hand. `SDL_Event e{}` is only sure to clear the first member of that union.
inline SDL_Event blank_event() {
    SDL_Event e;
    std::memset(&e, 0, sizeof e);
    return e;
}

// When events really happened that were read at once, by what each of them tells. On X11 that is when SDL read it: so a hand that went
// on while a picture was painted seems to have jumped. But nothing can have happened after `now`, when SDL was asked. What says so is
// spread evenly over the time since `before`, when SDL was asked before, or since the last one that knows better.
std::vector<uint64_t> spread(std::vector<uint64_t> told, uint64_t before, uint64_t now);

class Input {
public:
    // Pixels to one of the units that SDL tells places in, and degrees to one of those that it tells the tilt of a pen in.
    explicit Input(double pixels = 1, float degrees = 1) : density(pixels), tilt_unit(degrees) {}

    void pass(App& a, const SDL_Event& e);
    float tilt(SDL_PenID pen) const;  // how far a pen is from upright, in degrees

    double density;
    float tilt_unit;

private:
    struct Known {  // about a pen. SDL only tells what changes, and does not begin again when a pen comes back
        SDL_PenID pen;
        float right = 0, near = 0;  // how far it is tilted to the right and towards the hand, in degrees
        float twist = 0;            // around itself, in whole turns
        bool told_pressure = false;
        int silent_moves = 0;       // with the tip down
    };
    Known& known(SDL_PenID pen);
    paint::Point lean(SDL_PenID pen) const;  // how far the top of the pen is beside its tip, for each part of its height
    // What all events of a pen tell but its coming and going.
    struct Pen {
        SDL_PenID which;
        SDL_PenInputFlags state;
        float x, y;
        uint64_t at_ns;
    };

    void pass_mouse(App& a, const SDL_Event& e);
    void pass_axis(App& a, const SDL_PenAxisEvent& e);
    void grab(App& a, Button button, const Pen& pen);
    Hand hand_of(const Pen& pen);
    template <class Event>
    static Pen pen_of(const Event& e) { return {e.which, e.pen_state, e.x, e.y, e.timestamp}; }

    std::vector<Known> pens_;
    float pressure_ = 0;       // told apart from where the pen is
    std::optional<Button> grasp_;  // what the pen holds on with, if it does: its tip, or a switch on its side
    SDL_PenID pen_no_ = 0;         // which pen that is. The two ends of one pen count as two
    bool has_pen_ = false;  // from then on fingers do not paint, as a palm that rests on the screen is one as well
    bool finger_ = false;   // it was a finger, and not the mouse, that took hold of something last
    Button finger_as_ = Button::Left;  // the button that the finger plays
};

}  // namespace app

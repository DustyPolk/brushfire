// Goes along the way of a stroke and decides where its stamps lie, and what each of them is like. It touches no tile.
// docs/brush-suite.md has the formulas.
//
// A walker is a value. To see what the stroke would be like if it ended now, a copy goes the rest of the way, and the
// walker itself has not moved.
#pragma once

#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "paint/brush.hpp"
#include "paint/finish.hpp"
#include "paint/point.hpp"
#include "paint/stamp.hpp"
#include "paint/trail.hpp"

namespace paint {

// What a brush paints with, 0xBBGGRR. The second one is for brushes that vary their color.
struct Colors {
    uint32_t first, second;
    Colors(uint32_t both) : Colors(both, both) {}
    Colors(uint32_t one, uint32_t other) : first(one), second(other) {}
};
// How the canvas is looked at when a stroke begins. The zoom tells how fast the hand is on the screen, and the lean how
// far something has to be turned on the canvas to be upright on the screen, in radians.
struct Seen {
    double zoom, lean = 0;
    bool flipped = false;
    Seen(double z) : zoom(z) {}
    Seen(double z, double l, bool f) : zoom(z), lean(l), flipped(f) {}
};

// What happens in a stroke, one thing after the other.
struct Move {
    enum What : uint8_t {
        Down,   // it begins here, with a stamp
        Along,  // it goes on to here
        Held,   // it stays where it is, but the tool is held differently now
        Spray,  // an airbrush leaves a stamp here by the clock, though the way does not go there yet
    } what;
    Link to;
};

// What a tool makes of the tip by how it is held, before speed, tapers and chance change that.
struct Nib { float radius, opacity, flow; };

class Walker {
public:
    Walker(const Brush& b, Colors colors, const Seen& seen, uint32_t seed);

    const Recipe& recipe() const { return is_; }  // what the brush is like, without what changes nothing in it
    Nib nib(float pressure, float tilt) const;
    // Whether a dot gets bigger, stronger or otherwise different if a pen presses harder than it did there.
    bool gets_more(const Link& dot, float pressure) const;

    // What all stamps have in common, and what becomes of the stroke as a whole as far as the brush decides that.
    Kit kit() const;
    Finish finish() const;
    bool is_plain() const;                   // `lay_dab` and `blend` can do all of it
    bool is_wet() const { return wet_; }     // its paint mixes with what is on the canvas, see wet.hpp
    bool smudges() const { return smudges_; }  // it blends, and not like the finger of `smear`
    float reach() const { return reach_; }     // then no stamp goes farther from its middle than this
    bool has_inks() const { return inks_ || wet_ || smudges_; }  // its stamps have colors of their own
    bool has_rim() const { return is_.wet_edges > 0 || is_.burnt_edges > 0; }

    // Goes over the first `n` of the next steps and adds their stamps. The steps after them are only looked at. Says
    // whether the way came to a place for stamps.
    bool go(std::span<const Move> next, size_t n, std::vector<Stamp>& out);
    // Goes over all of them, and there the stroke ends. So now it is known how long it is.
    void end(std::span<const Move> next, std::vector<Stamp>& out);
    // How many of the next steps leave the same stamps however the stroke goes on.
    size_t settled(std::span<const Move> next) const;
    bool waits() const { return needs_ > 0 || lag_ > 0; }  // whether that may be less than all of them
    void restart() { foot_ = {}; }

private:
    struct Here;    // all that the stamps on one place have in common
    struct Weave {  // a grain as it lies on the canvas
        const Copies* grain = nullptr;
        float gain = 1, lift = 0;  // for brightness and contrast
        double x = 0, y = 0;       // texels to a place
    };
    struct Mark { Point at; double way; };
    struct Foot {
        Link at{};                // walked up to here
        double way = 0;           // so far it is from the start
        bool down = false;        // the stroke has begun
        uint32_t places = 0;      // that got stamps
        double gap = 1;           // from the last place to the next
        double gone = 0;          // and how much of that is walked
        double last = 0;          // how far from the start the last place was
        double sharp = 0.5;       // for wet paint: so much of a pass of the tip has gone by without a blur
        bool square = false;      // the last stamp was one of one pixel
        int halvings = 0;         // of the next stamp, by how its gap was changed
        Stamp::Core filled = {};  // by the last stamp at full flow
        float filled_to = 0;      // with this opacity
        double whole = std::numeric_limits<double>::infinity();  // how long the stroke is, once that is known
        double widest = 0;        // where a stroke that is all taper is widest, until that is passed
        std::vector<Mark> marks = {};  // the last of the way, to tell which way it goes
        Point first{1, 0}, heading{1, 0};  // which way it goes at its start, and at the last place
        double turn = 0;          // the angle of that, counted on when it goes all the way round
        Point rolled{}, roll{};   // up to where the grain has rolled, and the texel that is there
    };

    void take_tip(const Seen& seen);
    void take_grain();
    void take_strength(float opacity);
    void take_colors(Colors colors);
    double far(const Link& a, const Link& b) const;
    bool along(const Link& to, std::vector<Stamp>& out);
    void place(const Link& l, double way, int halvings, std::vector<Stamp>& out, bool rests = false);
    Here here(const Link& l, double way);
    void measure(const Here& h, uint32_t number);
    float taper(double way) const;
    Point toward(double way) const;
    double on_screen(double turn) const;
    void add(const Here& h, uint32_t number, int halvings, std::vector<Stamp>& out);
    Tip round_of(float radius) const;
    double angle_of(const Here& h, uint32_t number) const;
    void turn_tip(Stamp& s, const Here& h, float radius, uint32_t number) const;
    float extent_of(double w, double h) const;
    void put_grain(Stamp& s, const Here& h, uint32_t number) const;
    void put_ink(Stamp& s, const Here& h, uint32_t number) const;
    void put_strength(Stamp& s, const Here& h) const;
    void put_water(Stamp& s, const Here& h, uint32_t number) const;

    // The brush, which stays the same for the whole stroke.
    Recipe is_;
    float size_, hard_, flow_;
    uint32_t seed_;
    double zoom_;
    bool flat_ = false;                 // the tip may be flattened
    Picture picture_;                   // of the tip, none for a round one that is never flattened
    float sides_ = 1;                   // how far the sides of the picture are from its middle, as a part of the radius
    float across_ = 1, down_ = 1;       // how much of a square the picture takes up
    double far_ = 1;                    // and how far from its middle it has anything, as a part of the way to its sides
    double angle_ = 0;                  // of the tip, before the way or the pen turn it
    double turned_ = 0;                 // how far the canvas is turned on the screen, for a tip that stays upright there
    bool mirrored_ = false;             // and whether it is mirrored before that
    bool follows_ = false;              // it matters which way the stroke goes
    double look_ = 0;                   // over so much of the way that is judged
    double start_ = 0, end_ = 0;        // how long the tapers are
    double needs_ = 0, lag_ = 0;        // how much of the way has to be known at first, and after each step
    double fades_ = 0;                  // after so much of the way nothing is left. 0 if it does not fall off
    double clearer_ = std::numeric_limits<double>::infinity();  // where it fades, after so much it is about a hundredth clearer
    bool evens_ = false;                // its gaps may be halved, as its stamps are all alike
    bool rubs_evenly_ = false;          // the same for a brush that smudges: its gaps are no wider than those of the finger
    bool adds_up_ = false;              // a stamp may count for several
    bool fills_ = false;                // a stamp at full flow leaves nothing to do in its core
    Weave weave_;
    Point offset_{};                    // the texel at which the grain begins
    float ink_[3] = {}, other_[3] = {};  // the color of the stroke and the second one, from 0 to 255
    bool inks_ = false, wet_ = false, smudges_ = false;
    float strength_ = 1, reach_ = 0;    // of a brush that smudges: the slider for its opacity, and how far the largest stamp goes
    Foot foot_;
};

// The second brush of a brush, as one of its own: only how much it covers counts.
Brush second_of(const Brush& b);
constexpr uint32_t SECOND_SEED = 0x5bd1e995u;  // what is added to the seed of the stroke for it, so that it has other luck

}  // namespace paint

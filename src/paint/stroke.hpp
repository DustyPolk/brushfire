// One stroke, from the moment the pen touches the canvas until it leaves.
//
// A stroke gathers how much of each pixel it covers, and paints the tiles from that and from what was on them before it
// began. So a stroke that crosses itself never gets darker than the opacity of the brush, but two strokes do.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "paint/brush.hpp"
#include "paint/cover.hpp"
#include "paint/point.hpp"
#include "paint/sheet.hpp"
#include "paint/smear.hpp"
#include "paint/stencil.hpp"
#include "paint/tip.hpp"
#include "paint/trail.hpp"

namespace paint {

// How a tool is held: how hard it is pressed, and how far a pen is from upright.
struct Held {
    float pressure, tilt = 0;
};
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
struct Cover {
    std::vector<float> amount, fine;  // one of the two: fine for Blend, amount for the others
    std::vector<float> settled = {};  // the amount in `ahead` without what is only painted ahead, while there is some
    Pixels before;                    // empty if there was no tile
    Patch dirty = NOTHING, hit = NOTHING, ahead = NOTHING;
    const Stencil::Part* within = nullptr;  // the part that paint may go on, if it may not go everywhere
    void add(Patch p) {
        dirty = joined(dirty, p);
        hit = joined(hit, p);
    }
    void set_aside(Patch p);  // before it is painted ahead
    void put_back();
};

struct Way {  // where a stroke went, and how the tool was held on the whole
    std::vector<Point> places;
    Held tool;
};

class Stroke {
public:
    // Nothing is painted before `touch_down`, `follow` or `redraw`. The sheet must stay where it is until the stroke
    // is finished, and so must the area that paint may go on, if there is one.
    Stroke(Brush b, Colors colors, bool locked, Seen seen, Touch t, const std::vector<float>& grain, Sheet& sheet, const Stencil* area = nullptr);

    const Brush& brush() const { return brush_; }
    Colors colors() const { return colors_; }
    Seen seen() const { return seen_; }
    Point tip() const { return {trail_.tip().x, trail_.tip().y}; }  // where the smoothed line is
    Point reached() const;                                          // where the line ends that is shown up to the hand
    size_t tiles() const { return covers_.size(); }  // how many it takes up room for

    void touch_down();          // puts the tip down where the stroke begins
    void follow(Touch t);       // the hand is at a new place, or presses differently
    void rest(uint64_t now);    // for every picture: lets the tip catch up, and an airbrush go on
    void lift();                // the hand leaves: the line goes on to where it was
    // Paints what was covered since the last time; once for every picture, not every event. While the hand is still
    // drawing, the line can be shown up to it, though the last part of it is not settled yet.
    void show(bool up_to_the_hand = false);
    std::vector<Old> finish();  // ends the stroke, and gives the tiles as they were

    // For shapes: a stroke along a given way, with the tool held the same everywhere.
    Way way() const;
    double radius_of(Held h) const;
    void redraw(const std::vector<Point>& way, Held h);

private:
    bool blends() const { return is_.does == Does::Blend; }
    struct Nib { float radius, opacity, flow; };
    Nib nib(float pressure, float tilt) const;
    void run(uint64_t until);
    void walk(uint64_t now);
    bool step(const Link& to);
    double ahead() const;
    void run_ahead();
    void fall_back();
    double far(const Link& a, const Link& b) const;
    void dab(Link l, int halvings);
    void end();
    void wipe();
    void lay(Point at, const Nib& n, const Tip& tip, int halvings);
    void mix(Point at, const Nib& n, const Tip& tip);
    void note(Link l);
    template <class F> void each_tile(Point at, double reach, F f);
    Cover* cover(Key k);

    Brush brush_;
    const Recipe& is_;  // what the brush is like
    Colors colors_;
    uint32_t paint_;  // 0 rubs out
    bool keeps_;      // the layer is locked
    Seen seen_;
    uint32_t seed_;   // of the noise that rounds soft paint
    std::map<Key, Cover> covers_;
    Trail trail_;
    std::vector<Link> way_;  // the pieces that are settled and not walked yet
    struct Core { Point at; double radius = 0, opacity = 0; };
    struct Foot {
        Link at;               // walked up to here
        double gap = 1;        // from the last dab to the next
        bool square = false;   // the last dab was of one pixel
        double gone = 0;       // and how far of that is walked
        int halvings = 0;      // how often the tool's own gap was halved for it
        Core filled = {};      // of the last dab at full flow
    } foot_;
    bool is_ahead_ = false;                  // the dabs are only for the next picture
    std::vector<std::vector<float>> spare_;  // room for amounts, to use again
    // As long as a pen is still where it was set down, the stroke begins again whenever it presses harder.
    Point down_;
    bool still_ = true;
    Held dot_{};               // how it was held for that dot
    std::vector<Link> begun_;  // the way so far
    uint64_t sprays_ns_;  // when an airbrush leaves a dab by itself, if there is none along the way before
    std::vector<Link> trace_;  // where the tip has been
    std::optional<Finger> finger_;
    std::vector<Rub> rubs_;  // what it still has to do before anything is shown
    bool loaded_ = false;  // the finger has come by paint
    const std::vector<float>& grain_;
    Sheet& sheet_;
    const Stencil* area_;
};

}  // namespace paint

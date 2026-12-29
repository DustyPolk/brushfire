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
#include "paint/tip.hpp"
#include "paint/trail.hpp"

namespace paint {

// How a tool is held: how hard it is pressed, and how far a pen is from upright.
struct Held {
    float pressure, tilt = 0;
};
struct Cover {
    std::vector<float> amount, fine;  // one of the two: fine for Blend, amount for the others
    Pixels before;                    // empty if there was no tile
    Patch dirty = NOTHING, hit = NOTHING;
    void add(Patch p) {
        dirty = joined(dirty, p);
        hit = joined(hit, p);
    }
};

struct Way {  // where a stroke went, and how the tool was held on the whole
    std::vector<Point> places;
    Held tool;
};

class Stroke {
public:
    // Nothing is painted before `touch_down`, `follow` or `redraw`. The sheet must stay where it is until the stroke
    // is finished.
    Stroke(Brush b, uint32_t color, bool locked, double zoom, Touch t, const std::vector<float>& grain, Sheet& sheet);

    const Brush& brush() const { return brush_; }
    uint32_t paint() const { return paint_; }
    double zoom() const { return zoom_; }
    Point tip() const { return {trail_.tip().x, trail_.tip().y}; }
    size_t tiles() const { return covers_.size(); }  // how many it takes up room for

    void touch_down();          // puts the tip down where the stroke begins
    void follow(Touch t);       // the hand is at a new place, or presses differently
    void rest(uint64_t now);    // for every picture: lets the tip catch up, and an airbrush go on
    void lift();                // the hand leaves: the line goes on to where it was
    void show();                // paints what was covered since the last time; once for every picture, not every event
    std::vector<Old> finish();  // ends the stroke, and gives the tiles as they were

    // For shapes: a stroke along a given way, with the tool held the same everywhere.
    Way way() const;
    double radius_of(Held h) const;
    void redraw(const std::vector<Point>& way, Held h);

private:
    struct Nib { float radius, opacity, flow; };
    Nib nib(float pressure, float tilt) const;
    void run(uint64_t until);
    void walk(uint64_t now);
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
    Feel feel_;
    uint32_t paint_;  // 0 rubs out
    bool keeps_;      // the layer is locked
    double zoom_;
    uint32_t seed_;   // of the noise that rounds soft paint
    std::map<Key, Cover> covers_;
    Trail trail_;
    std::vector<Link> way_;  // the pieces that are settled and not walked yet
    Link at_;                // walked up to here
    double gap_ = 1;         // from the last dab to the next
    bool square_ = false;    // the last dab was of one pixel
    double gone_ = 0;        // and how far of that is walked
    int halvings_ = 0;       // how often the tool's own gap was halved for it
    struct { Point at; double radius = 0, opacity = 0; } filled_;  // the core of the last dab at full flow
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
};

}  // namespace paint

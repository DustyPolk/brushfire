// One stroke, from the moment the pen touches the canvas until it leaves.
//
// A stroke gathers how much of each pixel it covers, and paints the tiles from that and from what was on them before it
// began. So a see-through brush gets no darker where a stroke crosses itself, only where two strokes do.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "paint/brush.hpp"
#include "paint/cover.hpp"
#include "paint/point.hpp"
#include "paint/sheet.hpp"

namespace paint {

// port: stroke types
struct Touch {
    double x = 0, y = 0;            // place on the canvas
    std::optional<float> pressure;  // 0..1; none for a mouse
    float tilt = 0;                 // degrees from upright; 0 if unknown
    uint64_t at_ns = 0;
};
// How a tool is held: how hard it is pressed, and how far a pen is from upright.
struct Held {
    float pressure, tilt = 0;
};
struct Node { double x, y; float radius, strength; };  // a place along the stroke
struct Link { double x, y; float pressure, tilt; };    // of the chain that the hand pulls the tip by
struct Trail {                                         // how far the tip trails the hand:
    double px, ms;                                     // some px of the screen, and as far as the hand goes in some ms
    double rest_ms;                                    // how long it takes to get most of the way to a hand that rests
    bool operator==(const Trail&) const = default;
};
Trail trail_of(bool pen, float smooth);
// The part of its pressure that a mouse has at some px a ms: all of it when it goes slowly, little when it is flicked.
float pressure_at(double speed);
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
    Point tip() const { return {links_.back().x, links_.back().y}; }
    size_t tiles() const { return covers_.size(); }  // how many it takes up room for

    void touch_down();          // puts the tip down where the stroke begins
    void follow(Touch t);       // the hand is at a new place, or presses differently
    void rest(uint64_t now);    // for every picture: lets the tip catch up, and an airbrush go on
    void lift();                // the hand leaves: the line goes on to where it was
    void show();                // paints what was covered since the last time; once for every picture, not every event
    std::vector<Old> finish();  // ends the stroke, and gives the tiles as they were

    // For shapes: a stroke along a given way, with the tool held the same everywhere.
    Way way() const;
    double reach_of(Held h) const;
    void redraw(const std::vector<Point>& way, Held h);

private:
    bool dabs() const { return feel_.piles || feel_.blends; }
    Node place(Link l) const;
    double behind() const;
    void pull(double part);
    void reach();
    void curve(Node a, Node c, Node b);
    void line(Node a, Node b);
    void spray(Node a, Node b);
    void dab(Node n, double since);
    void puff(Node n);
    void mix(Node n, double since);
    template <class F> void each_tile(Node a, Node b, F f);
    Cover* cover(Key k);

    Brush brush_;
    Feel feel_;
    uint32_t paint_;  // 0 rubs out
    bool keeps_;      // the layer is locked
    double zoom_;
    std::map<Key, Cover> covers_;
    Touch hand_;
    float pressure_, tilt_;
    std::vector<Link> links_;
    Trail trail_;
    double speed_ = 0;  // px a millisecond
    uint64_t at_ns_, puffed_ns_;
    Node from_, turn_;  // the line is drawn up to `from` and bends toward `turn`
    double gone_ = 0;   // way since the last dab
    bool moved_ = false, loaded_ = false;
    std::vector<Link> trace_;  // where the tip has been
    std::vector<float> carried_;
    const std::vector<float>& grain_;
    Sheet& sheet_;
};

}  // namespace paint

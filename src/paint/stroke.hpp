// One stroke, from the moment the pen touches the canvas until it leaves.
//
// A stroke gathers how much of each pixel it covers, and paints the tiles from that and from what was on them before it
// began. So a stroke that crosses itself never gets darker than the opacity of the brush, but two strokes do.
//
// Walkers decide on its stamps. Some of these depend on how the stroke goes on, as those of a taper at its end. They are
// laid anew for each picture and taken back after it, until the walkers have settled them.
#pragma once

#include <array>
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
#include "paint/trail.hpp"
#include "paint/walker.hpp"
#include "paint/wet.hpp"

namespace paint {

// How a tool is held: how hard it is pressed, how far a pen is from upright, which way it leans and how it is twisted, and
// how fast the hand is. See `Link`.
struct Held {
    float pressure, tilt = 0, toward = 0, twist = 0, speed = 0;
};
struct Cover {  // a tile that the stroke is on
    std::vector<float> fine;            // for Blend, see `refine`
    std::vector<float> planes, second;  // for the others: `Planes` in a row, and how much the second brush covers. Empty until something is laid
    Pixels before;                      // empty if there was no tile
    Patch dirty = NOTHING, touched = NOTHING;
    bool hit = false;                       // the stroke has been here, and not only ahead of the hand
    const Stencil::Part* within = nullptr;  // the part that paint may go on, if it may not go everywhere
    std::vector<uint32_t> waiting[2] = {};  // the stamps on it that are not laid yet, of the brush and of its second one
    void set_aside(Patch p, std::vector<float>& to) const;  // before it is painted ahead
    void put_back(Patch p, const std::vector<float>& from);
};

// What all chance in a stroke comes from, so that each has its own: it is told by where and when it began.
uint32_t lot_of(const Touch& t);

struct Way {  // where a stroke went, and how the tool was held on the whole
    std::vector<Point> places;
    Held tool;
};

class Stroke {
public:
    // Nothing is painted before `touch_down`, `follow` or `redraw`. The sheet must stay where it is until the stroke
    // is finished, and so must the area that paint may go on, if there is one. A shape has a lot already.
    Stroke(Brush b, Colors colors, bool locked, Seen seen, Touch t, const std::vector<float>& grain, Sheet& sheet, const Stencil* area = nullptr,
           std::optional<uint32_t> lot = {});

    const Brush& brush() const { return brush_; }
    Colors colors() const { return colors_; }
    Seen seen() const { return seen_; }
    uint32_t lot() const { return lot_; }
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

    // For shapes: a stroke along a given way, with the tool held the same everywhere. `redraw` finds out which stamps it has, and
    // each `go_on` lays some of them, so that nobody has to wait for all. The last one paints them, and says so.
    Way way() const;
    double radius_of(Held h) const;
    void redraw(const std::vector<Point>& way, Held h);
    bool go_on();
    bool is_behind() const { return behind_; }  // there is something left to do for `go_on`

private:
    struct Side {  // the brush, or its second one
        Walker walker;
        Kit kit;
        std::vector<Stamp> stamps = {};  // those that are not laid yet
        size_t settled = 0;              // the first of them, the others are only painted ahead
        std::vector<Stamp> later = {};   // the ones of a shape, and which of them is the next to be laid
        size_t next = 0;
    };
    const Walker& walker() const { return sides_[0].walker; }
    bool blends() const { return walker().recipe().does == Does::Blend; }
    bool has_finger() const { return blends() && !walker().smudges(); }  // of `smear`, which has its own way with tiles

    void run(uint64_t until);
    void walk(uint64_t now);
    void hold(uint64_t now);
    void take(const Move& s, uint64_t now);
    void settle();
    void end();
    void run_ahead();
    void wipe();
    void note(const Link& l);

    double work_of(size_t side, const Stamp& s) const;
    void share(size_t side, size_t from);
    void mix(const Stamp& s);
    template <class F> void each_tile(const Stamp& s, F f);
    Cover* cover(Key k);

    struct Job;
    void work_off(bool paints);
    void lay_waiting(Job& job) const;
    void paint_tile(Job& job) const;
    bool in_turn() const { return walker().is_wet() || walker().smudges(); }
    void lay_in_turn(size_t from, size_t to);
    void rub(size_t i);
    void soak(size_t i);
    template <class F> void change(size_t i, double many, F f);
    Canvas canvas() const;
    bool lay(size_t side, const Stamp& s, Key k, Cover& c, Patch on) const;
    Planes planes_of(Cover& c, size_t side) const;
    void color(Key k, Cover& c, uint32_t* to) const;

    Brush brush_;
    Colors colors_;
    Seen seen_;
    uint32_t seed_, lot_;  // of the noise that rounds soft paint, and of all chance
    Trail trail_;
    Link down_, last_;         // where it began, and where the way ends that the walkers know
    std::vector<Link> way_;    // the pieces that are settled and that the walkers do not know yet
    std::vector<Move> rest_;   // what they still have to go over, once more of the way is known
    std::vector<Side> sides_;
    std::optional<Walker> scout_;  // goes over every step of an airbrush at once, for the clock
    uint64_t sprays_ns_;       // when an airbrush leaves a stamp by itself, if there is none along the way before
    double work_ = 0, laid_ = 0;  // what the stamps come to that wait, and those that were laid since the last picture, see `work_of`
    bool behind_ = false;
    bool same_ = false;        // nothing has happened since the last picture, which went up to the hand
    // As long as a pen is still where it was set down, the stroke begins again whenever it presses harder. When a mouse leaves
    // that place it begins again as well, if its pressure is made up, as it sets off lightly.
    bool still_ = true;
    std::vector<Link> begun_;  // the way so far
    std::vector<Link> trace_;  // where the tip has been

    std::map<Key, Cover> covers_;
    bool plain_;      // see `Walker::is_plain`
    bool soft_;       // there is paint that needs `Noise`
    size_t planes_;   // how many there are of each tile
    Finish how_;      // for all tiles, but for where the grain and the noise are there
    std::vector<std::vector<float>> spare_;  // room to set tiles aside, to use again
    Load load_;       // what a brush with wet paint carries
    std::array<Carried, 3> carried_;  // and one that blends, see `rub`
    size_t holds_ = 0, kept_ = 0;     // which of them it has now, and which one before it was painted ahead
    std::optional<Finger> finger_;
    std::vector<Rub> rubs_;  // what it still has to do before anything is shown
    bool loaded_ = false;    // it has come by paint, which the finger can carry to where there is none
    Sheet& sheet_;
    const Stencil* area_;
};

}  // namespace paint

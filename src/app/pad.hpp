// Paper to try a brush on. It keeps its strokes as the hand made them, and paints them again whenever the brush is
// another one.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "paint/camera.hpp"
#include "paint/drawing.hpp"

namespace app {

class Pad {
public:
    // What the strokes on it are painted with.
    struct Look {
        paint::Brush brush;
        float pressure = 1;  // of a mouse, which cannot tell its own
        bool operator==(const Look&) const = default;
    };
    // Of w by h pixels, with some strokes on it already.
    Pad(paint::Colors colors, Look look, double w, double h);

    void resize(double w, double h);
    void use(Look look) { look_ = std::move(look); }  // all is painted with this from the next pictures on
    const Look& look() const { return look_; }
    void peek(std::optional<Look> other) { peek_ = std::move(other); }  // shows the strokes with that one, as long as there is one
    bool is_peeking() const { return peek_.has_value(); }
    paint::Colors colors() const { return colors_; }

    // The hand paints on it. Places are those of the drawing.
    void press(const paint::Touch& t);
    void follow(const paint::Touch& t);
    void lift();

    void clear();
    void show_examples();  // instead of what is there, in a size that fits the brush
    void tick(uint64_t now_ns);
    bool is_busy() const { return drawing.is_drawing() || run_ || !shows(wanted()); }  // it is not painted as it should be yet

    paint::Drawing drawing;
    uint64_t no;  // of the drawing: another one whenever all was painted again
    paint::Camera camera;

private:
    struct Stroke {
        std::vector<paint::Touch> way;
        paint::Seen seen;
    };
    // All is being painted again, on a drawing that is not shown before it is done.
    struct Run {
        Look look;
        paint::Drawing drawing;
        size_t stroke = 0, touch = 0;  // the next one
    };
    // What was there before all was painted again. If it is wanted once more, it is back at once.
    struct Last {
        Look look;
        paint::Drawing drawing;
    };
    const Look& wanted() const { return peek_ ? *peek_ : look_; }
    bool shows(const Look& look) const { return shown_ == look; }
    bool bring_back();
    void begin();
    void go_on();
    void lay_ground();
    // Paints each stroke of a hand by itself: `ms` long, with `place` telling where the hand is at a time from 0 to 1.
    template <class F> void add(int ms, F place);

    paint::Colors colors_;
    Look look_;
    std::optional<Look> peek_;
    double w_, h_;
    std::vector<Stroke> strokes_;
    bool untouched_ = true;         // there are only the examples, as they were laid out
    paint::Layer ground_;           // some colors for brushes that need something to work on
    std::optional<Look> shown_;     // what the drawing was painted with. None if something else changed since
    std::optional<Run> run_;
    std::optional<Last> last_;      // of the same strokes
};

}  // namespace app

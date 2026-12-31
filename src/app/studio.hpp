// The studio: a brush is made or changed in here, and tried on a pad beside its settings. It fills the window, and while it
// is open it gets all that the hand does. Like `App` it knows neither SDL nor files. What it cannot do itself it leaves as
// what it `wants`.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "app/hand.hpp"
#include "app/keys.hpp"
#include "app/line.hpp"
#include "app/pad.hpp"
#include "app/panels.hpp"

namespace app {

class Studio {
public:
    // What it is opened with: a brush of the library, or a new one that has no id yet.
    struct Subject {
        std::string id, set;             // and the set that it is in, or goes into
        paint::Brush brush;
        paint::Make origin;              // what "Reset" leads back to
        std::vector<paint::Make> others;  // brushes that can become the second one of this
    };
    Studio(Subject subject, paint::Colors colors, double w, double h, double scale);  // in a window of w by h units

    enum class Panel { Question, Bar, Sections, Settings, Words, Foot };
    enum class What {
        // On the bar. `Title` is the name of the brush, and `Copy` keeps it as a new one.
        Undo, Redo, Reset, Title, Copy, Cancel, Done,
        // On the left: which of the two brushes the settings are of, and which of their sections is shown.
        Which, Section,
        // In the middle, by the number of the setting in the table. `Name` is all of its row that is nothing else, `List` opens
        // a long list of choices, and `Choice` is one of them.
        Heading, Name, Slider, Number, Switch, List, Choice,
        // The tip is picture 0 and the grain picture 1. A `Source` comes with the app, but 0 is none. A `Found` one is from
        // elsewhere.
        Picture, Source, Found, FromFile, FromCanvas,
        // The line for the pressure.
        Square, Knot, Straight,
        // The second brush, which can begin as one of the others.
        AddSecond, Other, ToSecond, DropSecond,
        // Below the pad.
        Size, Opacity, Pressure, Clear, Examples, Before, Paper,
        // To the question, counted from the left.
        Answer,
        Blank,
    };
    struct Spot {
        What what;
        size_t n = 0;       // which one, if there are more
        size_t choice = 0;  // of that setting
        bool operator==(const Spot&) const = default;
        bool is_setting() const;  // or a part of its row, and `n` is its number
    };
    struct Part {
        Spot spot;
        Frame at;
        bool operator==(const Part&) const = default;
    };

    // What happens. Places are in pixels of the window.
    void resize(double w, double h, double scale);
    void press(Button button, const Hand& hand);
    void follow(const Hand& hand);
    void release(Button button, const Hand& hand);
    void lose_hand();
    void leave_window();
    void wheel(double dx, double dy, const Hand& hand, Mods mods);
    void key(uint32_t key, Mods mods, bool again);
    void key_up(uint32_t key);
    void lose_keys() { space_ = false; }
    void write(std::string_view text);
    void tick(uint64_t now_ns);
    void close();                          // somebody wants it gone, so it asks if something would be lost
    void take_picture(paint::Picture p);   // that it wanted

    // What the app has to do now. `Keep` saves the brush, and `Copy` saves it as a new one. After these it is closed.
    enum class Wants { Nothing, Keep, Copy, Close, PictureFile, CanvasPicture };
    Wants wants = Wants::Nothing;

    // What there is to see.
    const Subject& subject() const { return subject_; }
    const paint::Recipe& recipe() const { return *make_; }
    const paint::Recipe& shown() const { return second ? *make_->second : *make_; }  // the one that the settings are of
    paint::Brush brush() const { return pad.look().brush; }                          // the way it is on the pad
    bool is_new() const { return subject_.id.empty(); }
    bool is_changed() const { return !(*make_ == *first_); }
    bool can_undo() const { return !done_.empty(); }
    bool can_redo() const { return !undone_.empty(); }
    bool can_reset() const { return !(*reset() == *make_); }
    bool differs(paint::Section s) const;  // whether something in it is not as in a new brush
    bool counts(paint::Section s) const;   // whether it has anything for the brush that is shown
    bool wants_grain() const { return section == paint::Section::Grain; }

    Frame frame(Panel p) const;              // empty for a question that is not asked
    std::vector<Part> parts(Panel p) const;  // places are on the panel, and those of the settings before they are scrolled
    std::optional<Frame> where(Spot s) const;  // in the window. None if it is not there or not in sight
    Frame paper() const;                       // the pad, in whole pixels of the window
    double scroll() const { return scroll_; }
    double settings_h() const;                 // of all that can be scrolled through
    std::optional<Spot> lit() const;           // what the hand holds, or else what the pointer is on
    std::string words() const;                 // about that
    std::string idle() const;                  // and why it does nothing, or ""
    Cursor cursor() const;
    std::optional<Ring> ring() const;          // the outline of the brush around the pointer
    bool is_holding() const { return !std::holds_alternative<Nothing>(hold_); }
    bool is_busy() const { return pad.is_busy() || lacks_source() || looks_back() != pad.is_peeking(); }
    bool is_pen() const { return pen_; }       // the hand can tell itself how hard it presses
    // The pictures to choose from. One of the app's own is nullptr as long as it is not made yet.
    paint::Picture source(size_t n, bool grain) const;
    const std::vector<paint::Picture>& found(bool grain) const { return found_[grain]; }
    const std::vector<paint::Make>& others() const { return subject_.others; }

    double w, h, scale;
    paint::Section section = paint::Section::Stroke;
    bool second = false;            // the settings are those of the second brush
    std::optional<Spot> open;       // the list that is unfolded, by what unfolds it
    struct Typing {
        Spot spot;
        Line line;
        bool operator==(const Typing&) const = default;
    };
    std::optional<Typing> typing;   // the name of the brush, or a number
    std::optional<Spot> hover;      // none on the pad and outside of the window
    bool dark;                      // the paper is
    bool asks = false;              // whether the changes should be saved
    Pad pad;

private:
    struct Nothing {};
    struct Pressing { Spot spot; };
    struct Sliding { Spot spot; uint64_t run; paint::Make from; };
    struct Bending { std::vector<paint::Bend::Knot> others; float least, most; uint64_t run; };  // a knot, which stays between two others
    struct Painting {};
    struct Panning { double x, y; };
    using Hold = std::variant<Nothing, Pressing, Sliding, Bending, Painting, Panning>;

    // A way back: what the brush was like, and where in the studio it was changed.
    struct Step {
        paint::Make make;
        paint::Section section;
        bool second;
        double scroll;
    };

    // Where things are.
    struct Rows;
    std::vector<Part> setting_parts() const;
    void add_picture(Rows& rows) const;
    void add_pressure(Rows& rows) const;
    void add_second(Rows& rows) const;
    void add_setting(Rows& rows, size_t i) const;
    void add_choices(Rows& rows, size_t i) const;
    std::optional<Spot> spot_at(double x, double y) const;
    void point(const Hand& hand);
    void point();
    void scroll_to(double y);
    void unfold(Spot spot);
    void show(paint::Section s, bool of_second);

    // The hand.
    void press_on(Spot spot, const Hand& hand, bool twice);
    void click(Spot spot);
    void slide(const Sliding& held, const Hand& hand);
    void grab_knot(Spot spot, const Hand& hand, bool twice);
    void bend(const Bending& held, const Hand& hand);
    paint::Bend::Knot knot_at(const Hand& hand) const;
    void zoom_by(double factor, const Hand& hand);
    paint::Touch touch(const Hand& hand) const;

    // The brush.
    paint::Make reset() const;
    template <class F> paint::Make changed(const paint::Make& from, F f) const;
    template <class F> void change(F f, uint64_t run = 0) { adopt(changed(make_, f), run); }
    void set(size_t setting, float value, uint64_t run = 0);
    void adopt(paint::Make next, uint64_t run = 0);
    void take(paint::Make next);
    void turn_back(std::vector<Step>& from, std::vector<Step>& to);
    void size_by(int steps);
    void use(paint::Brush brush, float pressure);
    void type(Spot spot, const std::string& text);
    void end_typing(bool keep);
    void answer(size_t i);
    void keep_found(const paint::Picture& p, bool grain);
    bool lacks_source() const;
    bool looks_back() const;  // the hand holds the button for that
    std::string beyond_hand(std::string_view key) const;
    std::string beyond_color(std::string_view key) const;

    Subject subject_;
    paint::Make make_, first_;  // the brush as it is now, and as it was at the start
    std::vector<Step> done_, undone_;
    uint64_t run_ = 0, runs_ = 0;  // changes with the same number are one step
    double scroll_ = 0;
    Hold hold_ = Nothing{};
    Button holds_with_ = Button::Left;
    std::optional<paint::Point> pointer_;
    struct Press {
        Spot spot;
        paint::Point at;
        uint64_t at_ns;
    };
    std::optional<Press> last_press_;
    // What the wheel does to a slider is one step as long as the pointer stays there.
    struct Wheeling {
        Spot slider;
        paint::Point from;
        double rest;   // of a step
        uint64_t run;
    };
    std::optional<Wheeling> wheeling_;
    bool space_ = false, pen_ = false;
    float tilt_ = 0;
    std::array<std::vector<paint::Picture>, 2> found_;
    std::array<size_t, 2> made_{};  // so many of the app's own pictures are there to be shown
};

}  // namespace app

// What the app is doing: the drawing, the tools, and what the hand holds. Nothing in here knows of SDL or of files: what
// it cannot do itself it leaves as a `Wish`.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "app/keys.hpp"
#include "app/library_panel.hpp"
#include "app/line.hpp"
#include "app/panels.hpp"
#include "app/previews.hpp"
#include "app/report.hpp"
#include "paint/camera.hpp"
#include "paint/drawing.hpp"
#include "paint/library.hpp"

namespace app {

class Studio;

// The color as the canvas has it, 0xBBGGRR, or back.
constexpr uint32_t swapped(uint32_t rgb) { return (rgb & 255) << 16 | (rgb & 0xff00) | (rgb >> 16 & 255); }

// `Pick` takes up a color from the canvas. A mouse has no button for it, but a pen has a switch.
enum class Button { Left, Middle, Right, Pick };

// Where the mouse or the pen is, in pixels of the window.
struct Hand {
    double x = 0, y = 0;
    std::optional<float> pressure = {};  // none if it cannot be told, as by a mouse
    float tilt = 0;                      // of a pen, in degrees from upright
    bool eraser = false;                 // the pen is held the other way round
    uint64_t at_ns = 0;
    float toward = 0;                    // which way the top of the pen leans: 0 to the right, a quarter down, and so on
    float twist = 0;                     // how far it is turned around itself, clockwise, in whole turns as well
};

// What the app needs done outside of its window. The last two are for the studio, which wants a picture for its brush.
enum class Wish {
    Nothing, Open, Save, SaveAs, Export, Paste, AddRef, StopPicking, FullScreen, Quit, ImportBrushes, ExportBrushes, OpenPicture, CutPicture
};
// What is about to do away with the drawing.
enum class Next { New, Open, Quit };
// What the app can ask: whether to save before the drawing is gone, or which part of it to make a picture of.
struct Question {
    bool exports = false;
    Next next = Next::New;  // if it is about leaving
    bool operator==(const Question&) const = default;
};
enum class Cursor { Arrow, Cross, Move };

class App {
public:
    App(double w, double h, double scale);  // in a window of w by h pixels
    App(App&&);
    ~App();

    // What happens. Places are in pixels of the window.
    void resize(double w, double h, double scale);
    void press(Button button, const Hand& hand);
    void follow(const Hand& hand);
    void release(Button button, const Hand& hand);
    void lose_hand();  // it is gone without having let go: what it drew stays, but no button that it was on counts
    void leave_window();
    void wheel(double dx, double dy, const Hand& hand);
    void key(uint32_t key, Mods mods, bool again);  // `again`: it repeats because it is held
    void key_up(uint32_t key, Mods mods);
    void lose_keys();  // those that are held go up without a word when the window is left
    void write(std::string_view text);
    void tick(uint64_t now_ns);

    // What the world outside answers.
    void say(std::string note);
    void tell(Report r);  // what is too long for a note
    void go_away(bool away);
    void has_saved(const std::string& path);
    void has_not_saved() { after_saving_.reset(); }
    void show(paint::Drawing drawing, paint::Camera camera, const std::string& path);
    // Shows a drawing that an earlier app could not save any more. It belongs to the file at `path`, if there is one.
    void bring_back(paint::Drawing drawing, paint::Camera camera, const std::string& path);
    // On the middle of what is seen of the canvas, and smaller if it is too large for that.
    void place_reference(const std::string& name, uint32_t w, uint32_t h, std::vector<uint8_t> pixels, std::vector<uint8_t> raw);
    // Does something that does away with the drawing, but asks first if some of it is not saved.
    void leave_for(Next next);
    void let_go();  // the app ends right now, whatever the hand is doing

    // What is there to see.
    const paint::Brush& brush() const { return library.find(in_hand)->brush; }
    std::optional<Frame> frame(Panel p) const;  // where a panel is, in units; none while it is closed
    std::vector<Part> parts(Panel p) const;
    std::vector<std::string> brush_rows() const;  // the brushes on the Brush panel: those that are pinned, and the one in the hand
    std::vector<uint64_t> rows() const;      // the layers that have a row in sight, from the top one down
    std::vector<uint64_t> ref_rows() const;  // the same for reference images
    size_t first_row() const;                // so many are above the first one in sight
    size_t first_ref_row() const;
    size_t report_rows() const;              // of the report, so many are in sight, below the ones that are above
    size_t first_report_row() const;
    bool is_waiting() const { return away || question; }  // for an answer, before anything else works
    bool is_busy() const;  // needs one picture after the other
    bool is_behind() const { return behind_; }  // the strokes of some brushes that are in sight are not painted yet
    bool is_holding() const;
    bool is_unsaved() const { return !saved_ || !(*saved_ == drawing.mark()); }
    std::string name() const;        // of the drawing's file, or what a drawing without one is called
    paint::Camera upright() const;   // how the canvas is looked at, but without a turn: that is what goes into files
    Cursor cursor() const;
    std::vector<paint::Handle> handles() const;  // of the shape, piece or image that can be changed
    std::optional<paint::Grip> grip() const;     // the handle that is held, or else the one that the hand would get
    // Boxes by their corners: the one that the handles are on, and the part of the canvas that is being chosen.
    std::optional<std::array<paint::Point, 4>> handle_box() const, cut_box() const;
    std::vector<paint::Point> rope() const;  // the line that is being drawn around something
    struct Ring {
        paint::Point at;
        double r;
        bool operator==(const Ring&) const = default;
    };
    std::optional<Ring> ring() const;  // the outline of the brush around the pointer; none where it would not paint
    // A smoothed line trails the pointer. This goes from the one to the other, and says how well it should show.
    struct Tether {
        paint::Point from, to;
        float shows;
    };
    std::optional<Tether> tether() const;
    paint::Joins joins_now() const;  // with the keys that are held

    void take(const std::string& id);  // a brush of the library into the hand
    // Makes the brush in the hand rub out or blend for now, or no longer. It stays what it is in the library.
    void borrow(paint::Does does);
    paint::Brush wielded() const;  // the brush in the hand with that
    bool does_already(paint::Does does) const { return brush().make->does == does; }  // so there is nothing to borrow
    void change_brush(const std::string& id);  // opens the studio with a brush of the library
    void make_brush(const std::string& set);   // or with a new one, which goes into that set once it is done

    // The library.
    void show_library(paint::Library other);  // instead of the one that is there
    void renew_library(paint::Library other);  // the same one, after another window of the app has changed it
    void open_library();
    void close_library();
    void show_brush(const std::string& id);   // gets its row into sight
    void open_group(const Group& g);
    std::string free_set_name(std::string name) const;  // the same with a number, if there is a set of that name already
    std::vector<Group> groups() const;             // the rows on the left
    std::vector<std::string> shown_brushes() const;  // and all of those on the right
    const paint::Set* open_set() const;            // nullptr if the library shows something else
    const paint::Entry* marked_brush() const;      // the one in the hand, if it is among those that are shown
    Stock stock() const;
    bool can(Act act) const;                       // whether that button does anything now
    std::optional<Goal> goal() const;              // where the hand would put what it drags
    std::string dragged() const;                   // the name of that, or nothing
    bool is_writing() const;                       // letters are text, and no commands
    void choose(uint32_t rgb);
    void swap_colors() { std::swap(color, second); }
    paint::Colors colors() const { return {swapped(color.rgb()), swapped(second.rgb())}; }  // as the canvas has them
    void show_all();

    paint::Drawing drawing;
    uint64_t drawing_no = 0;  // goes up when another drawing is shown
    paint::Camera camera;
    paint::Library library{paint::shipped_brushes()};
    std::string in_hand = library.pins().front();  // the brush, which is always one of the library
    std::optional<paint::Does> borrowed;           // what it does for now instead of what it is made to do
    Previews previews;
    Browse browse;
    Draws draws = Draws::Free;
    Outline outline = Outline::Freehand;            // around the next area that is selected
    paint::Joins joins = paint::Joins::New;         // and what becomes of the one that is
    look::Hsv color{0.63, 0, 0};
    look::Hsv second{0, 0, 1};                      // brushes can vary toward this one
    std::vector<uint32_t> recent;  // the colors that were painted with last
    double w, h, scale;            // the window in units, and how many of its pixels make up a unit
    std::optional<uint64_t> selected_ref;  // the reference image whose handles are shown
    std::optional<uint64_t> naming;        // the layer that is being given a name
    Line line;                             // and that name so far
    std::optional<paint::Point> pointer;   // none while it is outside of the window
    std::optional<Spot> hover;
    bool picking = false;  // the next click takes up a color
    bool cutting = false;  // the hand is to choose what is in the next picture
    std::string path;      // the file that the drawing is kept in, if there is one yet
    bool away = false;     // a file is being picked in another window
    std::optional<Question> question;
    std::optional<paint::Area> part;  // of the canvas, for the next picture; none for all that is drawn
    bool bare = false;                // it is to be without paper
    std::string note;
    uint64_t note_until = 0;  // 0 until the next picture
    Report report;
    // The brush or the set that is to be exported, by its id.
    struct Parcel {
        std::string id;
        bool is_set = false;
    } parcel;
    Wish wish = Wish::Nothing;
    std::unique_ptr<Studio> studio;  // while it is open, it gets all that the hand and the keys do

private:
    // What the hand is holding on to.
    struct Nothing {};
    struct Stroking {};
    // A pen has only just touched, and does not press as hard yet as it is about to. A straight line waits for that.
    struct Ruling {
        paint::Point from;
        Hand to;         // with the hardest press so far
        uint64_t until;  // unless it presses harder than this:
        float pressed;
    };
    struct Panning { double x, y; };      // by the pixel that was under the hand last
    struct Turning { double behind; };    // around the middle of the window; so far the canvas is behind the hand
    struct Pressing { Spot spot; };       // a thing on a panel
    struct Dragging { Panel panel; double x, y; };              // by a place on it
    struct Carrying { uint64_t id; double y; bool goes; };      // a layer by its row; it goes along once the hand is some way off
    struct Moving { std::string id; bool is_set; double x, y; bool goes; };  // a brush of the library or a set, in the same way
    struct Dropping {};                                         // nothing, but the color under it is taken up
    struct Shaping { paint::Point from; bool begun; };          // the far corner of a new shape
    struct Pulling { paint::Grip grip; paint::Point from; };    // a handle
    struct Cutting { paint::Point from; };                      // the far corner of a part of the canvas
    struct Roping { paint::Point from; Outline outline; paint::Joins joins; };  // the end of a line around something
    struct Posing { uint64_t id; paint::Grip grip; paint::Point from; paint::Pose start; };  // a reference image
    using Hold = std::variant<Nothing, Stroking, Ruling, Panning, Turning, Pressing, Dragging, Carrying, Moving, Dropping, Shaping, Pulling,
                              Cutting, Roping, Posing>;
    template <class... T>
    bool holds() const { return (std::holds_alternative<T>(hold_) || ...); }

    struct Place { double x = 0, y = 0; bool open = true; };

    // Panels.
    void arrange(bool in_columns = false);
    void make_room();
    double width_of(Panel p) const;
    double height_of(Panel p) const;
    std::vector<Previews::Want> strokes_in_sight() const;
    Place kept_in(Panel p, Place at) const;
    Place& place_of(Panel p) { return places_[size_t(p) - 1]; }
    const Place& place_of(Panel p) const { return places_[size_t(p) - 1]; }
    void toggle(Panel p);
    std::optional<Spot> spot_at(double x, double y) const;
    void point();  // finds out again what the pointer is on
    size_t row_count() const;
    size_t ref_row_count() const;
    void press_on(Spot spot, const Hand& hand);
    void slide(Spot spot, const Hand& hand);
    void click(Spot spot);

    // The hand.
    paint::Point place_at(double x, double y) const { return camera.to_canvas(x, y); }
    paint::Touch touch(const Hand& hand) const;
    paint::Seen seen() const { return {camera.zoom, camera.lean(), camera.flipped}; }
    paint::Brush held_brush() const;
    bool drops() const;
    bool takes_aim() const;
    void put_down(const Hand& hand, std::optional<paint::Point> from);
    void rule();
    bool layer_takes_paint();
    void fill_at(const Hand& hand);
    paint::Area sight() const;
    void draw_as(Draws d);
    void toggle_draws(Draws d) { draw_as(draws == d ? Draws::Free : d); }
    void stretch();
    void perfect();

    // Areas, and pieces of a layer.
    bool can_select();
    void select_all();
    void take_up();
    void throw_rope(const Hand& hand);
    void close_rope();
    void next_outline();
    void invert_area();
    void delete_piece();
    bool over_piece() const;

    void put_report();
    void scroll_report(double rows);

    // Reference images.
    const paint::Reference* chosen_ref() const { return selected_ref ? drawing.reference(*selected_ref) : nullptr; }
    void select_ref(uint64_t id);
    void delete_ref(uint64_t id);
    void scroll_refs_by(double rows);
    void reveal_ref();
    bool over_ref() const;

    // The view.
    paint::Point middle() const { return {w * scale / 2, h * scale / 2}; }
    double angle_of(const Hand& hand) const;
    void turn_view(double turn);
    void zoom_by(double factor, double x, double y);
    void zoom_home();

    // The tools.
    paint::Brush& sliders() { return *library.sliders(in_hand); }
    std::string rubber() const;
    void toggle_eraser();
    void grow(double steps);
    void steady(double steps);
    void harden(double steps);
    void paint_with(look::Hsv c);
    void take_color(const Hand& hand);
    paint::Colors use_color();
    void remember(uint32_t rgb);

    // The library.
    void put_library();
    void mend();
    bool pressed_again(const std::string& what, const Hand& hand);
    void press_library(Spot spot, const Hand& hand);
    void sort_in(const Moving& m, const Goal& g);
    double list_passes() const;
    bool over_groups() const;  // the list on the left is the one that the wheel turns, or that a set is dragged along
    void scroll_library(bool left, double rows);
    void slide_library(Spot bar, double y);
    Line& typed();
    void has_typed();
    void name_it(Browse::Types what);
    void take_found();
    void end_typing(bool keep);
    void act(Act what);
    void send(Parcel what);
    void pin(const std::string& id, bool on);
    void delete_brush(const std::string& id);
    void delete_set(const std::string& id);
    void bring_back_brushes();

    // Layers.
    void press_layer(uint64_t id, const Hand& hand);
    void end_naming(bool keep);
    void carry(uint64_t id);
    double rows_pass() const;
    void scroll_by(double rows);
    void reveal();
    void toggle_lock();
    void toggle_clip();
    void delete_layer(uint64_t id);

    // The drawing.
    void undo() { if (drawing.undo()) has_turned(); }
    void redo() { if (drawing.redo()) has_turned(); }
    void has_turned();
    void go(Next next);
    void answer(uint64_t i);
    void ask_export();
    std::optional<paint::Area> cut_area() const;
    void end_cut();

    // The studio.
    void open_studio(const std::string& id, const std::string& set);
    bool studio_waits() const;  // for what happens next. It does not while a file is picked for it
    void heed_studio();
    void keep_brush(bool as_new);
    // Whatever happens goes to the studio, if it waits for that. Says whether it does.
    template <class F> bool to_studio(F f) {
        if (!studio_waits()) return false;
        f();
        heed_studio();
        return true;
    }

    // Keys.
    // Whether Escape would find nothing to get rid of on the canvas.
    bool is_at_rest() const {
        return !is_holding() && !picking && !selected_ref && !drawing.has_handles() && !drawing.area() && draws == Draws::Free;
    }
    void hold_down(Mods mods);
    void command(uint32_t key, Mods mods);
    void letter(uint32_t key);

    std::optional<paint::Point> left_off_;    // where the hand let go of its last line in this drawing
    // Brushes that were in the hand: the one before the last eraser, the last one that painted with the chosen color, and
    // the last eraser. They may be gone from the library.
    std::string former_ = in_hand, painter_ = in_hand, eraser_;
    std::vector<paint::Point> lasso_;         // what the line around something went through so far
    std::array<Place, 6> places_;             // Brush, Color, Layers, References, the library and the report
    bool tidy_ = true;                        // the app still sees to that itself
    size_t pins_ = library.pins().size();     // what the panels below the Brush panel make room for: so many pinned brushes,
    bool extra_ = false;                      // and one that is not
    bool behind_ = false;
    bool refs_dismissed_ = false;             // the user closed the References panel by hand
    double scroll_ = 0, ref_scroll_ = 0, report_scroll_ = 0;  // so many rows are above the ones in sight
    uint64_t scrolled_ns_ = 0;                // when that last changed by itself
    std::optional<std::pair<uint64_t, uint64_t>> last_row_;  // the one that was pressed last, and when
    std::optional<std::pair<std::string, uint64_t>> pressed_;  // the same in the library
    Hold hold_ = Nothing{};
    Button holds_with_ = Button::Left;
    bool turned_ = false;  // the pen is held the other way round
    float tilt_ = 0;
    bool space_ = false;
    Mods mods_;
    std::optional<paint::Mark> saved_;  // what of the drawing is in its file; none if it is not in any
    std::optional<Next> after_saving_, after_studio_;
};

// Looks closer by a factor at what is under a pixel, and stops for a moment where the canvas is as big as life.
void look_closer(paint::Camera& camera, double factor, double x, double y);

// The name of a file without the folders it is in.
std::string last_part(const std::string& path);

constexpr double GAP = 8;  // units between the panels
constexpr uint64_t TWICE_NS = 400'000'000;  // two presses that are no farther apart than this belong together

}  // namespace app

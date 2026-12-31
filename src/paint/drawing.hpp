// A drawing: its layers, the stroke that is being made on one of them, and the way back.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "paint/history.hpp"
#include "paint/layer.hpp"
#include "paint/lift.hpp"
#include "paint/reference.hpp"
#include "paint/shape.hpp"
#include "paint/stencil.hpp"
#include "paint/stroke.hpp"
#include "paint/tries.hpp"

namespace paint {

// What a file has to hold of a drawing, boiled down. It is another one after any change that is worth saving.
struct Mark {
    uint64_t state = 0;
    std::vector<uint64_t> hidden, locked, hidden_refs;
    bool shape = false;
    bool operator==(const Mark&) const = default;
};

// What became of filling a place. `Same` means that it was that way already.
enum class Filled {
    Done,
    Same,
    Open,  // the place goes on without an end
    Vast,  // it may have an end, but too far away
    Beside,  // it is not in the selected area
};
// What became of taking up a piece of a layer.
enum class Picked {
    Done,
    Nothing,  // there is nothing in that place
    Vast,     // it has more pixels than can be dealt with
};

class Drawing {
public:
    // With these layers, of which the one at `at` is marked. Without any, there is one that is empty.
    explicit Drawing(std::vector<Layer> layers = {}, size_t at = 0, std::vector<Reference> references = {});

    const std::vector<Layer>& layers() const { return layers_; }  // from the lowest up; never empty
    size_t at() const { return at_; }                             // the marked one, that is painted on
    const Layer& layer() const { return layers_[at_]; }
    const std::vector<Reference>& references() const { return references_; }  // from the lowest up
    const History& history() const { return history_; }
    Mark mark() const;

    // What the hand does.
    void press(Brush brush, Colors colors, Seen seen, Touch t);
    void follow(Touch t);
    void tick(uint64_t now_ns);  // once a picture: time went by, so paint what is covered by now
    void lift();                 // ends the stroke or whatever else the hand was changing
    void settle();               // the hand is done with all that it was making
    bool is_drawing() const { return stroke_ != nullptr; }
    bool is_behind() const { return live_ && (live_->stale || live_->stroke.is_behind()); }  // a shape needs more than one picture
    // Where the stroke that is being made has got to, and where the line ends that is shown of it.
    std::optional<Point> tip() const, reached() const;

    // Fills the place around a pixel on the marked layer, up to where the layers look different, or clears it if there
    // is no color. `sight` is where the lines around it are looked for first.
    Filled fill(int64_t x, int64_t y, std::optional<uint32_t> color, Area sight);

    // Shapes and pieces both have handles, and can be changed until something else is painted.
    bool has_handles() const { return live_ || lifted_; }
    // Pulls it by a handle, from where the hand took hold of it to where the hand is now. That is one change until
    // `lift`, however often it goes on.
    void pull(Grip g, Point from, Point to, bool alter);
    // What it can be held by. `unit` is how many places a unit of the screen covers.
    std::vector<Handle> grips(double unit) const;
    std::optional<std::array<Point, 4>> frame(double unit) const;  // the box that the handles are on, if there is one

    bool has_shape() const { return live_ != nullptr; }
    // `at_ns` is when the hand went down for it. As with a stroke, that tells what comes by chance, which stays the same
    // while the shape is changed.
    void begin_shape(Shape shape, Brush brush, Colors colors, Seen seen, uint64_t at_ns = 0);
    void reshape(Shape shape);  // while it is first dragged out: there is no way back to what it was
    // Makes the last stroke into the shape it was meant to be, or a shape into a more regular one. Says whether there
    // was anything to do that with.
    bool perfect();
    // Takes up what the marked layer has in the selected area, or all of it if there is none.
    Picked take_up();
    bool has_moved_piece() const { return lifted_ && lifted_->has_moved(); }
    // Whether a place is in the box around the piece, which is wide enough to take hold of a thin one.
    bool holds(Point p, double unit) const;
    void delete_piece();

    // The area that is selected, or nullptr. Paint only goes there, on any layer. It is no part of what is drawn, so there
    // is no way back to another one. A piece that was moved takes it away.
    const Stencil* area() const { return area_.get(); }
    uint64_t area_no() const { return area_no_; }  // another number for every area
    void select(std::vector<Point> around, Joins how);
    void invert_area();
    void drop_area();

    bool undo();
    bool redo();
    bool can_undo() const;
    bool can_redo() const;

    // Layers. Showing and locking one is no step.
    void choose(uint64_t id);
    void toggle_layer(uint64_t id);
    void toggle_lock(uint64_t id);
    void add_layer();
    void delete_layer(uint64_t id);
    void rename_layer(uint64_t id, const std::string& name);
    void mix_layer(Mix mix);  // the marked one
    void clip_layer(bool on);  // the marked one as well
    bool is_clipped(size_t i) const { return paint::is_clipped(layers_, i); }
    const Layer& base_of(size_t i) const { return layers_[paint::base_of(layers_, i)]; }
    bool shows(size_t i) const { return paint::shows(layers_, i); }  // or it is hidden, or what it is clipped to is
    bool can_merge() const;
    void merge_down();
    // These two are one step until `lift`, however often they go on.
    void move_layer(uint64_t id, size_t to);
    void fade_layer(float opacity);  // the marked one

    // Reference images. Showing one is no step.
    const Reference* reference(uint64_t id) const;  // nullptr if there is none with that id
    // On top of the others. Without a name it is called "Image n". Gives its id.
    uint64_t add_reference(const std::string& name, Pose pose, uint32_t w, uint32_t h, std::vector<uint8_t> pixels, std::vector<uint8_t> raw);
    void delete_reference(uint64_t id);
    void toggle_reference(uint64_t id);
    void set_reference_above(uint64_t id, bool above);
    std::optional<uint64_t> reference_at(Point p) const;  // the topmost one that shows at a place
    // These two are one step until `lift` as well.
    void fade_reference(uint64_t id, float opacity);
    void pose_reference(uint64_t id, Pose pose);

    // What is seen.
    uint32_t pixel(int64_t x, int64_t y) const { return pixel_of(layers_.size(), x, y); }
    uint32_t pixel_of(size_t n, int64_t x, int64_t y) const;  // only the lowest n layers
    // One pixel the way the window shows it, with the reference images.
    uint32_t seen_pixel(double x, double y) const;
    // Puts a tile of all layers together on `to`. If there is nothing on it, says false and leaves `to` alone.
    bool flatten(int level, Key key, uint32_t* to);
    // Brings one layer's tile up to date and gives it, for showing layers one by one.
    const Tile* shown_tile(size_t layer, int level, Key key);
    std::optional<Area> bounds() const;      // all layers that show
    std::optional<Area> all_bounds() const;  // and all reference images that do

private:
    struct Live {  // a shape that can still be changed
        Tries<Shape> shape;
        Stroke stroke;
        Held tool;              // the same everywhere along the shape
        std::vector<Old> line;  // the line drawn by hand that it was made from, as tiles
        bool stale = true;      // it is not painted the way it is now
        bool pulled = false;    // the hand still changes it
    };
    // What the last stroke was, to make a shape of it. Only good as long as the drawing is in that state.
    struct Last {
        uint64_t state, layer;
        Brush brush;
        Colors colors;
        Seen seen;
        uint32_t lot;
        Way way;
    };

    void end_stroke();
    void go_live(Shape shape, Brush brush, Colors colors, Seen seen, uint32_t lot, Held tool, std::vector<Old> line);
    void show_shape();
    void end_shape();
    void let_piece_go();
    void show_piece();
    void end_piece();
    void finish_piece();
    void forget_area();
    void add_tiles(std::vector<Old> tiles);

    std::vector<Layer> layers_;
    size_t at_ = 0;
    std::vector<Reference> references_;
    History history_;
    std::unique_ptr<Stencil> area_;  // strokes look at it, so they end before it changes
    uint64_t area_no_ = 0;
    uint64_t next_ = 0, next_ref_ = 0;  // ids for the next new layer and reference
    // It paints on the sheet of the marked layer, so it ends before the layers change.
    std::unique_ptr<Stroke> stroke_;
    std::unique_ptr<Live> live_;  // so does this
    std::optional<Last> last_;
    std::unique_ptr<Lifted> lifted_;  // from the marked layer; never beside a shape
};

}  // namespace paint

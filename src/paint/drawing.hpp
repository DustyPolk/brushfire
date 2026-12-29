// A drawing: its layers, the stroke that is being made on one of them, and the way back.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "paint/history.hpp"
#include "paint/layer.hpp"
#include "paint/reference.hpp"
#include "paint/stroke.hpp"

namespace paint {

// What a file has to hold of a drawing, boiled down. It is another one after any change that is worth saving.
struct Mark {
    uint64_t state = 0;
    std::vector<uint64_t> hidden, locked, hidden_refs;
    bool shape = false;
    bool operator==(const Mark&) const = default;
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

    // What the hand does. `color` is 0xBBGGRR, and `zoom` tells how fast the hand is on the screen.
    void press(Brush brush, uint32_t color, double zoom, Touch t);
    void follow(Touch t);
    void tick(uint64_t now_ns);  // once a picture: time went by, so paint what is covered by now
    void lift();                 // ends the stroke or whatever else the hand was changing
    void settle();               // the hand is done with all that it was making
    bool is_drawing() const { return stroke_ != nullptr; }
    std::optional<Point> tip() const;  // where the stroke that is being made has got to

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
    bool can_merge() const;
    void merge_down();
    // These two are one step until `lift`, however often they go on.
    void move_layer(uint64_t id, size_t to);
    void fade_layer(float opacity);  // the marked one

    // What is seen.
    uint32_t pixel(int64_t x, int64_t y) const { return pixel_of(layers_.size(), x, y); }
    uint32_t pixel_of(size_t n, int64_t x, int64_t y) const;  // only the lowest n layers
    // Puts a tile of all layers together on `to`. If there is nothing on it, says false and leaves `to` alone.
    bool flatten(int level, Key key, uint32_t* to);
    // Brings one layer's tile up to date and gives it, for showing layers one by one.
    const Tile* shown_tile(size_t layer, int level, Key key);
    std::optional<Area> bounds() const;  // all layers that show

private:
    void end_stroke();
    void add_tiles(std::vector<Old> tiles);

    std::vector<Layer> layers_;
    size_t at_ = 0;
    std::vector<Reference> references_;
    History history_;
    uint64_t next_ = 0, next_ref_ = 0;  // ids for the next new layer and reference
    // It paints on the sheet of the marked layer, so it ends before the layers change.
    std::unique_ptr<Stroke> stroke_;
};

}  // namespace paint

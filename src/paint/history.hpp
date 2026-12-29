// The way back, and forth again.
//
// A step holds what is different on its other side. Undoing it swaps the present values with the kept ones, and the
// swapped step leads forth again.
#pragma once

#include <deque>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "paint/layer.hpp"
#include "paint/reference.hpp"

namespace paint {

struct TilesWere { uint64_t layer; std::vector<Old> tiles; };
struct OpacityWas { uint64_t layer; float was; };
struct MixWas { uint64_t layer; Mix was; };
struct ClipWas { uint64_t layer; bool was; };
struct NameWas { uint64_t layer; std::string was; };
struct PlaceWas { uint64_t layer; size_t was; };  // counted from the lowest
struct Added { uint64_t layer; };                 // it was not there
struct Removed { Layer layer; size_t was; };      // it was there, in this place
struct RefAdded { uint64_t id; };
struct RefRemoved { Reference reference; size_t was; };
struct RefPoseWas { uint64_t id; Pose was; };
struct RefOpacityWas { uint64_t id; float was; };
struct RefAboveWas { uint64_t id; bool was; };
using Change = std::variant<TilesWere, OpacityWas, MixWas, ClipWas, NameWas, PlaceWas, Added, Removed, RefAdded, RefRemoved,
                            RefPoseWas, RefOpacityWas, RefAboveWas>;

struct Step {
    std::vector<Change> changes;
    uint64_t state;          // the number of the state that the step leads to
    uint64_t before, after;  // which layer was marked before the changes were made, and which one after
    uint64_t weight() const;
};

constexpr uint64_t MOST = 1024;  // tiles to keep for undoing: 256 MB of them

class History {
public:
    // Every state of the drawing has a number of its own, which it still has when undoing comes back to it.
    uint64_t state() const { return state_; }
    // Goes up with any change and never down, also when a change goes on or is taken back.
    uint64_t changes() const { return changes_; }
    void note_change() { changes_++; }
    uint64_t kept() const { return kept_; }  // weight of the way back
    bool can_undo() const { return !back_.empty(); }
    // Also while the hand is still busy with a change that has come to nothing so far.
    bool can_redo(const std::vector<Layer>& layers, const std::vector<Reference>& refs) const;

    void add(std::vector<Change> changes, uint64_t before, uint64_t after);
    // For sliders and drags: goes on with the last step if that is the same kind of change of the same thing. It is called
    // before the change is made, since the hand is done with the last step otherwise, and that is looked at as it is now.
    void go_on(Change c, uint64_t chosen, const std::vector<Layer>& layers, const std::vector<Reference>& refs);
    // The hand is done with the last change. If all is as it was before, there was none.
    void close(const std::vector<Layer>& layers, const std::vector<Reference>& refs);

    // Both say which layer is marked then, or nothing if there is no step.
    std::optional<uint64_t> undo(std::vector<Layer>& layers, std::vector<Reference>& refs);
    std::optional<uint64_t> redo(std::vector<Layer>& layers, std::vector<Reference>& refs);
    // Puts back what the last step painted over, without taking the step back, and gives what is there now.
    std::vector<Old> lift_last(std::vector<Layer>& layers);

private:
    void push(std::vector<Change> changes, uint64_t before, uint64_t after);
    void trim();
    bool is_as_before(const std::vector<Layer>& layers, const std::vector<Reference>& refs) const;  // the last step

    std::deque<Step> back_;
    std::vector<Step> forth_;
    std::vector<Step> aside_;  // the way forth, until it is clear whether the hand changes anything
    uint64_t kept_ = 0, state_ = 0, changes_ = 0;
    uint64_t last_ = 0;  // the highest state number given out
    bool open_ = false;  // the hand is still busy with the last step
};

}  // namespace paint

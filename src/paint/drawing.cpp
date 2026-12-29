#include "paint/drawing.hpp"

#include <algorithm>
#include <utility>

#include "paint/grain.hpp"
#include "paint/pixels.hpp"
#include "paint/places.hpp"

namespace paint {

namespace {

template <class... C> std::vector<Change> changes_of(C... c) {
    std::vector<Change> out;
    (out.push_back(Change{std::move(c)}), ...);
    return out;
}

}  // namespace

Drawing::Drawing(std::vector<Layer> layers, size_t at, std::vector<Reference> references)
    : layers_(std::move(layers)), references_(std::move(references)) {
    if (layers_.empty()) layers_.push_back(Layer{.name = fresh_name(layers_, "Layer"), .sheet = {}});
    for (Layer& l : layers_) l.id = next_++;
    for (Reference& r : references_) r.id = next_ref_++;
    at_ = std::min(at, layers_.size() - 1);
}

Mark Drawing::mark() const {
    Mark m;
    m.state = history_.state();
    for (const Layer& l : layers_) {
        if (!l.shown) m.hidden.push_back(l.id);
        if (l.locked) m.locked.push_back(l.id);
    }
    for (const Reference& r : references_)
        if (!r.shown) m.hidden_refs.push_back(r.id);
    m.shape = has_shape();
    return m;
}

// Strokes

std::optional<Point> Drawing::tip() const {
    if (!stroke_) return {};
    return stroke_->tip();
}

void Drawing::press(Brush brush, uint32_t color, double zoom, Touch t) {
    settle();
    stroke_ = std::make_unique<Stroke>(brush, color, layer().locked, zoom, t, paper_grain(), layers_[at_].sheet);
    stroke_->touch_down();
}

void Drawing::follow(Touch t) {
    if (stroke_) stroke_->follow(t);
}

void Drawing::tick(uint64_t now_ns) {
    show_shape();
    if (!stroke_) return;
    stroke_->rest(now_ns);
    stroke_->show();
}

void Drawing::lift() {
    end_stroke();
    if (live_) live_->shape.let_go();
    history_.close(layers_, references_);
}

void Drawing::settle() {
    lift();
    end_shape();
}

void Drawing::end_stroke() {
    if (!stroke_) return;
    auto s = std::move(stroke_);
    s->lift();
    Way way = s->way();
    auto tiles = s->finish();
    if (tiles.empty()) return;
    add_tiles(std::move(tiles));
    last_ = Last{history_.state(), layer().id, s->brush(), s->paint(), s->zoom(), std::move(way)};
}

void Drawing::add_tiles(std::vector<Old> tiles) {
    uint64_t id = layer().id;
    history_.add(changes_of(TilesWere{id, std::move(tiles)}), id, id);
}

// Shapes

void Drawing::go_live(Shape shape, Brush brush, uint32_t color, double zoom, Held tool, std::vector<Old> line) {
    // Where it goes is told by the shape alone.
    Stroke stroke(brush, color, layer().locked, zoom, Touch{}, paper_grain(), layers_[at_].sheet);
    live_ = std::make_unique<Live>(Live{{std::move(shape)}, std::move(stroke), tool, std::move(line)});
}

void Drawing::begin_shape(Shape shape, Brush brush, uint32_t color, double zoom) {
    settle();
    go_live(std::move(shape), brush, color, zoom, {feel_of(brush.tool).mouse}, {});
}

void Drawing::reshape(Shape shape) {
    if (!live_) return;
    live_->shape.now = std::move(shape);
    live_->stale = true;
}

void Drawing::pull(Grip g, Point from, Point to, bool alter) {
    if (!live_) return;
    live_->shape.pull([&](const Shape& was) { return was.pulled(g, from, to, alter); });
    live_->stale = true;
}

std::vector<Handle> Drawing::grips(double unit) const {
    if (live_) return live_->shape.now.grips(unit, live_->stroke.reach_of(live_->tool));
    return {};
}

std::optional<std::array<Point, 4>> Drawing::frame(double unit) const {
    if (live_) return live_->shape.now.frame(unit, live_->stroke.reach_of(live_->tool));
    return {};
}

bool Drawing::perfect() {
    lift();
    if (live_) {
        if (live_->shape.change(live_->shape.now.regular())) live_->stale = true;
        return true;
    }
    if (!last_ || last_->state != history_.state() || last_->layer != layer().id) return false;
    auto shape = Shape::meant(last_->way.places, 1 / last_->zoom);
    if (!shape) return false;
    auto line = history_.lift_last(layers_);
    go_live(std::move(*shape), last_->brush, last_->color, last_->zoom, last_->way.tool, std::move(line));
    return true;
}

void Drawing::show_shape() {
    if (!live_ || !live_->stale) return;
    live_->stroke.redraw(live_->shape.now.outline(), live_->tool);
    live_->stale = false;
    history_.note_change();
}

// From now on the shape is like any other stroke. The first undo brings back the line that it was made from.
void Drawing::end_shape() {
    show_shape();
    if (!live_) return;
    auto l = std::move(live_);
    auto tiles = l->stroke.finish();
    for (Old& old : l->line) {
        auto same = std::find_if(tiles.begin(), tiles.end(), [&](const Old& t) { return t.key == old.key; });
        if (same != tiles.end()) *same = std::move(old);
        else tiles.push_back(std::move(old));
    }
    if (!tiles.empty()) add_tiles(std::move(tiles));
}

// The way back

bool Drawing::undo() {
    lift();
    if (live_ && live_->shape.turn(true)) {
        live_->stale = true;
        return true;
    }
    end_shape();
    auto id = history_.undo(layers_, references_);
    if (!id) return false;
    choose(*id);
    return true;
}

bool Drawing::redo() {
    if (is_drawing()) return false;
    lift();
    if (live_) {
        if (!live_->shape.turn(false)) return false;
        live_->stale = true;
        return true;
    }
    auto id = history_.redo(layers_, references_);
    if (!id) return false;
    choose(*id);
    return true;
}

bool Drawing::can_undo() const { return has_handles() || history_.can_undo(); }

bool Drawing::can_redo() const { return live_ ? live_->shape.can_redo() : history_.can_redo(); }

// Layers

void Drawing::choose(uint64_t id) {
    settle();
    if (auto i = place_of(layers_, id)) at_ = *i;
}

void Drawing::toggle_layer(uint64_t id) {
    settle();
    if (auto i = place_of(layers_, id)) layers_[*i].shown = !layers_[*i].shown;
}

void Drawing::toggle_lock(uint64_t id) {
    settle();
    if (auto i = place_of(layers_, id)) layers_[*i].locked = !layers_[*i].locked;
}

void Drawing::add_layer() {
    settle();
    uint64_t before = layer().id, id = next_++;
    at_++;
    put(layers_, at_, Layer{.id = id, .name = fresh_name(layers_, "Layer"), .sheet = {}});
    history_.add(changes_of(Added{id}), before, id);
}

void Drawing::delete_layer(uint64_t id) {
    settle();
    auto i = place_of(layers_, id);
    if (!i || layers_.size() == 1) return;
    uint64_t before = layer().id;
    Layer gone = take_out(layers_, *i);
    // Whoever painted on it goes on with the one below.
    if (at_ >= *i && at_ > 0) at_--;
    history_.add(changes_of(Removed{std::move(gone), *i}), before, layer().id);
}

void Drawing::move_layer(uint64_t id, size_t to) {
    end_stroke();
    end_shape();
    auto i = place_of(layers_, id);
    if (!i) return;
    size_t goal = std::min(to, layers_.size() - 1);
    if (goal == *i) return;
    uint64_t chosen = layer().id;
    shift(layers_, *i, goal);
    at_ = place_of(layers_, chosen).value_or(0);
    history_.go_on(PlaceWas{id, *i}, chosen);
}

void Drawing::fade_layer(float opacity) {
    end_stroke();
    end_shape();
    float was = layer().opacity;
    if (was == opacity) return;
    uint64_t id = layer().id;
    layers_[at_].opacity = opacity;
    history_.go_on(OpacityWas{id, was}, id);
}

void Drawing::rename_layer(uint64_t id, const std::string& name) {
    settle();
    auto i = place_of(layers_, id);
    if (!i || layers_[*i].name == name) return;
    std::string was = std::exchange(layers_[*i].name, name);
    uint64_t chosen = layer().id;
    history_.add(changes_of(NameWas{id, std::move(was)}), chosen, chosen);
}

void Drawing::mix_layer(Mix mix) {
    settle();
    Mix was = layer().mix;
    if (was == mix) return;
    uint64_t id = layer().id;
    layers_[at_].mix = mix;
    history_.add(changes_of(MixWas{id, was}), id, id);
}

// The drawing would look different afterwards if one of the two was hidden, or if a normal layer became a part of one
// that multiplies.
bool Drawing::can_merge() const {
    if (at_ == 0) return false;
    const Layer& low = layers_[at_ - 1];
    return low.shown && layer().shown && (low.mix == Mix::Normal || layer().mix == Mix::Multiply);
}

void Drawing::merge_down() {
    settle();
    if (!can_merge()) return;
    size_t i = at_;
    Layer top = take_out(layers_, i);
    at_ = i - 1;
    float was = layer().opacity;
    uint64_t low = layer().id, above = top.id;
    auto tiles = melt(layers_[at_], top);
    history_.add(changes_of(TilesWere{low, std::move(tiles)}, OpacityWas{low, was}, Removed{std::move(top), i}), above, low);
}

// What is seen

uint32_t Drawing::pixel_of(size_t n, int64_t x, int64_t y) const {
    uint32_t seen = 0;
    for (size_t i = 0; i < n; i++) {
        const Layer& l = layers_[i];
        if (l.shows()) seen = over(seen, l.sheet.pixel(x, y), l.opacity, l.mix == Mix::Multiply);
    }
    return seen;
}

const Tile* Drawing::shown_tile(size_t layer, int level, Key key) {
    layers_[layer].sheet.refresh(level, key);
    return layers_[layer].sheet.tile(level, key);
}

bool Drawing::flatten(int level, Key key, uint32_t* to) {
    bool any = false;
    for (size_t i = 0; i < layers_.size(); i++) {
        if (!layers_[i].shows()) continue;
        const Tile* t = shown_tile(i, level, key);
        if (!t) continue;
        if (!any) std::fill_n(to, AREA, 0u);
        any = true;
        lay(to, t->pixels.data(), layers_[i].opacity, layers_[i].mix);
    }
    return any;
}

std::optional<Area> Drawing::bounds() const {
    std::optional<Area> all;
    for (const Layer& l : layers_) {
        if (!l.shows()) continue;
        if (auto b = l.sheet.bounds()) all = all ? all->with(*b) : *b;
    }
    return all;
}

}  // namespace paint

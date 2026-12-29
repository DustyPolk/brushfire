#include "paint/drawing.hpp"

#include <algorithm>
#include <utility>

#include "paint/grain.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"
#include "paint/places.hpp"

namespace paint {

namespace {

constexpr int64_t MOST_PIXELS = 64'000'000;  // to take up at once: as many as the biggest picture has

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
    m.shape = has_shape() || has_moved_piece();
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
    show_piece();
    if (!stroke_) return;
    stroke_->rest(now_ns);
    stroke_->show();
}

void Drawing::lift() {
    end_stroke();
    if (live_) live_->shape.let_go();
    let_piece_go();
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
    // Where it goes is told by the shape alone. The state stands in for a time, so that each gets noise of its own.
    Stroke stroke(brush, color, layer().locked, zoom, Touch{.pressure = {}, .at_ns = history_.state()}, paper_grain(), layers_[at_].sheet);
    live_ = std::make_unique<Live>(Live{{std::move(shape)}, std::move(stroke), tool, std::move(line)});
}

void Drawing::begin_shape(Shape shape, Brush brush, uint32_t color, double zoom) {
    settle();
    go_live(std::move(shape), brush, color, zoom, {1.0f}, {});
}

void Drawing::reshape(Shape shape) {
    if (!live_) return;
    live_->shape.now = std::move(shape);
    live_->stale = true;
}

void Drawing::pull(Grip g, Point from, Point to, bool alter) {
    if (lifted_) {
        // It moves by whole pixels, so that it stays as sharp as it is.
        const Point way = minus(to, from);
        const Point goal = g.kind == GripKind::Whole ? plus(from, {std::round(way.x), std::round(way.y)}) : to;
        lifted_->poses.pull([&](const Pose& was) { return goal == from ? was : was.pulled(g, from, goal, alter, Sides::Stop); });
        lifted_->stale = true;
    }
    if (!live_) return;
    live_->shape.pull([&](const Shape& was) { return was.pulled(g, from, to, alter); });
    live_->stale = true;
}

std::vector<Handle> Drawing::grips(double unit) const {
    if (lifted_) return lifted_->poses.now.grips(unit, BESIDE * unit);
    if (live_) return live_->shape.now.grips(unit, live_->stroke.radius_of(live_->tool));
    return {};
}

std::optional<std::array<Point, 4>> Drawing::frame(double unit) const {
    if (lifted_) return lifted_->poses.now.wider(BESIDE * unit).corners();
    if (live_) return live_->shape.now.frame(unit, live_->stroke.radius_of(live_->tool));
    return {};
}

bool Drawing::perfect() {
    lift();
    if (live_) {
        if (live_->shape.change(live_->shape.now.regular())) live_->stale = true;
        return true;
    }
    end_piece();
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
    end_piece();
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

// Pieces

Picked Drawing::take_up(const std::optional<std::vector<Point>>& around) {
    settle();
    const Sheet& sheet = layer().sheet;
    auto bounds = sheet.bounds();
    if (!bounds) return Picked::Nothing;
    Area all = *bounds;
    if (around) {
        if (around->size() < 3) return Picked::Nothing;
        double x0 = (*around)[0].x, x1 = x0, y0 = (*around)[0].y, y1 = y0;
        for (Point p : *around) {
            x0 = std::min(x0, p.x);
            y0 = std::min(y0, p.y);
            x1 = std::max(x1, p.x);
            y1 = std::max(y1, p.y);
        }
        all = {std::max(all.x0, whole_number<int64_t>(std::floor(x0))), std::max(all.y0, whole_number<int64_t>(std::floor(y0))),
               std::min(all.x1, whole_number<int64_t>(std::ceil(x1))), std::min(all.y1, whole_number<int64_t>(std::ceil(y1)))};
        if (all.x0 >= all.x1 || all.y0 >= all.y1) return Picked::Nothing;
    }
    if ((all.x1 - all.x0) * (all.y1 - all.y0) > MOST_PIXELS) return Picked::Vast;
    std::optional<Bits> marked;
    if (around) marked = inside(*around, all);
    auto piece = Lifted::from(sheet, all, marked ? &*marked : nullptr);
    if (!piece) return Picked::Nothing;
    lifted_ = std::make_unique<Lifted>(std::move(*piece));
    return Picked::Done;
}

bool Drawing::holds(Point p, double unit) const { return lifted_ && lifted_->poses.now.wider(BESIDE * unit).holds(p); }

void Drawing::let_piece_go() {
    if (!lifted_) return;
    lifted_->poses.let_go();
    if (lifted_->rough) lifted_->stale = true;
}

void Drawing::show_piece() {
    if (!lifted_) return;
    // The layer stays as it is until the piece is pulled for the first time.
    if (lifted_->stale && (lifted_->has_moved() || !lifted_->before.empty())) {
        lifted_->show(layers_[at_].sheet, true);
        history_.note_change();
    }
    lifted_->stale = false;
}

void Drawing::end_piece() {
    let_piece_go();
    show_piece();
    finish_piece();
}

void Drawing::delete_piece() {
    if (!lifted_) return;
    lifted_->show(layers_[at_].sheet, false);
    finish_piece();
}

// From now on it is paint like any other. That is a step, if it changed anything.
void Drawing::finish_piece() {
    if (!lifted_) return;
    auto l = std::move(lifted_);
    std::vector<Old> tiles;
    for (auto& [key, pixels] : l->before) {
        const Tile* t = layer().sheet.tile(0, key);
        if (!(t ? t->pixels == pixels : pixels.empty())) tiles.push_back({key, std::move(pixels)});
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
    if (lifted_) {
        if (lifted_->poses.turn(true)) lifted_->stale = true;
        // If it is where it was taken from, all there is to undo is that it was taken up.
        else end_piece();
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
    if (lifted_) {
        if (lifted_->poses.turn(false)) {
            lifted_->stale = true;
            return true;
        }
        if (has_moved_piece()) return false;
        end_piece();
    }
    auto id = history_.redo(layers_, references_);
    if (!id) return false;
    choose(*id);
    return true;
}

bool Drawing::can_undo() const { return has_handles() || history_.can_undo(); }

bool Drawing::can_redo() const {
    if (live_) return live_->shape.can_redo();
    if (lifted_ && lifted_->poses.can_redo()) return true;
    return !has_moved_piece() && history_.can_redo();
}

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

// Reference images

const Reference* Drawing::reference(uint64_t id) const {
    auto i = place_of(references_, id);
    return i ? &references_[*i] : nullptr;
}

uint64_t Drawing::add_reference(const std::string& name, Pose pose, uint32_t w, uint32_t h, std::vector<uint8_t> pixels, std::vector<uint8_t> raw) {
    settle();
    const uint64_t id = next_ref_++, chosen = layer().id;
    references_.push_back({.id = id, .name = name.empty() ? fresh_name(references_, "Image") : name, .pose = pose, .w = w, .h = h,
                           .pixels = std::move(pixels), .raw = std::move(raw)});
    history_.add(changes_of(RefAdded{id}), chosen, chosen);
    return id;
}

void Drawing::delete_reference(uint64_t id) {
    settle();
    auto i = place_of(references_, id);
    if (!i) return;
    const uint64_t chosen = layer().id;
    Reference gone = take_out(references_, *i);
    history_.add(changes_of(RefRemoved{std::move(gone), *i}), chosen, chosen);
}

void Drawing::toggle_reference(uint64_t id) {
    settle();
    if (auto i = place_of(references_, id)) references_[*i].shown = !references_[*i].shown;
}

void Drawing::set_reference_above(uint64_t id, bool above) {
    settle();
    auto i = place_of(references_, id);
    if (!i || references_[*i].above == above) return;
    const uint64_t chosen = layer().id;
    history_.add(changes_of(RefAboveWas{id, std::exchange(references_[*i].above, above)}), chosen, chosen);
}

void Drawing::fade_reference(uint64_t id, float opacity) {
    end_stroke();
    end_shape();
    auto i = place_of(references_, id);
    if (!i || references_[*i].opacity == opacity) return;
    history_.go_on(RefOpacityWas{id, std::exchange(references_[*i].opacity, opacity)}, layer().id);
}

void Drawing::pose_reference(uint64_t id, Pose pose) {
    end_stroke();
    end_shape();
    auto i = place_of(references_, id);
    if (!i || references_[*i].pose == pose) return;
    history_.go_on(RefPoseWas{id, std::exchange(references_[*i].pose, pose)}, layer().id);
}

std::optional<uint64_t> Drawing::reference_at(Point p) const {
    for (bool above : {true, false})
        for (size_t i = references_.size(); i-- > 0;) {
            const Reference& r = references_[i];
            if (r.above == above && r.shows() && r.pose.holds(p)) return r.id;
        }
    return {};
}

// What is seen

uint32_t Drawing::seen_pixel(double x, double y) const {
    uint32_t seen = 0;
    auto add = [&](uint32_t p) { seen = over(seen, p, 1, false); };
    for (const Reference& r : references_)
        if (!r.above && r.shows()) add(r.pixel_at(x, y));
    // Layers multiply with each other, but not with an image behind them.
    add(pixel(whole_number<int64_t>(std::floor(x)), whole_number<int64_t>(std::floor(y))));
    for (const Reference& r : references_)
        if (r.above && r.shows()) add(r.pixel_at(x, y));
    return seen;
}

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
    for (const Layer& l : layers_)
        if (auto b = l.shows() ? l.sheet.bounds() : std::nullopt) all = all ? all->with(*b) : *b;
    return all;
}

std::optional<Area> Drawing::all_bounds() const {
    auto all = bounds();
    for (const Reference& r : references_)
        if (r.shows()) all = all ? all->with(r.pose.bounds()) : r.pose.bounds();
    return all;
}

}  // namespace paint

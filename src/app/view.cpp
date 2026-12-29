#include "app/view.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "paint/numbers.hpp"

namespace app {

using paint::Point;

namespace {

constexpr size_t MOST_TILES = 800;  // to keep on the graphics card, 200 MB of them. More only if all are on the screen
constexpr size_t MOST_SPARE = 64;
constexpr double SQUARES = 3;  // from this zoom on the pixels of the canvas are shown as squares

SDL_FRect rect(double x, double y, double w, double h) { return {float(x), float(y), float(w), float(h)}; }
double in_degrees(double angle) { return angle * 180 / std::numbers::pi; }
SDL_FlipMode flip_of(const paint::Camera& c) { return c.flipped ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE; }

// Pixels are premultiplied, so colors fade along with the alpha.
void set_opacity(SDL_Texture* t, float opacity) {
    SDL_SetTextureColorModFloat(t, opacity, opacity, opacity);
    SDL_SetTextureAlphaModFloat(t, opacity);
}

// The box on the canvas that holds all of it that is in sight.
struct Box {
    double x, y, w, h;
};
Box in_sight(const App& a) {
    const paint::Camera& c = a.camera;
    const double w = a.w * a.scale, h = a.h * a.scale;
    if (c.is_upright()) return {c.x, c.y, w / c.zoom, h / c.zoom};
    Point low = c.to_canvas(0, 0), top = low;
    for (const Point p : {c.to_canvas(w, 0), c.to_canvas(w, h), c.to_canvas(0, h)}) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y)};
        top = {std::max(top.x, p.x), std::max(top.y, p.y)};
    }
    return {low.x, low.y, top.x - low.x, top.y - low.y};
}

}  // namespace

View::Session::Session() {
    // A pen is told apart from the mouse, so it must not play one as well.
    SDL_SetHint(SDL_HINT_PEN_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, "0");
    // Closing the window must be told apart from the end of the session.
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    SDL_SetAppMetadata("Bloodraw", "0.1.0", "bloodraw");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        NoWindow why("start");
        SDL_Quit();
        throw why;
    }
}

View::View(look::Font font, int w, int h) : font_(std::move(font)), samples_(Samples::make(1)) {
    window_.reset(SDL_CreateWindow("Bloodraw", w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    if (!window_) throw NoWindow("open a window");
    renderer_.reset(SDL_CreateRenderer(window_.get(), nullptr));
    if (!renderer_) throw NoWindow("draw in the window");
    // Without these the app still works.
    SDL_SetWindowMinimumSize(window_.get(), 480, 320);
    SDL_SetRenderVSync(renderer_.get(), 1);
    SDL_SetRenderDrawBlendMode(renderer_.get(), SDL_BLENDMODE_BLEND);
    constexpr SDL_SystemCursor KINDS[] = {SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_CROSSHAIR, SDL_SYSTEM_CURSOR_MOVE};
    for (size_t i = 0; i < cursors_.size(); i++) cursors_[i].reset(SDL_CreateSystemCursor(KINDS[i]));
    const SDL_BlendMode under = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                                           SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    if (Texture t = blank_tile()) {
        if (SDL_SetTextureBlendMode(t.get(), under)) under_ = under;
        keep_spare(std::move(t));
    }
}

View::Size View::size() const {
    int w = 0, h = 0;
    if (!SDL_GetWindowSizeInPixels(window_.get(), &w, &h) || w < 1 || h < 1) return {1280, 800, 1};
    const double scale = double(SDL_GetWindowDisplayScale(window_.get()));
    return {double(w), double(h), scale > 0 ? std::clamp(scale, 0.5, 8.0) : 1};
}

double View::density() const {
    const double d = double(SDL_GetWindowPixelDensity(window_.get()));
    return d > 0 ? d : 1;
}

void View::turn_fullscreen() { SDL_SetWindowFullscreen(window_.get(), (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN) == 0); }

// A picture that cannot be shown is skipped. The next one may do better.
void View::present() { SDL_RenderPresent(renderer_.get()); }

void View::draw(App& a) {
    now_++;
    draw_canvas(a);
    draw_lines(a);
    if (samples_.scale != Samples::scale_for(a.scale)) samples_ = Samples::make(a.scale);
    draw_panels(a);
    set_cursor(a.cursor());
    set_title(a);
    set_writing(a.naming.has_value());
}

void View::set_cursor(Cursor c) {
    if (cursor_ == c) return;
    cursor_ = c;
    if (SDL_Cursor* shape = cursors_[size_t(c)].get()) SDL_SetCursor(shape);
}

void View::set_writing(bool on) {
    if (writing_ == on) return;
    writing_ = on;
    if (on) SDL_StartTextInput(window_.get());
    else SDL_StopTextInput(window_.get());
}

void View::set_title(const App& a) {
    std::string title = a.name() + (a.is_unsaved() ? " *" : "") + " - Bloodraw";
    if (title == title_) return;
    SDL_SetWindowTitle(window_.get(), title.c_str());
    title_ = std::move(title);
}

// The canvas

template <class F>
void View::Sight::each_tile(F f) const {
    for (int64_t ty = top >> 8; ty <= (top + h - 1) >> 8; ty++)
        for (int64_t tx = left >> 8; tx <= (left + w - 1) >> 8; tx++)
            f(paint::Key{int32_t(tx), int32_t(ty)}, rect(double(tx * 256 - left), double(ty * 256 - top), 256, 256));
}

void View::draw_canvas(App& a) {
    if (drawing_ != a.drawing_no) {
        forget_tiles();
        drawing_ = a.drawing_no;
    }
    SDL_Renderer* const r = renderer_.get();
    const paint::Camera& c = a.camera;
    // Places of the canvas to one pixel of the copy, and pixels of the window to one of the copy.
    const int level = c.level();
    const double coarse = double(1 << level), zoom = c.zoom * coarse;
    // The part of the copy that is in sight, with some room so that its edges are out of sight.
    const Box box = in_sight(a);
    const Sight s{level, paint::whole_number<int64_t>(std::floor(box.x / coarse)) - 1, paint::whole_number<int64_t>(std::floor(box.y / coarse)) - 1,
                  int64_t(std::ceil(box.w / coarse)) + 3, int64_t(std::ceil(box.h / coarse)) + 3};
    SDL_Texture* const sheet = sheet_for(int(s.w), int(s.h));
    if (!sheet) return;
    SDL_SetRenderTarget(r, sheet);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);
    const auto& layers = a.drawing.layers();
    const bool multiplies = std::any_of(layers.begin(), layers.end(), [](const paint::Layer& l) { return l.shows() && l.mix == paint::Mix::Multiply; });
    if (multiplies && !under_) draw_flat(a.drawing, s);
    else
        for (size_t i = 0; i < layers.size(); i++) draw_layer(a.drawing, i, s);
    SDL_SetRenderTarget(r, nullptr);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderClear(r);
    draw_refs(a, false);
    SDL_SetTextureScaleMode(sheet, zoom >= SQUARES ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    const double w = double(s.w), h = double(s.h);
    SDL_FRect to;
    if (c.is_upright()) {
        double x = (double(s.left) - c.x / coarse) * zoom, y = (double(s.top) - c.y / coarse) * zoom;
        // As big as life, every pixel is shown as it is.
        if (zoom == 1) x = std::round(x), y = std::round(y);
        to = rect(x, y, w * zoom, h * zoom);
    } else {
        Point mid = c.to_window((double(s.left) + w / 2) * coarse, (double(s.top) + h / 2) * coarse);
        const double quarters = c.turn / std::numbers::pi * 2;
        if (zoom == 1 && quarters == std::round(quarters)) {
            // The same goes for a canvas that lies on its side, whose corners are elsewhere.
            const bool lies = std::abs(quarters) == 1;
            const double half_w = (lies ? h : w) / 2, half_h = (lies ? w : h) / 2;
            mid = {std::round(mid.x - half_w) + half_w, std::round(mid.y - half_h) + half_h};
        }
        to = rect(mid.x - w * zoom / 2, mid.y - h * zoom / 2, w * zoom, h * zoom);
    }
    const SDL_FRect from = rect(0, 0, w, h);
    SDL_RenderTextureRotated(r, sheet, &from, &to, in_degrees(c.turn), nullptr, flip_of(c));
    draw_refs(a, true);
    std::erase_if(refs_, [&](const auto& t) { return !a.drawing.reference(t.first); });
    if (tiles_.size() <= MOST_TILES) return;
    std::erase_if(tiles_, [&](auto& t) {
        if (t.second.seen == now_) return false;
        keep_spare(std::move(t.second.texture));
        return true;
    });
}

// Lays the tiles of a layer that are in sight over what is there already.
void View::draw_layer(paint::Drawing& d, size_t i, const Sight& s) {
    const paint::Layer& l = d.layers()[i];
    if (!l.shows()) return;
    s.each_tile([&](paint::Key key, SDL_FRect to) {
        const paint::Tile* tile = d.shown_tile(i, s.level, key);
        SDL_Texture* const t = tile ? upload({l.id, s.level, key}, tile->pixels, tile->rev) : nullptr;
        if (!t) return;
        set_opacity(t, l.opacity);
        if (l.mix == paint::Mix::Multiply && under_) {
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_MUL);
            SDL_RenderTexture(renderer_.get(), t, nullptr, &to);
            // That was for the places where something is. The others take it as it is.
            SDL_SetTextureBlendMode(t, *under_);
        } else SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_RenderTexture(renderer_.get(), t, nullptr, &to);
    });
}

// The same for all layers at once, put together without the graphics card. This is slow, and only for one that cannot
// multiply.
void View::draw_flat(paint::Drawing& d, const Sight& s) {
    paint::Pixels pixels(paint::AREA);
    s.each_tile([&](paint::Key key, SDL_FRect to) {
        if (!d.flatten(s.level, key, pixels.data())) return;
        SDL_Texture* const t = upload({std::numeric_limits<uint64_t>::max(), s.level, key}, pixels, now_);
        if (!t) return;
        set_opacity(t, 1);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_RenderTexture(renderer_.get(), t, nullptr, &to);
    });
}

// Draws the reference images that belong behind the paint, or in front of it.
void View::draw_refs(const App& a, bool above) {
    const paint::Camera& c = a.camera;
    for (const paint::Reference& ref : a.drawing.references()) {
        if (ref.above != above || !ref.shows() || ref.w == 0 || ref.h == 0) continue;
        const Point mid = c.to_window(ref.pose.mid.x, ref.pose.mid.y);
        const double w = ref.pose.w * 2 * c.zoom, h = ref.pose.h * 2 * c.zoom, reach = std::hypot(w, h) / 2;
        if (mid.x + reach < 0 || mid.y + reach < 0 || mid.x - reach > a.w * a.scale || mid.y - reach > a.h * a.scale) continue;
        SDL_Texture* const t = upload_ref(ref);
        if (!t) continue;
        SDL_SetTextureScaleMode(t, std::max(w / ref.w, h / ref.h) >= SQUARES ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
        set_opacity(t, ref.opacity);
        // A mirror also turns them the other way.
        const double angle = in_degrees(c.flipped ? c.turn - ref.pose.turn : c.turn + ref.pose.turn);
        const SDL_FRect to = rect(mid.x - w / 2, mid.y - h / 2, w, h);
        SDL_RenderTextureRotated(renderer_.get(), t, nullptr, &to, angle, nullptr, flip_of(c));
    }
}

// Textures

Texture View::texture(SDL_TextureAccess access, int w, int h) {
    // Pixels that are 0xAABBGGRR.
    Texture t(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_ABGR8888, access, w, h));
    if (t) SDL_SetTextureBlendMode(t.get(), SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    return t;
}

// What the canvas is put together on, made bigger if it has to be.
SDL_Texture* View::sheet_for(int w, int h) {
    if (sheet_ && sheet_w_ >= w && sheet_h_ >= h) return sheet_.get();
    // Somewhat more than is needed, so that a slow zoom does not make a new one every time.
    sheet_w_ = std::max(sheet_w_, w + w / 8);
    sheet_h_ = std::max(sheet_h_, h + h / 8);
    sheet_.reset();
    sheet_ = texture(SDL_TEXTUREACCESS_TARGET, sheet_w_, sheet_h_);
    return sheet_.get();
}

// A tile on the graphics card, the way it is now.
SDL_Texture* View::upload(const Site& at, const paint::Pixels& pixels, uint64_t rev) {
    auto it = tiles_.find(at);
    if (it == tiles_.end()) {
        Texture t = blank_tile();
        if (!t) return nullptr;
        it = tiles_.emplace(at, Slot{std::move(t), rev, now_}).first;
    } else {
        it->second.seen = now_;
        if (it->second.rev == rev) return it->second.texture.get();
        it->second.rev = rev;
    }
    SDL_UpdateTexture(it->second.texture.get(), nullptr, pixels.data(), paint::SIDE * 4);
    return it->second.texture.get();
}

SDL_Texture* View::upload_ref(const paint::Reference& r) {
    if (auto it = refs_.find(r.id); it != refs_.end()) return it->second.get();
    Texture t = texture(SDL_TEXTUREACCESS_STATIC, int(r.w), int(r.h));
    if (!t) return nullptr;
    std::vector<uint8_t> pixels(r.pixels.size());
    for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
        const uint32_t alpha = r.pixels[i + 3];
        for (size_t k = 0; k < 3; k++) pixels[i + k] = uint8_t((r.pixels[i + k] * alpha + 127) / 255);
        pixels[i + 3] = uint8_t(alpha);
    }
    SDL_UpdateTexture(t.get(), nullptr, pixels.data(), int(r.w) * 4);
    return refs_.emplace(r.id, std::move(t)).first->second.get();
}

Texture View::blank_tile() {
    if (!spare_.empty()) {
        Texture t = std::move(spare_.back());
        spare_.pop_back();
        return t;
    }
    Texture t = texture(SDL_TEXTUREACCESS_STATIC, paint::SIDE, paint::SIDE);
    if (t) SDL_SetTextureScaleMode(t.get(), SDL_SCALEMODE_NEAREST);
    return t;
}

void View::keep_spare(Texture t) {
    if (spare_.size() < MOST_SPARE) spare_.push_back(std::move(t));
}

// Another drawing has other tiles and reference images in the same places.
void View::forget_tiles() {
    for (auto& [at, slot] : tiles_) keep_spare(std::move(slot.texture));
    tiles_.clear();
    refs_.clear();
}

// The lines, the handles and the ring

void View::draw_lines(const App& a) {
    Mesh mesh;
    if (const auto t = a.tether()) mesh.double_line(t->from, t->to, 0.6f * t->shows);
    draw_handles(a, mesh);
    if (const auto b = a.cut_box())
        for (size_t i = 0; i < 4; i++) mesh.double_line((*b)[i], (*b)[(i + 1) % 4], 0.8f);
    if (const auto rope = a.rope(); rope.size() > 1) {
        for (size_t i = 1; i < rope.size(); i++) mesh.double_line(rope[i - 1], rope[i], 0.8f);
        // That is how it will be closed.
        mesh.double_line(rope.back(), rope.front(), 0.3f);
    }
    if (const auto ring = a.ring()) {
        // A dark one in a light one, so that it shows on every color.
        mesh.ring(ring->at, ring->r + 1, 1, 0.65f);
        mesh.ring(ring->at, ring->r, 0, 0.8f);
    }
    if (!mesh.corners.empty()) SDL_RenderGeometry(renderer_.get(), nullptr, mesh.corners.data(), int(mesh.corners.size()), nullptr, 0);
}

// What the shape, piece or image that can still be changed is held by. The handle that the pointer is on is bigger.
void View::draw_handles(const App& a, Mesh& mesh) {
    const auto handles = a.handles();
    if (handles.empty()) return;
    if (const auto box = a.handle_box()) {
        const auto& b = *box;
        for (size_t i = 0; i < 4; i++) mesh.double_line(b[i], b[(i + 1) % 4], 0.45f);
        // The two handles that are apart from the box hang on its upper and its lower side.
        for (const paint::Handle& h : handles) {
            if (h.grip.kind != paint::GripKind::Turn && h.grip.kind != paint::GripKind::Whole) continue;
            const size_t i = h.grip.kind == paint::GripKind::Turn ? 0 : 2;
            mesh.double_line({(b[i].x + b[i + 1].x) / 2, (b[i].y + b[i + 1].y) / 2}, h.at, 0.45f);
        }
    }
    const auto on = a.grip();
    for (const paint::Handle& h : handles) {
        const bool whole = h.grip.kind == paint::GripKind::Whole;
        const double r = ((on == h.grip ? 6.5 : 4.5) + (whole ? 3.5 : 0)) * a.scale;
        mesh.disc(h.at, r, 1);
        mesh.ring(h.at, r, 0.15f, 0.9f);
        if (whole) mesh.arrows(h.at, r - 2.5 * a.scale);
    }
}

// The panels

// Draws the picture of a panel again if it changed.
template <class Face, class... More>
void View::draw_pane(Pane<Face>& p, const App& a, const More&... more) {
    Face face = Face::of(a);
    if (p.face == face) return;
    const look::Board b = face.draw(font_, more...);
    p.face = std::move(face);
    if (!p.texture || p.w != b.w || p.h != b.h) {
        p.texture = texture(SDL_TEXTUREACCESS_STATIC, b.w, b.h);
        if (p.texture) SDL_SetTextureScaleMode(p.texture.get(), SDL_SCALEMODE_NEAREST);
    }
    p.w = b.w;
    p.h = b.h;
    p.edge = b.edge;
    if (p.texture) SDL_UpdateTexture(p.texture.get(), nullptr, b.pixels.data(), b.w * 4);
}

// Shows a panel with its corner at a place in units.
template <class Face>
void View::show_pane(const Pane<Face>& p, double x, double y, double scale) {
    if (!p.texture) return;
    const SDL_FRect to = rect(std::round(x * scale) - p.edge, std::round(y * scale) - p.edge, p.w, p.h);
    SDL_RenderTexture(renderer_.get(), p.texture.get(), nullptr, &to);
}

void View::draw_panels(const App& a) {
    const double s = a.scale;
    if (const auto f = a.frame(Panel::Brushes)) draw_pane(brushes_, a, samples_), show_pane(brushes_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Colors)) draw_pane(colors_, a), show_pane(colors_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Layers)) draw_pane(layers_, a), show_pane(layers_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Refs)) draw_pane(refs_panel_, a), show_pane(refs_panel_, f->x, f->y, s);
    draw_pane(bar_, a);
    show_pane(bar_, 0, 0, s);
    if (a.is_waiting()) {
        SDL_SetRenderDrawColor(renderer_.get(), 0, 0, 0, 110);
        const SDL_FRect all = rect(0, 0, a.w * s, a.h * s);
        SDL_RenderFillRect(renderer_.get(), &all);
    }
    if (const auto f = a.frame(Panel::Question)) draw_pane(question_, a), show_pane(question_, f->x, f->y, s);
    if (!a.note.empty()) {
        draw_pane(note_, a);
        show_pane(note_, (a.w - (note_.w - 2 * note_.edge) / s) / 2, a.h - 58, s);
    }
}

}  // namespace app

#include "app/view.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <string_view>

#include "paint/numbers.hpp"

namespace app {

using paint::Point;

namespace {

constexpr size_t MOST_TILES = 800;  // to keep on the graphics card, 200 MB of them. More only if all are on the screen
constexpr size_t MOST_SPARE = 64;
constexpr int LONG_ENOUGH = 300;  // pictures for which a ground was much too big, before a smaller one is made
constexpr double SQUARES = 3;  // from this zoom on the pixels of the canvas are shown as squares
constexpr uint32_t WHITE_PAPER = 0xffffff, DARK_PAPER = 0x262626;

SDL_FRect rect(double x, double y, double w, double h) { return {float(x), float(y), float(w), float(h)}; }
double in_degrees(double angle) { return angle * 180 / std::numbers::pi; }
SDL_FlipMode flip_of(const paint::Camera& c) { return c.flipped ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE; }

// Pixels are premultiplied, so colors fade along with the alpha.
void set_opacity(SDL_Texture* t, float opacity) {
    SDL_SetTextureColorModFloat(t, opacity, opacity, opacity);
    SDL_SetTextureAlphaModFloat(t, opacity);
}

// Makes a picture half as wide and half as high. An odd row or column at the end counts twice.
void halve(std::vector<uint8_t>& pixels, size_t& w, size_t& h) {
    const size_t half_w = (w + 1) / 2, half_h = (h + 1) / 2;
    // No pixel is written before it was read.
    for (size_t y = 0; y < half_h; y++) for (size_t x = 0; x < half_w; x++) for (size_t k = 0; k < 4; k++) {
        auto at = [&](size_t dx, size_t dy) { return uint32_t(pixels[(std::min(y * 2 + dy, h - 1) * w + std::min(x * 2 + dx, w - 1)) * 4 + k]); };
        pixels[(y * half_w + x) * 4 + k] = uint8_t((at(0, 0) + at(1, 0) + at(0, 1) + at(1, 1) + 2) / 4);
    }
    w = half_w;
    h = half_h;
}

// The box on the canvas that holds all of it that is in sight, if w by h pixels of the window show it.
struct Box {
    double x, y, w, h;
};
Box in_sight(const paint::Camera& c, double w, double h) {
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
    SDL_SetAppMetadata("Brushfire", BRUSHFIRE_VERSION, "brushfire");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        NoWindow why("start");
        SDL_Quit();
        throw why;
    }
}

View::View(look::Font font, int w, int h) : font_(std::move(font)) {
    window_.reset(SDL_CreateWindow("Brushfire", w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    if (!window_) throw NoWindow("open a window");
    renderer_.reset(SDL_CreateRenderer(window_.get(), nullptr));
    if (!renderer_) throw NoWindow("draw in the window");
    const Sint64 most = SDL_GetNumberProperty(SDL_GetRendererProperties(renderer_.get()), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0);
    if (most > 0) most_ = int(std::min<Sint64>(most, most_));
    // Without these the app still works.
    SDL_SetWindowMinimumSize(window_.get(), 480, 320);
    // On Wayland the screen always shows whole pictures, and takes the last one it was given. Waiting for it there would
    // only make them old: SDL waits when a picture is drawn already, so the pen would be a picture further by then.
    const char* driver = SDL_GetCurrentVideoDriver();
    waits_ = !(driver && std::string_view(driver) == "wayland" && SDL_SetRenderVSync(renderer_.get(), 0));
    if (waits_) SDL_SetRenderVSync(renderer_.get(), 1);
    SDL_SetRenderDrawBlendMode(renderer_.get(), SDL_BLENDMODE_BLEND);
    constexpr SDL_SystemCursor KINDS[] = {SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_CROSSHAIR, SDL_SYSTEM_CURSOR_MOVE};
    for (size_t i = 0; i < cursors_.size(); i++) cursors_[i].reset(SDL_CreateSystemCursor(KINDS[i]));
    const SDL_BlendMode under = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                                           SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    const SDL_BlendMode atop = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_DST_ALPHA, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                                                          SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    if (Texture t = blank_tile()) {
        if (SDL_SetTextureBlendMode(t.get(), under)) under_ = under;
        if (SDL_SetTextureBlendMode(t.get(), atop)) atop_ = atop;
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

uint64_t View::beat_ns() const {
    if (waits_) return 0;
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_.get()));
    const double hz = mode ? double(mode->refresh_rate) : 0;
    return uint64_t(1e9 / (hz >= 20 ? std::min(hz, 500.0) : 60));
}

// The app's own canvas fills the window, and the panels are in front of it.
View::Canvas View::Canvas::of(App& a) {
    if (Studio* const s = a.studio.get()) return {s->pad.drawing, s->pad.no, s->pad.camera, s->paper(), a.scale, s->dark ? DARK_PAPER : WHITE_PAPER};
    return {a.drawing, a.drawing_no, a.camera, {0, 0, a.w * a.scale, a.h * a.scale}, a.scale, WHITE_PAPER};
}

void View::draw(App& a) {
    now_++;
    draw_canvas(Canvas::of(a));
    if (a.studio) draw_studio(*a.studio);
    else {
        studio_.reset();
        draw_lines(a);
        draw_panels(a);
    }
    draw_front(a);
    set_cursor(a.cursor());
    set_title(a);
    set_writing(a.is_writing());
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
    std::string title = a.name() + (a.is_unsaved() ? " *" : "") + " - Brushfire";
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

void View::draw_canvas(const Canvas& canvas) {
    if (drawing_ != canvas.no) {
        forget_tiles();
        drawing_ = canvas.no;
    }
    SDL_Renderer* const r = renderer_.get();
    const paint::Camera& c = canvas.camera;
    // The part of the copy that is in sight, with some room so that its edges are out of sight. If that is more than the
    // graphics card can take, a smaller copy has to do.
    const Box box = in_sight(c, canvas.at.w, canvas.at.h);
    auto seen_at = [&](int level) {
        const double coarse = double(1 << level);
        return Sight{level, paint::whole_number<int64_t>(std::floor(box.x / coarse)) - 1, paint::whole_number<int64_t>(std::floor(box.y / coarse)) - 1,
                     int64_t(std::ceil(box.w / coarse)) + 3, int64_t(std::ceil(box.h / coarse)) + 3};
    };
    Sight s = seen_at(c.level());
    while (std::max(s.w, s.h) > most_ && s.level < paint::LEVELS - 1) s = seen_at(s.level + 1);
    // Places of the canvas to one pixel of the copy, and pixels of the window to one of the copy.
    const double coarse = double(1 << s.level), zoom = c.zoom * coarse;
    SDL_Texture* const sheet = ground_for(sheet_, s.w, s.h);
    if (!sheet) return;
    SDL_SetRenderTarget(r, sheet);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);
    draw_layers(canvas.drawing, s, sheet);
    SDL_SetRenderTarget(r, nullptr);
    SDL_SetRenderDrawColor(r, uint8_t(canvas.paper >> 16), uint8_t(canvas.paper >> 8), uint8_t(canvas.paper), 255);
    SDL_RenderClear(r);
    // From here on places are counted from the corner of the canvas, and nothing gets beyond its sides.
    const SDL_Rect inside{int(canvas.at.x), int(canvas.at.y), int(std::ceil(canvas.at.w)), int(std::ceil(canvas.at.h))};
    SDL_SetRenderViewport(r, &inside);
    draw_refs(canvas, false);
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
    draw_refs(canvas, true);
    draw_veil(canvas, s, from, to);
    SDL_SetRenderViewport(r, nullptr);
    std::erase_if(refs_, [&](const auto& t) { return !canvas.drawing.reference(t.first); });
    if (tiles_.size() <= MOST_TILES) return;
    for (auto t = tiles_.begin(); t != tiles_.end();) {
        if (t->second.seen == now_) {
            ++t;
            continue;
        }
        keep_spare(std::move(t->second.texture));
        t = tiles_.erase(t);
    }
}

// Puts the layers together on the sheet, which is what is drawn on now and is empty.
void View::draw_layers(paint::Drawing& d, const Sight& s, SDL_Texture* sheet) {
    using paint::Mix;
    const auto& layers = d.layers();
    bool multiplies = false, clips = false;
    for (size_t i = 0; i < layers.size(); i++) {
        if (!d.shows(i)) continue;
        multiplies |= layers[i].mix == Mix::Multiply;
        clips |= d.is_clipped(i);
    }
    SDL_Texture* const group = clips && atop_ ? ground_for(group_, s.w, s.h) : nullptr;
    if ((multiplies && !under_) || (clips && !group)) return draw_flat(d, s);
    for (size_t i = 0, end = 0; i < layers.size(); i = end) {
        const paint::Layer& base = layers[i];
        bool alone = true;
        for (end = i + 1; end < layers.size() && layers[end].clipped; end++) alone &= !layers[end].shows();
        if (!base.shows()) continue;
        if (alone) {
            draw_layer(d, i, s, base.opacity, base.mix, false);
            continue;
        }
        SDL_SetRenderTarget(renderer_.get(), group);
        SDL_SetRenderDrawColor(renderer_.get(), 0, 0, 0, 0);
        SDL_RenderClear(renderer_.get());
        draw_layer(d, i, s, 1, Mix::Normal, false);
        for (size_t k = i + 1; k < end; k++)
            if (layers[k].shows()) draw_layer(d, k, s, layers[k].opacity, layers[k].mix, true);
        SDL_SetRenderTarget(renderer_.get(), sheet);
        const SDL_FRect all = rect(0, 0, double(s.w), double(s.h));
        put(group, &all, all, base.opacity, base.mix);
    }
}

// Lays the tiles of a layer that are in sight over what is there already, or only `atop` of the paint that is.
void View::draw_layer(paint::Drawing& d, size_t i, const Sight& s, float opacity, paint::Mix mix, bool atop) {
    const uint64_t id = d.layers()[i].id;
    s.each_tile([&](paint::Key key, SDL_FRect to) {
        const paint::Tile* tile = d.shown_tile(i, s.level, key);
        SDL_Texture* const t = tile ? upload({id, s.level, key}, *tile) : nullptr;
        if (!t) return;
        if (!atop) return put(t, nullptr, to, opacity, mix);
        set_opacity(t, opacity);
        SDL_SetTextureBlendMode(t, mix == paint::Mix::Multiply ? SDL_BLENDMODE_MUL : *atop_);
        SDL_RenderTexture(renderer_.get(), t, nullptr, &to);
    });
}

// Lays something over what is there already.
void View::put(SDL_Texture* t, const SDL_FRect* from, const SDL_FRect& to, float opacity, paint::Mix mix) {
    set_opacity(t, opacity);
    if (mix == paint::Mix::Multiply && under_) {
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_MUL);
        SDL_RenderTexture(renderer_.get(), t, from, &to);
        // That was for the places where something is. The others take it as it is.
        SDL_SetTextureBlendMode(t, *under_);
    } else SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_RenderTexture(renderer_.get(), t, from, &to);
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
void View::draw_refs(const Canvas& canvas, bool above) {
    const paint::Camera& c = canvas.camera;
    for (const paint::Reference& ref : canvas.drawing.references()) {
        if (ref.above != above || !ref.shows() || ref.w == 0 || ref.h == 0) continue;
        const Point mid = c.to_window(ref.pose.mid.x, ref.pose.mid.y);
        const double w = ref.pose.w * 2 * c.zoom, h = ref.pose.h * 2 * c.zoom, reach = std::hypot(w, h) / 2;
        if (mid.x + reach < 0 || mid.y + reach < 0 || mid.x - reach > canvas.at.w || mid.y - reach > canvas.at.h) continue;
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

// Grays out what is beside the selected area, with stripes, so that it is not taken for paint. `from` and `to` are how the
// canvas is shown.
void View::draw_veil(const Canvas& canvas, const Sight& s, const SDL_FRect& from, const SDL_FRect& to) {
    const paint::Stencil* const area = canvas.drawing.area();
    // What was in there is on its way to another place.
    if (!area || canvas.drawing.has_moved_piece()) return;
    SDL_Renderer* const r = renderer_.get();
    const double w = canvas.at.w, h = canvas.at.h;
    SDL_Texture *const beside = ground_for(group_, s.w, s.h), *const veil = ground_for(veil_, int64_t(std::ceil(w)), int64_t(std::ceil(h)));
    if (!beside || !veil) return;
    SDL_SetRenderTarget(r, beside);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    s.each_tile([&](paint::Key key, SDL_FRect at) {
        const paint::Stencil::Part& part = area->part(s.level, key);
        if (part.much == paint::Stencil::Much::All) SDL_RenderFillRect(r, &at);
        if (part.much != paint::Stencil::Much::Some) return;
        SDL_Texture* const t = upload({std::numeric_limits<uint64_t>::max() - 1, s.level, key}, part.pixels, canvas.drawing.area_no());
        if (!t) return;
        set_opacity(t, 1);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        SDL_RenderTexture(r, t, nullptr, &at);
    });
    SDL_SetRenderTarget(r, veil);
    SDL_RenderClear(r);
    set_opacity(beside, 1);
    SDL_SetTextureBlendMode(beside, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_SetTextureScaleMode(beside, canvas.camera.zoom * double(1 << s.level) >= SQUARES ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    SDL_RenderTextureRotated(r, beside, &from, &to, in_degrees(canvas.camera.turn), nullptr, flip_of(canvas.camera));
    if (atop_) {
        // The stripes are as wide on the screen however close the canvas is.
        std::vector<SDL_Vertex> corners;
        auto band = [&](double x0, double x1, double lean, float light) {
            const SDL_FColor c{light, light, light, 1};
            const SDL_FPoint p[] = {{float(x0 + lean), 0}, {float(x1 + lean), 0}, {float(x1), float(h)}, {float(x0), float(h)}};
            for (int i : {0, 1, 2, 0, 2, 3}) corners.push_back({p[i], c, {}});
        };
        band(0, w, 0, 0.45f);
        const double step = 14 * canvas.scale;
        for (double x = -h; x < w; x += step) band(x, x + step / 2.8, h, 0.8f);
        SDL_SetRenderDrawBlendMode(r, *atop_);
        SDL_RenderGeometry(r, nullptr, corners.data(), int(corners.size()), nullptr, 0);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(r, nullptr);
    set_opacity(veil, atop_ ? 0.3f : 0.15f);
    const SDL_FRect all = rect(0, 0, w, h);
    SDL_RenderTexture(r, veil, &all, &all);
}

// Textures

Texture View::texture(SDL_TextureAccess access, int w, int h) {
    // Pixels that are 0xAABBGGRR.
    Texture t(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_ABGR8888, access, w, h));
    if (t) SDL_SetTextureBlendMode(t.get(), SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    return t;
}

// Is made bigger if it has to be, and smaller once it was much too big for a while, as after the canvas was turned.
SDL_Texture* View::ground_for(Ground& g, int64_t wide, int64_t high) {
    if (std::max(wide, high) > most_) return nullptr;
    g.too_big = int64_t(g.w) * g.h > 3 * wide * high ? g.too_big + 1 : 0;
    if (g.too_big > LONG_ENOUGH) g = {};
    const int w = int(wide), h = int(high);
    if (g.w >= w && g.h >= h) return g.texture.get();
    // Somewhat more than is needed, so that a slow zoom does not make a new one every time.
    const int more_w = std::min(std::max(g.w, w + w / 8), most_), more_h = std::min(std::max(g.h, h + h / 8), most_);
    g = {};  // first, so that there is room for the new one
    Texture t = texture(SDL_TEXTUREACCESS_TARGET, more_w, more_h);
    if (!t) return nullptr;
    SDL_SetTextureScaleMode(t.get(), SDL_SCALEMODE_NEAREST);
    g = {std::move(t), more_w, more_h};
    return g.texture.get();
}

// The place of a tile on the graphics card, whose `rev` is 0 if nothing is there yet.
View::Slot* View::slot_for(const Site& at) {
    auto it = tiles_.find(at);
    if (it == tiles_.end()) {
        Texture t = blank_tile();
        if (!t) return nullptr;
        it = tiles_.emplace(at, Slot{std::move(t), 0, now_}).first;
    }
    it->second.seen = now_;
    return &it->second;
}

// A tile on the graphics card, the way it is now. Only what has changed goes there.
SDL_Texture* View::upload(const Site& at, const paint::Tile& tile) {
    Slot* const slot = slot_for(at);
    if (!slot) return nullptr;
    if (const paint::Patch p = tile.since(slot->rev); p != paint::NOTHING) {
        const SDL_Rect on{p.x0, p.y0, p.x1 - p.x0, p.y1 - p.y0};
        SDL_UpdateTexture(slot->texture.get(), &on, tile.pixels.data() + p.y0 * paint::SIDE + p.x0, paint::SIDE * 4);
    }
    slot->rev = tile.rev;
    return slot->texture.get();
}

SDL_Texture* View::upload(const Site& at, const paint::Pixels& pixels, uint64_t rev) {
    Slot* const slot = slot_for(at);
    if (!slot) return nullptr;
    if (slot->rev != rev) SDL_UpdateTexture(slot->texture.get(), nullptr, pixels.data(), paint::SIDE * 4);
    slot->rev = rev;
    return slot->texture.get();
}

SDL_Texture* View::upload_ref(const paint::Reference& r) {
    if (auto it = refs_.find(r.id); it != refs_.end()) return it->second.get();
    std::vector<uint8_t> pixels(r.pixels.size());
    for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
        const uint32_t alpha = r.pixels[i + 3];
        for (size_t k = 0; k < 3; k++) pixels[i + k] = uint8_t((r.pixels[i + k] * alpha + 127) / 255);
        pixels[i + 3] = uint8_t(alpha);
    }
    size_t w = r.w, h = r.h;
    while (std::max(w, h) > size_t(most_)) halve(pixels, w, h);
    Texture t = texture(SDL_TEXTUREACCESS_STATIC, int(w), int(h));
    if (!t) return nullptr;
    SDL_UpdateTexture(t.get(), nullptr, pixels.data(), int(w) * 4);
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
    if (const auto ring = a.ring()) mesh.double_ring(ring->at, ring->r);
    draw_mesh(mesh);
}

void View::draw_mesh(const Mesh& mesh) {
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
template <class Face, class From, class... More>
void View::draw_pane(Pane<Face>& p, const From& of, const More&... more) {
    Face face = Face::of(of);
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

void View::draw_studio(const Studio& s) {
    if (!studio_) studio_ = std::make_unique<StudioPanes>();
    Mesh mesh;
    if (const auto ring = s.ring()) mesh.double_ring(ring->at, ring->r);
    draw_mesh(mesh);
    auto show = [&](auto& pane, Studio::Panel p) {
        const Frame f = s.frame(p);
        draw_pane(pane, s);
        show_pane(pane, f.x, f.y, s.scale);
    };
    show(studio_->sections, Studio::Panel::Sections);
    show(studio_->settings, Studio::Panel::Settings);
    show(studio_->words, Studio::Panel::Words);
    show(studio_->foot, Studio::Panel::Foot);
    show(studio_->bar, Studio::Panel::Bar);
    if (!s.asks) return;
    darken(s.w * s.scale, s.h * s.scale);
    show(studio_->question, Studio::Panel::Question);
}

void View::draw_panels(const App& a) {
    const double s = a.scale;
    if (const auto f = a.frame(Panel::Area)) draw_pane(area_, a), show_pane(area_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Brushes)) draw_pane(brushes_, a), show_pane(brushes_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Colors)) draw_pane(colors_, a), show_pane(colors_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Layers)) draw_pane(layers_, a), show_pane(layers_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Refs)) draw_pane(refs_panel_, a), show_pane(refs_panel_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Library)) draw_pane(library_, a), show_pane(library_, f->x, f->y, s);
    if (const auto f = a.frame(Panel::Report)) draw_pane(report_, a), show_pane(report_, f->x, f->y, s);
    draw_pane(bar_, a);
    show_pane(bar_, 0, 0, s);
}

// All that waits for an answer cannot be used, so it is darker.
void View::darken(double w, double h) {
    SDL_SetRenderDrawColor(renderer_.get(), 0, 0, 0, 110);
    const SDL_FRect all = rect(0, 0, w, h);
    SDL_RenderFillRect(renderer_.get(), &all);
}

// The question and the note, which are in front of everything.
void View::draw_front(const App& a) {
    const double s = a.scale;
    if (a.is_waiting()) darken(a.w * s, a.h * s);
    if (const auto f = a.frame(Panel::Question)) draw_pane(question_, a), show_pane(question_, f->x, f->y, s);
    if (a.pointer && !a.dragged().empty()) draw_pane(dragged_, a), show_pane(dragged_, a.pointer->x / s + 14, a.pointer->y / s + 8, s);
    if (!a.note.empty()) {
        draw_pane(note_, a);
        const double wide = (note_.w - 2 * note_.edge) / s, high = (note_.h - 2 * note_.edge) / s, x = (a.w - wide) / 2;
        // Above the sliders of the studio, or above the bar for areas and the buttons of the library, if they are there.
        double y = a.h - 24 - high - (a.studio ? BAR_H : a.frame(Panel::Area) ? AREA_H + AREA_LIFT : 0);
        const auto f = a.studio ? std::nullopt : a.frame(Panel::Library);
        if (f && x < f->x + f->w && x + wide > f->x && y < f->y + f->h) y = std::min(y, f->y + a.stock().foot() - high - 8);
        show_pane(note_, x, y, s);
    }
}

}  // namespace app

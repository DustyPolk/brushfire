#include "app/pad.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <numbers>

#include "paint/numbers.hpp"

namespace app {

using namespace paint;

namespace {

constexpr auto SLICE = std::chrono::milliseconds(12);  // of painting again for one picture, so that the hand never waits
constexpr size_t BATCH = 8;                // touches that are painted at once. The clock is only looked at in between
constexpr uint64_t BEAT_NS = 8'000'000;    // from one touch of an example to the next
constexpr uint64_t PAUSE_NS = 300'000'000;  // from one example to the next
constexpr uint32_t BANDS[] = {0xff2a4ae8, 0xff3ad8fa, 0xff8a8f1f, 0xffc9622b};  // 0xAABBGGRR

// A number that no canvas of the app has.
uint64_t next_no() {
    static uint64_t last = uint64_t(1) << 32;
    return ++last;
}

// Whether nothing could be seen of the brush, or not all that it does, on empty paper.
bool needs_ground(const Recipe& r) { return r.does != Does::Paint || is_wet(r.glaze) || r.tone != Tone::Normal; }

void fill(Sheet& sheet, Area a, uint32_t color) {
    for (int64_t ty = a.y0 >> 8; ty <= (a.y1 - 1) >> 8; ty++)
        for (int64_t tx = a.x0 >> 8; tx <= (a.x1 - 1) >> 8; tx++)
            sheet.edit({int32_t(tx), int32_t(ty)}, [&](uint32_t* px) {
                const int64_t left = std::max(tx * SIDE, a.x0) & 255, wide = std::min(tx * SIDE + SIDE, a.x1) - std::max(tx * SIDE, a.x0);
                const int64_t top = std::max(ty * SIDE, a.y0), end = std::min(ty * SIDE + SIDE, a.y1);
                for (int64_t y = top; y < end; y++) std::fill_n(px + (y & 255) * SIDE + left, wide, color);
            });
}

Touch held(Touch t, const Pad::Look& look) {
    if (!t.pressure && look.pressure < 1) t.pressure = look.pressure;
    return t;
}

}  // namespace

Pad::Pad(Colors colors, Look look, double w, double h)
    : no(next_no()), colors_(colors), look_(std::move(look)), w_(std::max(w, 1.0)), h_(std::max(h, 1.0)) {
    show_examples();
}

void Pad::resize(double w, double h) {
    w = std::max(w, 1.0), h = std::max(h, 1.0);
    if (w == w_ && h == h_) return;
    if (!untouched_) camera.pan((w - w_) / 2, (h - h_) / 2);
    w_ = w, h_ = h;
    if (untouched_) show_examples();
}

// The hand

void Pad::press(const Touch& t) {
    untouched_ = false;
    last_.reset();
    if (!shows(look_)) shown_.reset();  // the strokes on the drawing are not all alike from now on
    strokes_.push_back({{t}, {camera.zoom, camera.lean(), camera.flipped}});
    drawing.press(look_.brush, colors_, strokes_.back().seen, held(t, look_));
}

void Pad::follow(const Touch& t) {
    if (!drawing.is_drawing()) return;
    strokes_.back().way.push_back(t);
    drawing.follow(held(t, look_));
}

void Pad::lift() { drawing.lift(); }

// The examples

template <class F> void Pad::add(int ms, F place) {
    const uint64_t from = strokes_.empty() ? PAUSE_NS : strokes_.back().way.back().at_ns + PAUSE_NS;
    const int steps = std::max(int(uint64_t(ms) * 1'000'000 / BEAT_NS), 1);
    Stroke s{{}, {camera.zoom}};
    for (int i = 0; i <= steps; i++) {
        Touch t = place(double(i) / steps);
        t.at_ns = from + uint64_t(i) * BEAT_NS;
        s.way.push_back(t);
    }
    strokes_.push_back(std::move(s));
}

// Lays them out so that there is room between them, however wide the brush is. One that is too wide for that is looked at
// from farther away.
void Pad::show_examples() {
    const double size = double(look_.brush.size), zoom = std::clamp(std::min(w_ / size / 7, h_ / size / 5), MIN_ZOOM, 1.0);
    const double w = w_ / zoom, h = h_ / zoom, edge = size / 2 + std::min(w, h) * 0.05;
    camera = {.zoom = zoom};
    strokes_.clear();
    untouched_ = true;
    constexpr double TURN = 2 * std::numbers::pi;
    // A slow wave, with a pressure that rises and falls.
    add(900, [&](double t) {
        return Touch{.x = lerp(edge, w - edge, t), .y = h * (0.29 - 0.12 * std::sin((t - 0.5) * TURN)),
                     .pressure = float(0.04 + 0.96 * std::sin(t * TURN / 2))};
    });
    // A loop, with a pen that leans to the right.
    const double r = std::min(h * 0.15, (w * 0.46 - edge) / 3), low = h * 0.73;
    add(800, [&](double t) {
        return Touch{.x = (edge + w * 0.46) / 2 + r * (3 * (t - 0.5) + 1.5 * std::sin(t * TURN)), .y = low + r * std::cos(t * TURN),
                     .pressure = float(0.75 * std::min({1.0, 8 * t, 8 * (1 - t)})), .tilt = 50, .toward = 0.125f};
    });
    // Quick dashes, as many as there is room for.
    const double from = w * 0.55, to = w * 0.82;
    const int dashes = int(std::clamp((to - from) / (size * 1.6), 2.0, 4.0));
    for (int i = 0; i < dashes; i++) {
        const double x = lerp(from, to, (i + 0.5) / dashes);
        add(72, [&](double t) {
            return Touch{.x = x + (t - 0.5) * h * 0.08, .y = low + (0.5 - t) * h * 0.24, .pressure = float(0.1 + 0.9 * std::sin(t * TURN / 2))};
        });
    }
    add(160, [&](double) { return Touch{.x = w - edge, .y = low, .pressure = 1.0f}; });
    lay_ground();
    run_.reset();
    shown_.reset();
    last_.reset();
}

void Pad::clear() {
    strokes_.clear();
    untouched_ = false;
    run_.reset();
    shown_.reset();
    last_.reset();
}

// Bands of color. Some lie side by side, and in the middle there is paper between them.
void Pad::lay_ground() {
    ground_ = Layer{.name = "Pad", .sheet = {}};
    const double w = w_ / camera.zoom, h = h_ / camera.zoom;
    constexpr double FROM[] = {0.04, 0.25, 0.54, 0.75}, WIDE = 0.21;
    const int64_t top = std::llround(h * 0.04), end = std::llround(h * 0.96) + 1;
    for (size_t i = 0; i < std::size(BANDS); i++)
        fill(ground_.sheet, {std::llround(w * FROM[i]), top, std::llround(w * (FROM[i] + WIDE)) + 1, end}, BANDS[i]);
}

// Painting again

void Pad::tick(uint64_t now_ns) {
    if (drawing.is_drawing()) return drawing.tick(now_ns);
    // One that has begun is brought to its end even if the brush is another one by now. Otherwise nothing would change
    // while a slider moves.
    if (!run_ && !shows(wanted()) && !bring_back()) begin();
    if (run_) go_on();
}

bool Pad::bring_back() {
    if (!last_ || last_->look != wanted()) return false;
    std::swap(*shown_, last_->look);
    std::swap(drawing, last_->drawing);
    no = next_no();
    return true;
}

void Pad::begin() {
    std::vector<Layer> layers;
    if (needs_ground(*wanted().brush.make)) layers.push_back(ground_);
    run_ = Run{wanted(), Drawing(std::move(layers))};
}

void Pad::go_on() {
    const auto end = std::chrono::steady_clock::now() + SLICE;
    Run& r = *run_;
    while (r.stroke < strokes_.size()) {
        const Stroke& s = strokes_[r.stroke];
        const Touch t = held(s.way[r.touch], r.look);
        if (r.touch == 0) r.drawing.press(r.look.brush, colors_, s.seen, t);
        else r.drawing.follow(t);
        r.touch++;
        if (r.touch == s.way.size()) {
            r.drawing.lift();
            r.stroke++;
            r.touch = 0;
        } else if (r.touch % BATCH == 0) r.drawing.tick(t.at_ns);
        else continue;
        if (r.stroke < strokes_.size() && std::chrono::steady_clock::now() >= end) return;
    }
    if (shown_) last_ = Last{std::move(*shown_), std::move(drawing)};
    drawing = std::move(r.drawing);
    no = next_no();
    shown_ = std::move(r.look);
    run_.reset();
}

}  // namespace app

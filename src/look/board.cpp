#include "look/board.hpp"

#include <plutovg.h>

namespace look {

namespace {

constexpr double MOST = 16384;  // pixels a side

}  // namespace

uint32_t premultiplied(Ink ink) {
    const double a = std::clamp(ink.alpha, 0.0, 1.0);
    auto part = [&](int shift) { return uint32_t((ink.rgb >> shift & 255) * a + 0.5); };
    return part(16) | part(8) << 8 | part(0) << 16 | uint32_t(a * 255 + 0.5) << 24;
}

uint32_t over(uint32_t low, uint32_t top) {
    constexpr uint32_t PAIR = 0x00ff00ff, HALF = 0x00800080;
    const uint32_t left = 255 - (top >> 24);
    uint32_t rb = (low & PAIR) * left + HALF, ga = (low >> 8 & PAIR) * left + HALF;
    rb = (rb + (rb >> 8 & PAIR)) >> 8 & PAIR;
    ga = (ga + (ga >> 8 & PAIR)) >> 8 & PAIR;
    return top + (rb | ga << 8);
}

uint32_t between(uint32_t from, uint32_t to, double t) {
    uint32_t out = 0;
    for (int shift : {16, 8, 0}) {
        const double a = from >> shift & 255, b = to >> shift & 255;
        out |= uint32_t(a + (b - a) * t + 0.5) << shift;
    }
    return out;
}

void Board::Gone::operator()(plutovg_surface* s) const { plutovg_surface_destroy(s); }
void Board::Gone::operator()(plutovg_canvas* c) const { plutovg_canvas_destroy(c); }

Board::Board(double width, double height, double scale_, double around) : scale(scale_), edge(std::round(around * scale_)) {
    auto side = [&](double units) { return int(std::clamp(std::ceil(units * scale) + 2 * edge, 1.0, MOST)); };
    w = side(width);
    h = side(height);
    pixels.assign(size_t(w) * size_t(h), 0);
    surface_.reset(plutovg_surface_create_for_data(reinterpret_cast<unsigned char*>(pixels.data()), w, h, w * 4));
    canvas_.reset(plutovg_canvas_create(surface_.get()));
    plutovg_canvas_set_line_cap(canvas_.get(), PLUTOVG_LINE_CAP_ROUND);
    plutovg_canvas_set_line_join(canvas_.get(), PLUTOVG_LINE_JOIN_ROUND);
}

// The path that is on the canvas now, with a color. PlutoVG keeps red where the boards have blue, so it gets the two the
// other way round.
void Board::fill(Ink ink) {
    plutovg_canvas_set_rgba(canvas_.get(), float((ink.rgb & 255) / 255.0), float((ink.rgb >> 8 & 255) / 255.0), float((ink.rgb >> 16 & 255) / 255.0),
                            float(ink.alpha));
    plutovg_canvas_fill(canvas_.get());
}

void Board::line(double width, Ink ink) {
    plutovg_canvas_set_line_width(canvas_.get(), float(width));
    plutovg_canvas_set_rgba(canvas_.get(), float((ink.rgb & 255) / 255.0), float((ink.rgb >> 8 & 255) / 255.0), float((ink.rgb >> 16 & 255) / 255.0),
                            float(ink.alpha));
    plutovg_canvas_stroke(canvas_.get());
}

void Board::box(double x0, double y0, double x1, double y1, double r) {
    plutovg_canvas_round_rect(canvas_.get(), float(x0), float(y0), float(x1 - x0), float(y1 - y0), float(r), float(r));
}

void Board::rect(double x, double y, double wide, double high, double r, Ink ink) {
    box(sharp(x), sharp(y), sharp(x + wide), sharp(y + high), r * scale);
    fill(ink);
}

void Board::frame(double x, double y, double wide, double high, double r, double px, Ink ink) {
    const double half = px / 2;
    box(sharp(x) + half, sharp(y) + half, sharp(x + wide) - half, sharp(y + high) - half, std::max(r * scale - half, 0.0));
    line(px, ink);
}

void Board::rule(double x, double y, double wide, Ink ink) {
    box(sharp(x), sharp(y), sharp(x + wide), sharp(y) + 1, 0);
    fill(ink);
}

void Board::disc(double x, double y, double r, Ink ink) {
    plutovg_canvas_circle(canvas_.get(), float(x * scale + edge), float(y * scale + edge), float(r * scale));
    fill(ink);
}

void Board::circle(double x, double y, double r, double width, Ink ink) {
    plutovg_canvas_circle(canvas_.get(), float(x * scale + edge), float(y * scale + edge), float(r * scale));
    line(width * scale, ink);
}

void Board::curve(std::span<const At> places, double width, Ink ink) {
    for (size_t i = 0; i < places.size(); i++) {
        const float x = float(places[i].x * scale + edge), y = float(places[i].y * scale + edge);
        if (i == 0) plutovg_canvas_move_to(canvas_.get(), x, y);
        else plutovg_canvas_line_to(canvas_.get(), x, y);
    }
    line(width * scale, ink);
}

void Board::shade(double x, double y, double wide, double high, uint32_t top, uint32_t low) {
    each(x, y, wide, high, [&](double, double py) { return premultiplied({between(top, low, std::clamp((py - y) / high, 0.0, 1.0))}); });
}

void Board::shadow(double x, double y, double wide, double high, double r, double reach, double strength) {
    const double cx = x + wide / 2, cy = y + high / 2;
    each(x - reach, y - reach, wide + reach * 2, high + reach * 2, [&](double px, double py) {
        const double dx = std::max(std::abs(px - cx) - wide / 2 + r, 0.0), dy = std::max(std::abs(py - cy) - high / 2 + r, 0.0);
        // Most of it would be under the box.
        if (dx == 0 && dy == 0) return 0u;
        const double t = std::clamp(1 - (std::sqrt(dx * dx + dy * dy) - r) / reach, 0.0, 1.0);
        return uint32_t(t * t * strength * 255 + 0.5) << 24;
    });
}

void Board::text(const Font& f, std::string_view text, double x, double y, double size, Ink ink) {
    // Letters that stand on a whole pixel are sharper.
    f.outline(text, x * scale + edge, sharp(y), size * scale, plutovg_canvas_get_path(canvas_.get()));
    fill(ink);
}

void Board::text_mid(const Font& f, std::string_view text, double x, double y, double size, Ink ink) {
    this->text(f, text, x - f.width(text, size) / 2, y, size, ink);
}

void Board::grid(const char* path, double x, double y, double size) {
    const float k = float(size / 24 * scale);
    plutovg_matrix_t to;
    plutovg_matrix_init(&to, k, 0, 0, k, float(x * scale + edge), float(y * scale + edge));
    plutovg_path_t* p = plutovg_canvas_get_path(canvas_.get());
    plutovg_path_parse(p, path, -1);
    plutovg_path_transform(p, &to);
}

void Board::icon(const char* path, double x, double y, double size, double width, Ink ink) {
    grid(path, x, y, size);
    line(width * size / 24 * scale, ink);
}

void Board::shape(const char* path, double x, double y, double size, Ink ink) {
    grid(path, x, y, size);
    fill(ink);
}

void Board::stamp(std::span<const uint32_t> picture, int wide, double x, double y) {
    const int left = int(sharp(x)), top = int(sharp(y));
    for (int i = 0; i < int(picture.size()); i++) {
        const int px = left + i % wide, py = top + i / wide;
        if (picture[size_t(i)] != 0 && px >= 0 && py >= 0 && px < w && py < h) lay(px, py, picture[size_t(i)]);
    }
}

}  // namespace look

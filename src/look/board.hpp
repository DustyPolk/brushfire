// A picture for a panel to be drawn on, with a see-through background.
//
// Places and sizes are in units that are as big on every screen. A unit takes up `scale` pixels. The sides of boxes go to
// whole pixels, so that they are sharp whatever the scale is.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "look/font.hpp"

struct plutovg_canvas;
struct plutovg_surface;

namespace look {

// What something is drawn with: a color, 0xRRGGBB, and how much of it.
struct Ink {
    uint32_t rgb = 0;
    double alpha = 1;
};
uint32_t premultiplied(Ink ink);          // 0xAABBGGRR
uint32_t over(uint32_t low, uint32_t top);  // one premultiplied pixel laid over another
uint32_t between(uint32_t from, uint32_t to, double t);  // some way from one 0xRRGGBB to another

struct At {
    double x, y;
};

class Board {
public:
    // For a panel of `width` by `height` units, with some more units around it for its shadow.
    Board(double width, double height, double scale, double around);

    int w, h;                      // in pixels
    std::vector<uint32_t> pixels;  // premultiplied, 0xAABBGGRR
    double scale;
    double edge;  // pixels around the panel; places are counted from inside of them

    void rect(double x, double y, double wide, double high, double r, Ink ink);  // with corners of radius r
    // The edge of such a box, some pixels wide and on its inside.
    void frame(double x, double y, double wide, double high, double r, double px, Ink ink);
    void rule(double x, double y, double wide, Ink ink);  // a line across, one pixel high, below y
    void disc(double x, double y, double r, Ink ink);
    void circle(double x, double y, double r, double width, Ink ink);
    void curve(std::span<const At> places, double width, Ink ink);  // from one place to the next
    void shade(double x, double y, double wide, double high, uint32_t top, uint32_t low);
    void shadow(double x, double y, double wide, double high, double r, double reach, double strength);  // of a box that goes on top
    // A line of text that starts at x and stands on y, or has its middle at x.
    void text(const Font& f, std::string_view text, double x, double y, double size, Ink ink);
    void text_mid(const Font& f, std::string_view text, double x, double y, double size, Ink ink);
    // A picture on a grid of 24 by 24, `size` units a side, made of lines of some width on that grid, or filled.
    void icon(const char* path, double x, double y, double size, double width, Ink ink);
    void shape(const char* path, double x, double y, double size, Ink ink);
    // Lays a picture that is `wide` pixels wide over the board. Its corner goes to a whole pixel near (x, y).
    void stamp(std::span<const uint32_t> picture, int wide, double x, double y);

    // Lays a pixel of its own over each one in a box. `f` gets the middle of the pixel, in units.
    template <class F>
    void each(double x, double y, double wide, double high, F f) {
        auto whole = [](double at, int most) { return int(std::clamp(at, 0.0, double(most))); };
        const int x0 = whole(std::floor(x * scale + edge), w), x1 = whole(std::ceil((x + wide) * scale + edge), w);
        const int y0 = whole(std::floor(y * scale + edge), h), y1 = whole(std::ceil((y + high) * scale + edge), h);
        for (int py = y0; py < y1; py++)
            for (int px = x0; px < x1; px++)
                if (const uint32_t p = f((px + 0.5 - edge) / scale, (py + 0.5 - edge) / scale)) lay(px, py, p);
    }

private:
    struct Gone {
        void operator()(plutovg_surface* s) const;
        void operator()(plutovg_canvas* c) const;
    };
    double sharp(double at) const { return std::round(at * scale) + edge; }  // in pixels
    void lay(int x, int y, uint32_t p) {
        uint32_t& at = pixels[size_t(y) * size_t(w) + size_t(x)];
        at = over(at, p);
    }
    void box(double x0, double y0, double x1, double y1, double r);
    void fill(Ink ink);
    void line(double width, Ink ink);
    void grid(const char* path, double x, double y, double size);

    std::unique_ptr<plutovg_surface, Gone> surface_;
    std::unique_ptr<plutovg_canvas, Gone> canvas_;
};

}  // namespace look

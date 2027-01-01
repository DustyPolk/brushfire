// Gray pictures for tips and grains.
#include <algorithm>
#include <array>
#include <cstdlib>

#include "files/brushes.hpp"
#include "files/letters.hpp"

namespace files {

namespace {

// Fainter than this is taken for noise around a shape, and not for a part of it.
constexpr int FAINT = 8;

uint8_t brightness(const Image& image, size_t i) {
    const uint8_t* p = image.pixels.data() + 4 * i;
    return uint8_t((299 * p[0] + 587 * p[1] + 114 * p[2] + 500) / 1000);
}

// Whether some of it can be seen through, so that the alpha says where the shape is.
bool has_alpha(const Image& image) {
    for (size_t i = 3; i < image.pixels.size(); i += 4)
        if (image.pixels[i] < 250) return true;
    return false;
}

void check(const Image& image) {
    if (image.w == 0 || image.h == 0 || image.pixels.size() != size_t(image.w) * image.h * 4) throw BadFile("a picture in it is damaged");
}

// Where a picture without alpha paints: where it differs from what is around its edge, darker on a bright ground and
// brighter on a dark one. A photo of paper is never quite even, so what varies as much as the ground does is left out.
std::vector<uint8_t> shape_of(const Image& image) {
    const size_t w = image.w, h = image.h;
    std::vector<uint8_t> edge;
    for (size_t x = 0; x < w; x++) edge.push_back(brightness(image, x)), edge.push_back(brightness(image, (h - 1) * w + x));
    for (size_t y = 1; y + 1 < h; y++) edge.push_back(brightness(image, y * w)), edge.push_back(brightness(image, y * w + w - 1));
    std::sort(edge.begin(), edge.end());
    const int ground = edge[edge.size() / 2];
    std::vector<int> off;  // how far the places of the ground are from its middle
    for (uint8_t v : edge)
        if (std::abs(v - ground) <= 32) off.push_back(std::abs(v - ground));
    std::sort(off.begin(), off.end());
    const int noise = off[off.size() * 9 / 10];
    const bool is_dark = ground < 128;
    const int from = is_dark ? ground + noise : 255 - ground + noise;  // of the ground, as the shape is counted
    std::vector<uint8_t> out(w * h);
    for (size_t i = 0; i < out.size(); i++) {
        const int v = is_dark ? brightness(image, i) : 255 - brightness(image, i);
        out[i] = uint8_t(v <= from ? 0 : ((v - from) * 255 + (255 - from) / 2) / (255 - from));
    }
    return out;
}

std::vector<uint8_t> alpha_of(const Image& image) {
    std::vector<uint8_t> out(size_t(image.w) * image.h);
    for (size_t i = 0; i < out.size(); i++) out[i] = image.pixels[4 * i + 3];
    return out;
}

// Which pixels of a longer line one of a shorter line covers, and how much each of them counts for it.
struct Cover {
    size_t first;
    std::vector<float> parts;
};
std::vector<Cover> covers(size_t from, size_t to) {
    const double each = double(from) / double(to);
    std::vector<Cover> out;
    for (size_t i = 0; i < to; i++) {
        const double a = double(i) * each, b = double(i + 1) * each;
        Cover c{size_t(a), {}};
        for (size_t k = c.first; k < from && double(k) < b; k++)
            c.parts.push_back(float((std::min(double(k) + 1, b) - std::max(double(k), a)) / each));
        out.push_back(std::move(c));
    }
    return out;
}

// Each new pixel is the mean of all that it covers.
std::vector<uint8_t> shrunk(const std::vector<uint8_t>& gray, size_t w, size_t h, size_t to_w, size_t to_h) {
    const std::vector<Cover> across = covers(w, to_w), down = covers(h, to_h);
    std::vector<uint8_t> out;
    out.reserve(to_w * to_h);
    for (const Cover& rows : down) {
        std::vector<float> line(w, 0);
        for (size_t i = 0; i < rows.parts.size(); i++) {
            const uint8_t* row = &gray[(rows.first + i) * w];
            for (size_t x = 0; x < w; x++) line[x] += float(row[x]) * rows.parts[i];
        }
        for (const Cover& pixels : across) {
            float sum = 0;
            for (size_t i = 0; i < pixels.parts.size(); i++) sum += line[pixels.first + i] * pixels.parts[i];
            out.push_back(uint8_t(sum + 0.5f));
        }
    }
    return out;
}

}  // namespace

paint::Picture tip_from(const Image& image, const std::string& name) {
    check(image);
    const std::vector<uint8_t> shape = has_alpha(image) ? alpha_of(image) : shape_of(image);
    const size_t w = image.w, h = image.h;
    // The box around all that is at least so strong: left, top, right, bottom.
    auto box = [&](int strong) {
        std::array<size_t, 4> b{w, h, 0, 0};
        for (size_t y = 0; y < h; y++)
            for (size_t x = 0; x < w; x++)
                if (shape[y * w + x] >= strong) b = {std::min(b[0], x), std::min(b[1], y), std::max(b[2], x + 1), std::max(b[3], y + 1)};
        return b;
    };
    auto b = box(FAINT);
    if (b[2] == 0) b = box(1);  // all of it is faint
    if (b[2] == 0) throw BadFile("there is nothing in the picture to paint with");
    // With one empty pixel around, or what the picture itself has there.
    const size_t cw = b[2] - b[0] + 2, ch = b[3] - b[1] + 2;
    std::vector<uint8_t> cut(cw * ch, 0);
    for (size_t y = 0; y < ch; y++)
        for (size_t x = 0; x < cw; x++) {
            const size_t sx = b[0] + x, sy = b[1] + y;  // one more than the place in the picture
            if (sx >= 1 && sy >= 1 && sx <= w && sy <= h) cut[y * cw + x] = shape[(sy - 1) * w + sx - 1];
        }
    return picture_of(cw, ch, std::move(cut), name, BIGGEST_TIP);
}

paint::Picture grain_from(const Image& image, const std::string& name) {
    check(image);
    std::vector<uint8_t> gray = alpha_of(image);
    if (!has_alpha(image))
        for (size_t i = 0; i < gray.size(); i++) gray[i] = brightness(image, i);
    return picture_of(image.w, image.h, std::move(gray), name);
}

paint::Picture picture_of(size_t w, size_t h, std::vector<uint8_t> gray, const std::string& name, int most) {
    if (w == 0 || h == 0 || gray.size() != w * h) throw BadFile("a picture in it is damaged");
    const size_t longer = std::max(w, h);
    if (longer > size_t(most)) {
        const size_t to_w = std::max<size_t>(w * size_t(most) / longer, 1), to_h = std::max<size_t>(h * size_t(most) / longer, 1);
        gray = shrunk(gray, w, h, to_w, to_h);
        w = to_w, h = to_h;
    }
    return std::make_shared<const paint::Gray>(int(w), int(h), std::move(gray), as_name(name));
}

}  // namespace files

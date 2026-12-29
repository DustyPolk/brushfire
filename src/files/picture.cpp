#include "files/picture.hpp"

#include <algorithm>
#include <cstring>

#include "paint/pixels.hpp"

namespace files {

using namespace paint;

namespace {

constexpr int64_t MARGIN = 16;  // empty paper around the drawing, in pixels
constexpr int64_t MOST = 64'000'000, LONGEST = 30'000;

Image copy_out(Drawing& d, int level, Area a, bool bare) {
    const int64_t w = a.x1 - a.x0, h = a.y1 - a.y0;
    Image out{uint32_t(w), uint32_t(h), Bytes(size_t(w * h) * 4, bare ? 0 : 255)};
    Pixels tile(AREA);
    for (int64_t ty = a.y0 >> 8; ty <= (a.y1 - 1) >> 8; ty++)
        for (int64_t tx = a.x0 >> 8; tx <= (a.x1 - 1) >> 8; tx++) {
            if (!d.flatten(level, {int32_t(tx), int32_t(ty)}, tile.data())) continue;
            for (uint32_t& p : tile) p = bare ? straight(p) : on_paper(p);
            // The part of the tile that is on the picture.
            const int64_t left = std::max(tx * SIDE, a.x0), right = std::min(tx * SIDE + SIDE, a.x1);
            for (int64_t y = std::max(ty * SIDE, a.y0); y < std::min(ty * SIDE + SIDE, a.y1); y++)
                std::memcpy(&out.pixels[size_t(((y - a.y0) * w + left - a.x0) * 4)], &tile[size_t((y & 255) * SIDE + (left & 255))],
                            size_t(right - left) * 4);
        }
    return out;
}

}  // namespace

Picture picture(Drawing& d, const std::optional<Area>& part, bool bare) {
    const auto all = d.bounds();
    if (!all) {
        const bool hidden = std::any_of(d.layers().begin(), d.layers().end(), [](const Layer& l) { return l.sheet.count() > 0; });
        throw BadFile(hidden ? "all that is drawn is hidden" : "nothing is drawn yet");
    }
    const Area area = part.value_or(*all);
    const int64_t margin = part ? 0 : MARGIN;
    if (!area.meets(*all)) throw BadFile("nothing is drawn there");
    for (int level = 0; level < LEVELS; level++) {
        const Area a{(area.x0 >> level) - margin, (area.y0 >> level) - margin, ((area.x1 - 1) >> level) + 1 + margin,
                     ((area.y1 - 1) >> level) + 1 + margin};
        const int64_t w = a.x1 - a.x0, h = a.y1 - a.y0;
        if (w <= LONGEST && h <= LONGEST && w * h <= MOST) return {copy_out(d, level, a, bare), 1 << level};
    }
    throw BadFile("the drawing is too big for a picture");
}

int export_picture(Drawing& d, const std::string& path, const std::optional<Area>& part, bool bare) {
    const Picture p = picture(d, part, bare);
    const Bytes png = encode_png(p.image.w, p.image.h, p.image.pixels);
    if (png.empty()) throw BadFile("the drawing is too big for a picture");
    write_file(path, png, false);
    return p.shrunk;
}

}  // namespace files

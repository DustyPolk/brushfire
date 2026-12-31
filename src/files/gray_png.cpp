// Gray PNG files, which the pictures of brushes are kept in.
//
// They are not left to libpng, as a small file may hold far more data than its picture has rows, and libpng unpacks all of it, which can
// take minutes.
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string_view>

#include "files/big_endian.hpp"
#include "files/images.hpp"

namespace files {

namespace {

constexpr std::array<uint8_t, 8> MARK{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};

[[noreturn]] void damaged() { throw BadFile("the image is damaged"); }

// Of the pixels on the left, above, and above on the left, the one that is nearest to left + above - corner.
uint8_t nearest(int left, int above, int corner) {
    const int to_left = std::abs(above - corner), to_above = std::abs(left - corner), to_corner = std::abs(left + above - 2 * corner);
    return uint8_t(to_left <= to_above && to_left <= to_corner ? left : to_above <= to_corner ? above : corner);
}

// Undoes the five ways in which PNG writes down a row: as it is, or how much more each pixel is than the one on its left, than the one above,
// than the middle between these two, or than the nearest one.
void read_row(size_t way, uint8_t* row, const uint8_t* above, size_t w) {
    uint8_t left = 0, corner = 0;
    switch (way) {
        case 0: break;
        case 1: for (size_t x = 0; x < w; x++) row[x] = left = uint8_t(row[x] + left); break;
        case 2: for (size_t x = 0; x < w; x++) row[x] = uint8_t(row[x] + above[x]); break;
        case 3: for (size_t x = 0; x < w; x++) row[x] = left = uint8_t(row[x] + (left + above[x]) / 2); break;
        case 4:
            for (size_t x = 0; x < w; x++) {
                row[x] = left = uint8_t(row[x] + nearest(left, above[x], corner));
                corner = above[x];
            }
            break;
        default: damaged();
    }
}

struct Part {
    std::string_view name;
    std::span<const uint8_t> data;
};
// There is a sum behind each part. The ZIP file has one of all of them, so it is not looked at here.
Part part_in(BigEndian& in) {
    const uint32_t size = in.u32();
    const auto name = in.take(4), data = in.take(size);
    in.take(4);
    return {{reinterpret_cast<const char*>(name.data()), name.size()}, data};
}

// As many bytes as the rows have, and none of what may come after them.
Bytes unpacked(BigEndian in, size_t size) {
    Bytes out;
    z_stream z{};
    if (inflateInit(&z) != Z_OK) damaged();
    try {
        // Room is taken as it is needed, as the size may be a lie.
        for (int state = Z_OK; state == Z_OK && out.size() < size;) {
            while (z.avail_in == 0) {
                const Part p = part_in(in);
                if (p.name != "IDAT") continue;
                z.next_in = const_cast<uint8_t*>(p.data.data());
                z.avail_in = uInt(p.data.size());
            }
            const size_t had = out.size();
            out.resize(std::min(size, std::max<size_t>(2 * had, 1 << 18)));
            z.next_out = out.data() + had;
            z.avail_out = uInt(out.size() - had);
            state = inflate(&z, Z_NO_FLUSH);
            out.resize(out.size() - z.avail_out);
        }
    } catch (const BadFile&) {}  // there are no more parts
    inflateEnd(&z);
    if (out.size() < size) damaged();
    return out;
}

}  // namespace

GrayImage decode_gray_png(std::span<const uint8_t> bytes, size_t most) {
    BigEndian in(bytes);
    if (const auto mark = in.take(MARK.size()); !std::equal(mark.begin(), mark.end(), MARK.begin(), MARK.end())) damaged();
    const Part first = part_in(in);
    if (first.name != "IHDR" || first.data.size() != 13) damaged();
    BigEndian head(first.data);
    const uint32_t w = head.u32(), h = head.u32();
    if (uint64_t(w) * h > most) throw BadFile("the image is too large");
    if (w == 0 || h == 0) damaged();
    constexpr uint8_t OURS[] = {8, 0, 0, 0, 0};
    const auto kind = head.take(5);
    GrayImage out{w, h, {}};
    out.pixels.reserve(size_t(w) * h);
    if (!std::equal(kind.begin(), kind.end(), OURS)) {
        // A file that somebody made by hand
        const Bytes colors = decode_image(bytes).image.pixels;
        for (size_t i = 0; i < colors.size(); i += 4) {
            const int light = (299 * colors[i] + 587 * colors[i + 1] + 114 * colors[i + 2] + 500) / 1000;
            out.pixels.push_back(uint8_t((light * colors[i + 3] + 127) / 255));
        }
        return out;
    }
    const size_t wide = size_t(w) + 1;
    Bytes rows = unpacked(in, wide * h);
    const Bytes none(w);
    for (size_t y = 0; y < h; y++) {
        uint8_t* const row = &rows[y * wide + 1];
        read_row(row[-1], row, y > 0 ? row - wide : none.data(), w);
        out.pixels.insert(out.pixels.end(), row, row + w);
    }
    return out;
}

}  // namespace files

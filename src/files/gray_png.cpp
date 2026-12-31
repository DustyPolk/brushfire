// Gray PNG files, which the pictures of brushes are kept in.
//
// They are not left to libpng, for two reasons. A small file may hold far more data than its picture has rows, and libpng unpacks all of it,
// which can take minutes. And a grain is noise, in which libpng looks for repetitions that are not there. That takes ten times as long as all
// else, and there is no way to share it out.
#include <zlib.h>

#include <algorithm>
#include <array>
#include <exception>
#include <memory>
#include <new>
#include <string_view>

#include "files/big_endian.hpp"
#include "files/images.hpp"
#include "paint/crew.hpp"

namespace files {

namespace {

constexpr std::array<uint8_t, 8> MARK{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};

constexpr size_t WAYS = 5;            // to write down a row
constexpr size_t PIECE = 256u << 10;  // bytes of rows that are packed at once

[[noreturn]] void damaged() { throw BadFile("the image is damaged"); }

// Of the pixels on the left, above, and above on the left, the one that is nearest to left + above - corner. That is the corner if three times
// its value lies between the others, once the sum of both is taken off.
uint8_t nearest(int left, int above, int corner) {
    const int less = std::min(left, above), more = std::max(left, above), middle = 3 * corner - left - above;
    const int one = more <= middle ? less : corner;
    return uint8_t(middle <= less ? more : one);
}

// The five ways of PNG to write down a row: as it is, or how much more each pixel is than the one on its left, than the one above, than the
// middle between these two, or than the nearest one. To be written, both rows have an empty pixel in front of them.
void write_row(size_t way, const uint8_t* row, const uint8_t* above, size_t w, uint8_t* to) {
    const uint8_t *const left = row - 1, *const corner = above - 1;
    switch (way) {
        case 0: std::copy(row, row + w, to); break;
        case 1: for (size_t x = 0; x < w; x++) to[x] = uint8_t(row[x] - left[x]); break;
        case 2: for (size_t x = 0; x < w; x++) to[x] = uint8_t(row[x] - above[x]); break;
        case 3: for (size_t x = 0; x < w; x++) to[x] = uint8_t(row[x] - (left[x] + above[x]) / 2); break;
        default: for (size_t x = 0; x < w; x++) to[x] = uint8_t(row[x] - nearest(left[x], above[x], corner[x]));
    }
}
void read_row(size_t way, const uint8_t* from, const uint8_t* above, size_t w, uint8_t* row) {
    uint8_t left = 0, corner = 0;
    switch (way) {
        case 0: std::copy(from, from + w, row); break;
        case 1: for (size_t x = 0; x < w; x++) row[x] = left = uint8_t(from[x] + left); break;
        case 2: for (size_t x = 0; x < w; x++) row[x] = uint8_t(from[x] + above[x]); break;
        case 3: for (size_t x = 0; x < w; x++) row[x] = left = uint8_t(from[x] + (left + above[x]) / 2); break;
        case 4:
            for (size_t x = 0; x < w; x++) {
                row[x] = left = uint8_t(from[x] + nearest(left, above[x], corner));
                corner = above[x];
            }
            break;
        default: damaged();
    }
}

// Some rows of a picture. Each piece is packed on its own, so threads can share the work. Their size does not go by how many threads there are,
// so the file is the same everywhere.
struct Piece {
    const GrayPixels* of;
    size_t from, to;     // the rows
    Bytes packed = {};   // none if there was no memory
    uint32_t check = 1;  // the sum that zlib wants
};

// The rows, each in the way that leaves the smallest numbers, with the number of that way in front.
Bytes rows_of(const Piece& p) {
    const size_t w = p.of->w;
    Bytes out, row(w + 1), above(w + 1);
    out.reserve((w + 1) * (p.to - p.from));
    const auto fetch = [&](size_t y, Bytes& to) { std::copy_n(p.of->pixels.data() + y * w, w, to.data() + 1); };
    if (p.from > 0) fetch(p.from - 1, above);
    std::array<Bytes, WAYS> ways;
    ways.fill(Bytes(w));
    for (size_t y = p.from; y < p.to; y++) {
        fetch(y, row);
        size_t best = 0, least = SIZE_MAX;
        for (size_t way = 0; way < WAYS; way++) {
            write_row(way, row.data() + 1, above.data() + 1, w, ways[way].data());
            size_t sum = 0;
            for (const uint8_t v : ways[way]) sum += std::min<unsigned>(v, 256u - v);
            if (sum < least) best = way, least = sum;
        }
        out.push_back(uint8_t(best));
        out.insert(out.end(), ways[best].begin(), ways[best].end());
        row.swap(above);
    }
    return out;
}

// Without what zlib puts before and behind it. More can follow unless it is the last one.
Bytes deflated(const Bytes& data, int strategy, bool is_last) {
    z_stream z{};
    if (deflateInit2(&z, Z_BEST_SPEED, Z_DEFLATED, -MAX_WBITS, 9, strategy) != Z_OK) throw std::bad_alloc();
    const std::unique_ptr<z_stream, int (*)(z_stream*)> held(&z, deflateEnd);
    Bytes out(deflateBound(&z, uLong(data.size())) + 16);
    z.next_in = const_cast<uint8_t*>(data.data());
    z.avail_in = uInt(data.size());
    z.next_out = out.data();
    z.avail_out = uInt(out.size());
    deflate(&z, is_last ? Z_FINISH : Z_SYNC_FLUSH);
    out.resize(z.total_out);
    return out;
}

void pack(Piece& p) {
    const Bytes rows = rows_of(p);
    const bool is_last = p.to == p.of->h;
    // Noise gets smallest if only runs of the same byte are looked for, and that is quick. Dots and lines that repeat need a search.
    Bytes runs = deflated(rows, Z_RLE, is_last), found = deflated(rows, Z_DEFAULT_STRATEGY, is_last);
    p.check = uint32_t(adler32_z(1, rows.data(), rows.size()));
    p.packed = std::move(runs.size() <= found.size() ? runs : found);
}

void put(Bytes& to, uint32_t number) {
    for (int i = 3; i >= 0; i--) to.push_back(uint8_t(number >> (8 * i)));
}
void put_part(Bytes& to, std::string_view name, const Bytes& data) {
    put(to, uint32_t(data.size()));
    const size_t from = to.size();
    to.insert(to.end(), name.begin(), name.end());
    to.insert(to.end(), data.begin(), data.end());
    put(to, uint32_t(crc32_z(0, to.data() + from, to.size() - from)));
}

// The pieces are all of one picture.
Bytes file_of(const GrayPixels& picture, std::span<Piece> pieces) {
    Bytes head, data{0x78, 0x01};  // what zlib begins with
    put(head, picture.w);
    put(head, picture.h);
    head.insert(head.end(), {8, 0, 0, 0, 0});  // bits, gray, and the only or the plain way of everything else
    uLong check = 1;
    for (Piece& p : pieces) {
        data.insert(data.end(), p.packed.begin(), p.packed.end());
        check = adler32_combine(check, p.check, z_off_t((picture.w + size_t(1)) * (p.to - p.from)));
        p.packed = {};
    }
    put(data, uint32_t(check));
    Bytes out(MARK.begin(), MARK.end());
    out.reserve(data.size() + 64);
    put_part(out, "IHDR", head);
    put_part(out, "IDAT", data);
    put_part(out, "IEND", {});
    return out;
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
std::unique_ptr<uint8_t[]> unpacked(BigEndian in, size_t size) {
    auto out = std::make_unique_for_overwrite<uint8_t[]>(size);
    z_stream z{};
    if (inflateInit(&z) != Z_OK) damaged();
    const std::unique_ptr<z_stream, int (*)(z_stream*)> held(&z, inflateEnd);
    z.next_out = out.get();
    z.avail_out = uInt(size);
    while (z.avail_out > 0) {
        const Part p = part_in(in);
        if (p.name != "IDAT") continue;
        z.next_in = const_cast<uint8_t*>(p.data.data());
        z.avail_in = uInt(p.data.size());
        const int state = inflate(&z, Z_NO_FLUSH);
        if (z.avail_out > 0 && state != Z_OK && state != Z_BUF_ERROR) damaged();  // or it ends too early. An empty part does nothing
    }
    return out;
}

}  // namespace

std::vector<Bytes> encode_gray_pngs(const std::vector<GrayPixels>& pictures) {
    std::vector<Piece> pieces;
    std::vector<size_t> ends;
    for (const GrayPixels& g : pictures) {
        const size_t rows = std::max<size_t>(PIECE / (g.w + size_t(1)), 1);
        for (size_t y = 0; y < g.h; y += rows) pieces.push_back({&g, y, std::min<size_t>(y + rows, g.h)});
        ends.push_back(pieces.size());
    }
    paint::share_out(pieces.size(), [&](size_t i) {
        try { pack(pieces[i]); } catch (const std::exception&) { pieces[i].packed = {}; }  // a thread may throw nothing
    });
    std::vector<Bytes> out;
    size_t from = 0;
    for (size_t i = 0; i < pictures.size(); i++) {
        const std::span<Piece> its(pieces.data() + from, ends[i] - from);
        if (std::any_of(its.begin(), its.end(), [](const Piece& p) { return p.packed.empty(); })) throw std::bad_alloc();
        out.push_back(file_of(pictures[i], its));
        from = ends[i];
    }
    return out;
}
Bytes encode_gray_png(uint32_t w, uint32_t h, std::span<const uint8_t> pixels) { return std::move(encode_gray_pngs({{w, h, pixels}})[0]); }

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
    if (!std::equal(kind.begin(), kind.end(), OURS)) {
        // A file that somebody made by hand
        const Bytes colors = decode_image(bytes).image.pixels;
        out.pixels.reserve(colors.size() / 4);
        for (size_t i = 0; i < colors.size(); i += 4) {
            const int light = (299 * colors[i] + 587 * colors[i + 1] + 114 * colors[i + 2] + 500) / 1000;
            out.pixels.push_back(uint8_t((light * colors[i + 3] + 127) / 255));
        }
        return out;
    }
    const auto rows = unpacked(in, (size_t(w) + 1) * h);
    out.pixels.resize(size_t(w) * h);
    const Bytes none(w);
    for (size_t y = 0; y < h; y++) {
        const uint8_t* const from = rows.get() + y * (size_t(w) + 1);
        uint8_t* const row = out.pixels.data() + y * w;
        read_row(*from, from + 1, y > 0 ? row - w : none.data(), w, row);
    }
    return out;
}

}  // namespace files

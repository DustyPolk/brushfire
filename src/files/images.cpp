#include "files/images.hpp"

#include <png.h>
#include <webp/decode.h>
#include <webp/demux.h>

#include <climits>
#include <csetjmp>
#include <cstring>
#include <memory>
#include <string_view>

#define STBI_NO_STDIO
#define QOI_NO_STDIO
#include "qoi.h"
#include "stb_image.h"

namespace files {

extern thread_local size_t stb_most;  // see stb.cpp

namespace {

constexpr uint64_t MOST_PIXELS = 32'000'000, LONGEST = 1 << 24;  // stb_image reads no longer side
constexpr size_t MOST_SCANS = 250;

enum class Kind { Png, Jpeg, Gif, Bmp, Ppm, Webp, Qoi, Unknown };

Kind kind_of(std::span<const uint8_t> b) {
    auto starts = [&](std::string_view with, size_t at = 0) {
        return b.size() >= at + with.size() && std::memcmp(b.data() + at, with.data(), with.size()) == 0;
    };
    if (starts("\x89PNG\r\n\x1a\n")) return Kind::Png;
    if (starts("\xff\xd8\xff")) return Kind::Jpeg;
    if (starts("GIF87a") || starts("GIF89a")) return Kind::Gif;
    if (starts("BM")) return Kind::Bmp;
    if (starts("P3") || starts("P6")) return Kind::Ppm;
    if (starts("RIFF") && starts("WEBP", 8)) return Kind::Webp;
    if (starts("qoif")) return Kind::Qoi;
    return Kind::Unknown;
}

[[noreturn]] void damaged() { throw BadFile("the image is damaged"); }

// Looks at the size before any room is taken for the pixels.
Image sized(uint64_t w, uint64_t h) {
    if (w == 0 || h == 0) throw BadFile("the image is empty");
    if (w > LONGEST || h > LONGEST || w * h > MOST_PIXELS) throw BadFile("the image is too large");
    return {uint32_t(w), uint32_t(h), {}};
}

void take_pixels(Image& to, const uint8_t* from) {
    if (!from) damaged();
    to.pixels.assign(from, from + size_t(to.w) * to.h * 4);
}

Image decode_stb(std::span<const uint8_t> b) {
    int w = 0, h = 0, n = 0;
    if (!stbi_info_from_memory(b.data(), int(b.size()), &w, &h, &n)) damaged();
    Image out = sized(uint64_t(std::max(w, 0)), uint64_t(std::max(h, 0)));
    // Up to 8 bytes for each pixel and some for each row, or all of the file. Room is doubled when it is not enough.
    stb_most = 2 * std::max(8 * size_t(w) * size_t(h) + 16 * (size_t(w) + size_t(h)), b.size()) + 4096;
    int dw = 0, dh = 0;
    std::unique_ptr<uint8_t, void (*)(void*)> px(stbi_load_from_memory(b.data(), int(b.size()), &dw, &dh, &n, 4), stbi_image_free);
    if (px && (dw != w || dh != h)) damaged();
    take_pixels(out, px.get());
    return out;
}

// How often a JPEG file goes over its pixels, to make them finer. Most do so ten times at most. But ten bytes are enough for it, so a small
// file could keep the program busy for hours.
size_t scans_in(std::span<const uint8_t> b) {
    size_t scans = 0;
    for (size_t at = 2; at + 4 <= b.size();) {
        const uint8_t kind = b[at + 1];
        if (b[at] != 0xff || kind == 0xff) at++;                               // pixels, or a gap
        else if (kind <= 0x01 || (kind >= 0xd0 && kind <= 0xd7)) at += 2;      // a mark among them
        else if (kind == 0xd9) break;                                          // the end. Some phones put a video behind it
        else scans += kind == 0xda, at += 2 + (size_t(b[at + 2]) << 8 | b[at + 3]);
    }
    return scans;
}

Image decode_qoi(std::span<const uint8_t> b) {
    auto be32 = [&](size_t at) { return uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | b[at + 3]; };
    if (b.size() < 14) damaged();
    Image out = sized(be32(4), be32(8));
    qoi_desc desc;
    std::unique_ptr<void, void (*)(void*)> px(qoi_decode(b.data(), int(b.size()), &desc, 4), std::free);
    take_pixels(out, static_cast<uint8_t*>(px.get()));
    return out;
}

Image decode_webp(std::span<const uint8_t> b) {
    WebPBitstreamFeatures is;
    if (WebPGetFeatures(b.data(), b.size(), &is) != VP8_STATUS_OK) damaged();
    Image out = sized(uint64_t(std::max(is.width, 0)), uint64_t(std::max(is.height, 0)));
    if (!is.has_animation) {
        out.pixels.resize(size_t(out.w) * out.h * 4);
        if (!WebPDecodeRGBAInto(b.data(), b.size(), out.pixels.data(), out.pixels.size(), int(out.w * 4))) damaged();
        return out;
    }
    // Of an animation, the first picture.
    WebPData data{b.data(), b.size()};
    std::unique_ptr<WebPAnimDecoder, void (*)(WebPAnimDecoder*)> all(WebPAnimDecoderNew(&data, nullptr), WebPAnimDecoderDelete);
    WebPAnimInfo info;
    if (!all || !WebPAnimDecoderGetInfo(all.get(), &info) || info.canvas_width != out.w || info.canvas_height != out.h) damaged();
    uint8_t* px = nullptr;
    int time = 0;
    if (!WebPAnimDecoderGetNext(all.get(), &px, &time)) damaged();
    take_pixels(out, px);
    return out;
}

// stb_image reads PPM too, but makes white darker in files whose largest value is not 255.
class Ppm {
public:
    explicit Ppm(std::span<const uint8_t> data) : data_(data) {}
    Image decode() {
        if (data_.size() < 3 || !(is_space(data_[2]) || data_[2] == '#')) damaged();
        const uint32_t w = number(), h = number();
        most_ = number();
        if (most_ == 0 || most_ > 65535) damaged();
        Image out = sized(w, h);
        // One space, or a comment and the end of its line, comes before the pixels.
        if (at_ < data_.size() && data_[at_] == '#') skip_comment();
        if (at_ == data_.size() || !is_space(data_[at_])) damaged();
        at_++;
        const bool as_text = data_[1] == '3';
        const size_t wide = !as_text && most_ > 255 ? 2 : 1, count = size_t(w) * h;
        if (data_.size() - at_ < count * 3 * wide) damaged();
        out.pixels.assign(count * 4, 255);
        for (size_t i = 0; i < count; i++)
            for (size_t c = 0; c < 3; c++) {
                uint32_t x = 0;
                if (as_text) x = number();
                else for (size_t k = 0; k < wide; k++) x = x << 8 | data_[at_++];
                out.pixels[i * 4 + c] = in_a_byte(x);
            }
        return out;
    }

private:
    static bool is_space(uint8_t c) { return c == ' ' || (c >= 9 && c <= 13); }
    void skip_comment() {
        while (at_ < data_.size() && data_[at_] != '\n' && data_[at_] != '\r') at_++;
    }
    uint32_t number() {
        for (; at_ < data_.size(); at_++) {
            if (data_[at_] == '#') skip_comment();
            if (at_ == data_.size() || !is_space(data_[at_])) break;
        }
        uint64_t n = 0;
        const size_t start = at_;
        for (; at_ < data_.size() && !is_space(data_[at_]) && data_[at_] != '#'; at_++) {
            if (data_[at_] < '0' || data_[at_] > '9' || at_ - start >= 10) damaged();
            n = n * 10 + (data_[at_] - '0');
        }
        if (at_ == start || n > UINT32_MAX) damaged();
        return uint32_t(n);
    }
    // The nearest one. In the middle between two, the even one.
    uint8_t in_a_byte(uint32_t x) const {
        if (x > most_) damaged();
        const uint32_t q = x * 255 / most_, twice = x * 255 % most_ * 2;
        return uint8_t(twice > most_ || (twice == most_ && (q & 1)) ? q + 1 : q);
    }
    std::span<const uint8_t> data_;
    size_t at_ = 2;
    uint32_t most_ = 0;
};

void png_put(png_structp png, png_bytep data, size_t n) {
    auto* out = static_cast<Bytes*>(png_get_io_ptr(png));
    bool full = false;
    try { out->insert(out->end(), data, data + n); } catch (...) { full = true; }
    if (full) png_error(png, "out of memory");
}
void png_done(png_structp) {}
void png_quiet(png_structp, png_const_charp) {}
[[noreturn]] void png_stop(png_structp png, png_const_charp) { png_longjmp(png, 1); }

// Nothing in here may need to be cleaned up, as an error jumps out of it.
bool write_png(png_structp png, png_infop info, uint32_t w, uint32_t h, const uint8_t* pixels, bool alpha) {
    if (setjmp(png_jmpbuf(png))) return false;
    png_set_user_limits(png, 0x7fffffff, 0x7fffffff);
    png_set_IHDR(png, info, w, h, 8, alpha ? PNG_COLOR_TYPE_RGBA : PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    // Drawings are flat: more work hardly makes them smaller.
    png_set_compression_level(png, 4);
    png_write_info(png, info);
    if (!alpha) png_set_filler(png, 0, PNG_FILLER_AFTER);
    for (uint32_t y = 0; y < h; y++) png_write_row(png, pixels + size_t(y) * w * 4);
    png_write_end(png, info);
    return true;
}

}  // namespace

Decoded decode_image(std::span<const uint8_t> bytes) {
    const Kind kind = kind_of(bytes);
    if (kind == Kind::Unknown) throw BadFile("the image format is not supported");
    if (bytes.size() > INT_MAX || (kind == Kind::Jpeg && scans_in(bytes) > MOST_SCANS)) damaged();
    Decoded out;
    out.image = kind == Kind::Webp  ? decode_webp(bytes)
                : kind == Kind::Qoi ? decode_qoi(bytes)
                : kind == Kind::Ppm ? Ppm(bytes).decode()
                                    : decode_stb(bytes);
    if (kind == Kind::Bmp || kind == Kind::Ppm) out.raw = encode_png(out.image.w, out.image.h, out.image.pixels);
    if (out.raw.empty()) out.raw.assign(bytes.begin(), bytes.end());
    return out;
}

Decoded load_image(const std::string& path) { return decode_image(read_file(path)); }

Bytes encode_png(uint32_t w, uint32_t h, std::span<const uint8_t> pixels) {
    bool alpha = false;
    for (size_t i = 3; i < pixels.size() && !alpha; i += 4) alpha = pixels[i] != 255;
    Bytes out;
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, png_stop, png_quiet);
    if (!png) return out;
    png_infop info = png_create_info_struct(png);
    if (info) png_set_write_fn(png, &out, png_put, png_done);
    if (!info || !write_png(png, info, w, h, pixels.data(), alpha)) out.clear();
    png_destroy_write_struct(&png, &info);
    return out;
}

}  // namespace files

// Whether images of all kinds are read as they should be.
#include <malloc.h>
#include <zlib.h>

#include <chrono>

#include "doctest.h"
#include "samples.hpp"

using namespace samples;
using files::Bytes;

namespace {

Bytes bytes(std::string_view text) { return {text.begin(), text.end()}; }
std::string why(const Bytes& b) { return fault([&] { files::decode_image(b); }); }

// The smallest files that other programs make of one red and one half see-through blue pixel.
const Bytes GIF = {'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 0x80, 0, 0, 255, 0, 0, 0, 0, 255,
                   ',', 0,   0,   0,   0,   1,   0, 1, 0, 0, 2,    2, 0x44, 1, 0, ';'};
const Bytes QOI = {'q', 'o', 'i', 'f', 0, 0, 0, 2, 0, 0, 0, 1, 4, 0, 0xfe, 255, 0, 0, 0xff, 0, 0, 255, 128, 0, 0, 0, 0, 0, 0, 0, 1};
const Bytes BMP = {'B', 'M', 62, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24, 0, 0,
                   0,   0,   0,  0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 255, 0, 0, 0, 0};

// 64x64 pixels in one grey, of which only the first 8x8 are there.
const Bytes JPEG{0xff, 0xd8, 0xff, 0xdb, 0x00, 0x43, 0x00, 0x10, 0x0b, 0x0c, 0x0e, 0x0c, 0x0a, 0x10, 0x0e, 0x0d, 0x0e, 0x12, 0x11, 0x10, 0x13, 0x18,
                 0x28, 0x1a, 0x18, 0x16, 0x16, 0x18, 0x31, 0x23, 0x25, 0x1d, 0x28, 0x3a, 0x33, 0x3d, 0x3c, 0x39, 0x33, 0x38, 0x37, 0x40, 0x48, 0x5c,
                 0x4e, 0x40, 0x44, 0x57, 0x45, 0x37, 0x38, 0x50, 0x6d, 0x51, 0x57, 0x5f, 0x62, 0x67, 0x68, 0x67, 0x3e, 0x4d, 0x71, 0x79, 0x70, 0x64,
                 0x78, 0x5c, 0x65, 0x67, 0x63, 0xff, 0xc0, 0x00, 0x0b, 0x08, 0x00, 0x40, 0x00, 0x40, 0x01, 0x01, 0x11, 0x00, 0xff, 0xc4, 0x00, 0x14,
                 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xff, 0xc4, 0x00, 0x14,
                 0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xdd, 0x00, 0x04,
                 0x00, 0x01, 0xff, 0xda, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3f, 0x00, 0x6b, 0xff, 0xd9};

void put(Bytes& to, uint32_t number) {
    for (int i = 3; i >= 0; i--) to.push_back(uint8_t(number >> (8 * i)));
}
void put_part(Bytes& to, std::string_view name, const Bytes& data) {
    put(to, uint32_t(data.size()));
    Bytes whole = bytes(name);
    whole.insert(whole.end(), data.begin(), data.end());
    to.insert(to.end(), whole.begin(), whole.end());
    put(to, uint32_t(crc32_z(0, whole.data(), whole.size())));
}

// A PNG file of one pixel with the value 77, gray (0) or colored (6). Behind it are so many MB of nothing.
Bytes endless_png(uint8_t kind, size_t megabytes) {
    z_stream z{};
    REQUIRE(deflateInit(&z, Z_BEST_COMPRESSION) == Z_OK);
    const auto packed = [&](Bytes data, int how) {
        Bytes out(1 << 16);
        z.next_in = data.data(), z.avail_in = uInt(data.size());
        z.next_out = out.data(), z.avail_out = uInt(out.size());
        deflate(&z, how);
        out.resize(out.size() - z.avail_out);
        return out;
    };
    Bytes data = packed({0, 77, 0, 0, 0}, Z_FULL_FLUSH);  // the first byte of a row says how it is written down
    const Bytes nothing = packed(Bytes(1 << 20), Z_FULL_FLUSH);  // it does not go by what was before, so it can be repeated
    for (size_t i = 0; i < megabytes; i++) data.insert(data.end(), nothing.begin(), nothing.end());
    const Bytes end = packed({}, Z_FINISH);
    data.insert(data.end(), end.begin(), end.end());
    deflateEnd(&z);
    Bytes out = bytes("\x89PNG\r\n\x1a\n"), head;
    put(head, 1), put(head, 1);
    head.insert(head.end(), {8, kind, 0, 0, 0});
    put_part(out, "IHDR", head);
    put_part(out, "IDAT", data);
    put_part(out, "IEND", {});
    return out;
}

}  // namespace

TEST_CASE("images are told by their bytes") {
    CHECK((files::decode_image(GIF).image.pixels == Bytes{255, 0, 0, 255}));
    CHECK((files::decode_image(QOI).image.pixels == Bytes{255, 0, 0, 255, 0, 0, 255, 128}));
    CHECK((files::decode_image(BMP).image.pixels == Bytes{255, 0, 0, 255, 0, 0, 255, 255}));
    const Bytes png = tiny_png(1, 2, 3, 77);
    files::Decoded d = files::decode_image(png);
    CHECK(d.image.w == 4);
    CHECK(d.image.h == 4);
    CHECK((Bytes(d.image.pixels.begin(), d.image.pixels.begin() + 4) == Bytes{1, 2, 3, 77}));
}

TEST_CASE("files stay as they are, but those that are not compressed become PNG") {
    CHECK((files::decode_image(GIF).raw == GIF));
    CHECK((files::decode_image(QOI).raw == QOI));
    for (const Bytes& b : {BMP, bytes("P3 2 1 255 255 0 0 0 0 255")}) {
        files::Decoded d = files::decode_image(b);
        CHECK(d.raw[1] == 'P');
        CHECK(d.raw[2] == 'N');
        CHECK((files::decode_image(d.raw).image.pixels == d.image.pixels));
        CHECK((d.image.pixels == Bytes{255, 0, 0, 255, 0, 0, 255, 255}));
    }
}

TEST_CASE("PPM files of all depths keep white white") {
    auto px = [](std::string_view text) { return files::decode_image(bytes(text)).image.pixels; };
    CHECK((px("P3\n# c\n2 1 100\n100 50 0  25 1 99\n") == Bytes{255, 128, 0, 255, 64, 3, 252, 255}));
    CHECK((px("P6 1 1 15 \x0f\x07\x01") == Bytes{255, 119, 17, 255}));
    CHECK((px("P6 1 1 65535#c\n\xff\xff\x80\x80\x01\x01") == Bytes{255, 128, 1, 255}));
    for (auto bad : {"P3 2 1 255 1 2 3", "P3 1 1 9 1 2 10", "P3 1 1 0 0 0 0", "P3 1 1 70000 0 0 0", "P3 1", "P3", "P3 1 1 255 1 x 3", "P6 1 1 255"})
        CHECK(why(bytes(bad)) == "the image is damaged");
}

TEST_CASE("what cannot be read is told, before any room is taken for it") {
    CHECK(why({}) == "the image format is not supported");
    CHECK(why(bytes("hello")) == "the image format is not supported");
    CHECK(why(bytes("P6 100000 100000 255 ")) == "the image is too large");
    CHECK(why(bytes("P6 8000 4001 255 ")) == "the image is too large");
    CHECK(why(bytes("P6 8000 4000 255 ")) == "the image is damaged");
    CHECK(why(bytes("P6 0 9 255 ")) == "the image is empty");
    Bytes qoi = QOI;
    qoi[4] = 0x7f;
    CHECK(why(qoi) == "the image is too large");
    const Bytes png = tiny_png(9, 9, 9, 9);
    for (size_t n = 8; n < png.size() - 12; n++) CHECK(why(Bytes(png.begin(), png.begin() + std::ptrdiff_t(n))) == "the image is damaged");
}

TEST_CASE("a small image that would take gigabytes is refused") {
    CHECK((files::decode_image(endless_png(6, 0)).image.pixels == Bytes{77, 0, 0, 0}));
    CHECK(why(endless_png(6, 1024)) == "the image is damaged");
}

TEST_CASE("a JPEG image can go over its pixels again, but not without end") {
    const Bytes scan(JPEG.end() - 13, JPEG.end() - 2);
    const auto with = [&](size_t scans, size_t behind) {
        Bytes out(JPEG.begin(), JPEG.end() - 13);
        for (size_t i = 0; i < scans; i++) out.insert(out.end(), scan.begin(), scan.end());
        out.insert(out.end(), JPEG.end() - 2, JPEG.end());
        for (size_t i = 0; i < behind; i++) out.insert(out.end(), scan.begin(), scan.end());
        return out;
    };
    CHECK((with(1, 0) == JPEG));
    CHECK(why(with(100, 0)) == "");
    CHECK(why(with(1, 100'000)) == "");  // as in photos that have a video behind them
    CHECK(why(with(100'000, 0)) == "the image is damaged");
}

TEST_CASE("what comes behind the last row of a gray picture takes no time") {
    const Bytes png = endless_png(0, 16'384);
    const auto start = std::chrono::steady_clock::now();
    CHECK((files::decode_gray_png(png, 1).pixels == Bytes{77}));
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
}

TEST_CASE("gray pictures of any size come back") {
    for (const auto& [w, h] : {std::pair{1u, 1u}, {1u, 70u}, {70u, 1u}, {33u, 21u}, {1024u, 700u}}) {
        Bytes noise(size_t(w) * h), slope(noise.size()), dots(noise.size());
        for (size_t i = 0; i < noise.size(); i++) {
            const size_t x = i % w, y = i / w;
            noise[i] = uint8_t(i * i * 2654435761u >> 11);
            slope[i] = uint8_t(x + 2 * y);
            dots[i] = x % 7 < 3 && y % 7 < 3 ? 255 : 0;
        }
        for (const Bytes& pixels : {noise, slope, dots}) {
            const files::GrayImage back = files::decode_gray_png(files::encode_gray_png(w, h, pixels), noise.size());
            CHECK(back.w == w);
            CHECK(back.h == h);
            CHECK((back.pixels == pixels));
        }
    }
}

TEST_CASE("a colored picture is read as a gray one, as dark as it can be seen through") {
    const Bytes png = files::encode_png(2, 2, Bytes{255, 255, 255, 255, 255, 0, 0, 255, 255, 255, 255, 100, 9, 9, 9, 0});
    CHECK((files::decode_gray_png(png, 4).pixels == Bytes{255, 76, 100, 0}));
    CHECK(fault([&] { files::decode_gray_png(png, 3); }) == "the image is too large");
}

TEST_CASE("what is missing of a damaged image is the same every time, and not what was in memory before") {
    std::vector<Bytes> seen;
    for (int junk : {0x11, 0xee}) {
        ::mallopt(M_PERTURB, junk);  // what new memory is filled with
        seen.push_back(files::decode_image(JPEG).image.pixels);
    }
    ::mallopt(M_PERTURB, 0);
    CHECK((seen[0] == seen[1]));
}

TEST_CASE("an image that is kept can be read again, however wide it is") {
    // The reader of PNG files takes no side that is longer than 2^24.
    for (size_t wide : {size_t(1) << 24, (size_t(1) << 24) + 1}) {
        Bytes ppm = bytes("P6 " + std::to_string(wide) + " 1 255\n");
        ppm.insert(ppm.end(), wide * 3, 0);
        files::Decoded d;
        const std::string first = fault([&] { d = files::decode_image(ppm); });
        if (first.empty()) CHECK(why(d.raw) == "");
        else CHECK(first == "the image is too large");
    }
}

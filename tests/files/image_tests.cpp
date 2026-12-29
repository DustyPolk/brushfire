// Whether images of all kinds are read as they should be.
#include <malloc.h>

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

TEST_CASE("what is missing of a damaged image is the same every time, and not what was in memory before") {
    // 64x64 pixels in one grey, of which only the first 8x8 are there.
    const Bytes jpeg{0xff, 0xd8, 0xff, 0xdb, 0x00, 0x43, 0x00, 0x10, 0x0b, 0x0c, 0x0e, 0x0c, 0x0a, 0x10, 0x0e, 0x0d, 0x0e, 0x12, 0x11, 0x10, 0x13, 0x18,
                     0x28, 0x1a, 0x18, 0x16, 0x16, 0x18, 0x31, 0x23, 0x25, 0x1d, 0x28, 0x3a, 0x33, 0x3d, 0x3c, 0x39, 0x33, 0x38, 0x37, 0x40, 0x48, 0x5c,
                     0x4e, 0x40, 0x44, 0x57, 0x45, 0x37, 0x38, 0x50, 0x6d, 0x51, 0x57, 0x5f, 0x62, 0x67, 0x68, 0x67, 0x3e, 0x4d, 0x71, 0x79, 0x70, 0x64,
                     0x78, 0x5c, 0x65, 0x67, 0x63, 0xff, 0xc0, 0x00, 0x0b, 0x08, 0x00, 0x40, 0x00, 0x40, 0x01, 0x01, 0x11, 0x00, 0xff, 0xc4, 0x00, 0x14,
                     0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xff, 0xc4, 0x00, 0x14,
                     0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xdd, 0x00, 0x04,
                     0x00, 0x01, 0xff, 0xda, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3f, 0x00, 0x6b, 0xff, 0xd9};
    std::vector<Bytes> seen;
    for (int junk : {0x11, 0xee}) {
        ::mallopt(M_PERTURB, junk);  // what new memory is filled with
        seen.push_back(files::decode_image(jpeg).image.pixels);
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

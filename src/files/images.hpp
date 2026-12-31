// Images from other programs, and PNG files for them.
#pragma once

#include <cstdint>
#include <span>
#include <string>

#include "files/disk.hpp"

namespace files {

inline const std::vector<std::string> PICTURE_ENDINGS{".png", ".jpg", ".jpeg", ".webp", ".bmp", ".gif", ".qoi", ".ppm"};

struct Image {
    uint32_t w = 0, h = 0;
    Bytes pixels;  // straight RGBA, row by row
};
struct Decoded {
    Image image;
    Bytes raw;  // the file as it was, or a PNG of it if that kind of file is not compressed
};

// PNG, JPEG, WebP, GIF, BMP, QOI or PPM, told by the bytes. Throws BadFile.
Decoded decode_image(std::span<const uint8_t> bytes);
Decoded load_image(const std::string& path);

// A picture that hides all behind it is written without alpha. Empty if it cannot be done.
Bytes encode_png(uint32_t w, uint32_t h, std::span<const uint8_t> pixels);

// Gray PNG files, one byte for each pixel, which the pictures of brushes are kept in.
struct GrayImage {
    uint32_t w = 0, h = 0;
    Bytes pixels;  // row by row
};
struct GrayPixels {
    uint32_t w = 0, h = 0;
    std::span<const uint8_t> pixels;
};
Bytes encode_gray_png(uint32_t w, uint32_t h, std::span<const uint8_t> pixels);
// Several at once, as threads share the work. The files do not depend on how many threads there are.
std::vector<Bytes> encode_gray_pngs(const std::vector<GrayPixels>& pictures);
// Throws BadFile, also for an image with more than `most` pixels, before any room is taken for them.
GrayImage decode_gray_png(std::span<const uint8_t> bytes, size_t most);

}  // namespace files

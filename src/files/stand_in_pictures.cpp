// Tips and grains out of images, in the simplest way.
#include <algorithm>

#include "files/brushes.hpp"

namespace files {

namespace {

bool has_alpha(const Image& image) {
    for (size_t i = 3; i < image.pixels.size(); i += 4)
        if (image.pixels[i] != 255) return true;
    return false;
}

uint8_t light_of(const uint8_t* p) { return uint8_t((p[0] * 54 + p[1] * 183 + p[2] * 19) >> 8); }

}  // namespace

paint::Picture tip_from(const Image& image, const std::string& name) {
    const bool clear = has_alpha(image);
    std::vector<uint8_t> gray;
    for (size_t i = 0; i + 3 < image.pixels.size(); i += 4) gray.push_back(clear ? image.pixels[i + 3] : uint8_t(255 - light_of(&image.pixels[i])));
    return picture_of(image.w, image.h, std::move(gray), name);
}

paint::Picture grain_from(const Image& image, const std::string& name) {
    std::vector<uint8_t> gray;
    for (size_t i = 0; i + 3 < image.pixels.size(); i += 4) gray.push_back(light_of(&image.pixels[i]));
    return picture_of(image.w, image.h, std::move(gray), name);
}

}  // namespace files

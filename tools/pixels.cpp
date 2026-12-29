// Decodes images the way the app does: pixels FILE...  writes FILE.cpp with the size and the pixels.
#include <cstdio>

#include "files/images.hpp"

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) try {
        const std::string path = argv[i];
        files::Image image = files::load_image(path).image;
        files::Bytes out;
        for (uint32_t n : {image.w, image.h})
            for (int s = 0; s < 32; s += 8) out.push_back(uint8_t(n >> s));
        out.insert(out.end(), image.pixels.begin(), image.pixels.end());
        files::write_file(path + ".cpp", out, false);
    } catch (const files::BadFile& bad) { std::fprintf(stderr, "%s: %s\n", argv[i], bad.what()); }
}

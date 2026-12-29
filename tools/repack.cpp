// Opens drawings with this app's reader and saves them again: repack FROM TO [FROM TO ...]
#include <cstdio>

#include "files/format.hpp"

int main(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; i += 2) try {
        files::Opened o = files::open(argv[i]);
        files::save(o.drawing, o.camera, argv[i + 1]);
    } catch (const files::BadFile& bad) {
        std::fprintf(stderr, "Could not open %s: %s\n", argv[i], bad.what());
        return 1;
    }
}

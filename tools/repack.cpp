// Opens drawings with this app's reader, and saves them again or exports them: repack FROM TO [FROM TO ...]
// Where TO ends with .png it is a picture.
#include <cstdio>

#include "files/format.hpp"
#include "files/picture.hpp"

int main(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; i += 2) try {
        files::Opened o = files::open(argv[i]);
        const std::string to = argv[i + 1];
        if (to.ends_with(".png")) files::export_picture(o.drawing, to);
        else files::save(o.drawing, o.camera, to);
    } catch (const files::BadFile& bad) {
        std::fprintf(stderr, "%s: %s\n", argv[i], bad.what());
        return 1;
    }
}

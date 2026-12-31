// Changes files at random and opens them, to see that nothing worse happens than an error text:
// fuzz SECONDS SEED FILE...   Build it with the sanitizers.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>

#include "files/brushes.hpp"
#include "files/format.hpp"
#include "files/json.hpp"
#include "files/zip.hpp"

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    std::mt19937 random(unsigned(std::atoi(argv[2])));
    std::vector<files::Bytes> all;
    for (int i = 3; i < argc; i++) all.push_back(files::read_file(argv[i]));
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(std::atoi(argv[1]));
    size_t runs = 0, fine = 0;
    for (; std::chrono::steady_clock::now() < end; runs++) {
        files::Bytes b = all[random() % all.size()];
        for (unsigned n = 1 + random() % 6; n > 0 && !b.empty(); n--) {
            // Mostly near the start, where the sizes are.
            const size_t at = random() % (random() % 2 ? b.size() : std::min<size_t>(b.size(), 128));
            switch (random() % 5) {
                case 0: b[at] = uint8_t(random()); break;
                case 1: b[at] ^= uint8_t(1u << random() % 8); break;
                case 2: b.resize(at); break;
                case 3: b.erase(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(std::min(b.size(), at + random() % 9))); break;
                case 4: for (size_t k = at; k < std::min(b.size(), at + 4); k++) b[k] = random() % 2 ? 0xff : 0; break;
            }
        }
        try {
            const bool drawing = b.size() > 8 && b[0] == 'B' && b[1] == 'L';
            // A property list with the settings of a brush. If it was changed within a ZIP file, that would not let it out.
            const bool list = !b.empty() && (b[0] == 'b' || b[0] == '<');
            const bool text = !b.empty() && (b[0] == '{' || b[0] == '[');
            if (drawing) files::unpack(b);
            else if (list) files::from_procreate(files::zip({{"Brush.archive", b}}), "fuzz");
            else if (text) files::parse_json({reinterpret_cast<const char*>(b.data()), b.size()});
            else files::open_brushes(b, "fuzz");  // brush files, and pictures
            fine++;
        } catch (const files::BadFile&) {}
    }
    std::printf("%zu files, %zu of them could be read\n", runs, fine);
}

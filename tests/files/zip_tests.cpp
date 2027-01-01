// ZIP files: that they come back as they were, and that no broken one does harm.
#include <doctest.h>

#include <random>

#include "files/zip.hpp"

using namespace files;

namespace {

Bytes text(const std::string& s) { return {s.begin(), s.end()}; }
std::vector<Part> some() {
    Bytes noise(5000);
    std::mt19937 random(3);
    for (uint8_t& b : noise) b = uint8_t(random());
    return {{"brushes.json", text(std::string(20000, 'x') + "end")}, {"pictures/ä.png", noise}, {"empty", {}}};
}

}  // namespace

TEST_CASE("what is put into a zip comes out again") {
    const auto parts = some();
    const Bytes packed = zip(parts);
    CHECK(is_zip(packed));
    CHECK(packed.size() < 6000);
    CHECK(packed == zip(parts));
    const Zip z(packed);
    CHECK(z.names() == std::vector<std::string>{"brushes.json", "pictures/ä.png", "empty"});
    for (const Part& p : parts) {
        CHECK(z.has(p.name));
        CHECK(z.size_of(p.name) == p.data.size());
        CHECK(z.read(p.name, 1 << 20) == p.data);
    }
    CHECK(!z.has("nothing"));
    CHECK_THROWS_AS(z.size_of("nothing"), BadFile);
    CHECK_THROWS_AS(z.read("nothing", 100), BadFile);
    CHECK_THROWS_AS(z.read("brushes.json", 20002), BadFile);
    CHECK(z.read("brushes.json", 20003).size() == 20003);
    CHECK(Zip(zip({})).names().empty());
}

TEST_CASE("a zip that was cut off or changed is refused, or gives what it had") {
    const auto parts = some();
    const Bytes whole = zip(parts);
    auto try_all = [&](const Bytes& bytes) {
        try {
            const Zip z(bytes);
            for (const std::string& name : z.names()) {
                try {
                    const size_t size = z.read(name, 1 << 20).size();
                    CHECK(size <= 1 << 20);
                    CHECK(size == z.size_of(name));
                } catch (const BadFile&) {}
            }
        } catch (const BadFile&) {}
    };
    for (size_t n = 0; n < whole.size(); n += n < 200 || n + 400 > whole.size() ? 1 : 97) try_all({whole.begin(), whole.begin() + long(n)});
    std::mt19937 random(5);
    for (int i = 0; i < 3000; i++) {
        Bytes bad = whole;
        for (int k = 0; k < 3; k++) {
            // Most of the bytes that mean something are at the end.
            const size_t at = i % 2 ? random() % bad.size() : bad.size() - 1 - random() % 300;
            bad[at] = uint8_t(random());
        }
        try_all(bad);
    }
}

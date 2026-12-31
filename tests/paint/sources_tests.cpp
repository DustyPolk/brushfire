// The tips and grains that come with the app.
#include <doctest.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <latch>
#include <map>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "paint/makers.hpp"
#include "paint/sources.hpp"

using namespace paint;

namespace {

std::vector<std::string> keys_of(std::span<const Source> sources) {
    std::vector<std::string> out;
    for (const Source& s : sources) out.push_back(s.key);
    return out;
}
std::vector<std::string> all_keys() {
    std::vector<std::string> out = keys_of(tip_sources());
    for (const std::string& key : keys_of(grain_sources())) out.push_back(key);
    return out;
}

// Is the picture light and shade on the paint, and not only where it is?
bool is_light(const std::string& key) {
    using namespace formulas;
    for (const std::span<const Maker> table : {metal_tips(), stone_tips(), nature_tips(), metal_grains(), stone_grains(), nature_grains()})
        for (const Maker& m : table) if (key == m.source.key) return true;
    return false;
}

int at(const Gray& g, int x, int y) { return g.pixels()[size_t(y) * size_t(g.w()) + size_t(x)]; }

// The box around all that is not black.
struct Box {
    int left, top, right, bottom;
};
Box box_of(const Gray& g) {
    Box b{g.w(), g.h(), 0, 0};
    for (int y = 0; y < g.h(); y++)
        for (int x = 0; x < g.w(); x++)
            if (at(g, x, y) > 0) b = {std::min(b.left, x), std::min(b.top, y), std::max(b.right, x + 1), std::max(b.bottom, y + 1)};
    return b;
}

std::string print_of(const Gray& g) {
    uint64_t h = 0xcbf29ce484222325;
    for (uint8_t v : g.pixels()) h = (h ^ v) * 0x100000001b3;
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << h;
    return out.str();
}

}  // namespace

// This one comes first, because only the first ones to ask have to wait for a picture.
TEST_CASE("threads that ask for a picture at the same time all get the same one") {
    constexpr int THREADS = 4;
    const std::vector<std::string> keys = all_keys();
    std::vector<std::vector<Picture>> got(THREADS);
    std::vector<std::vector<uint64_t>> prints(THREADS);
    std::latch start(THREADS);
    std::vector<std::thread> threads;
    for (size_t i = 0; i < THREADS; i++)
        threads.emplace_back([&, i] {
            start.arrive_and_wait();
            for (const std::string& key : keys) {
                got[i].push_back(source_of(key));
                prints[i].push_back(got[i].back() ? got[i].back()->print() : 0);
            }
        });
    for (std::thread& t : threads) t.join();
    for (size_t i = 0; i < keys.size(); i++) {
        CAPTURE(keys[i]);
        REQUIRE(got[0][i] != nullptr);
        for (const std::vector<Picture>& other : got) CHECK(other[i].get() == got[0][i].get());
        for (const std::vector<uint64_t>& other : prints) CHECK(other[i] == prints[0][i]);
        CHECK(source_of(keys[i]).get() == got[0][i].get());
    }
}

TEST_CASE("every tip and grain has a key for brushes and a name for people") {
    CHECK(tip_sources().size() >= 28);
    CHECK(grain_sources().size() >= 20);
    std::set<std::string> keys;
    for (const auto& [kind, sources] : {std::pair{"tip-", tip_sources()}, std::pair{"grain-", grain_sources()}}) {
        std::set<std::string> names;
        for (const Source& s : sources) {
            const std::string key = s.key, name = s.name;
            CAPTURE(key);
            CHECK(keys.insert(key).second);
            CHECK(names.insert(name).second);
            CHECK(key.starts_with(kind));
            CHECK(key.find_first_not_of("abcdefghijklmnopqrstuvwxyz-") == std::string::npos);
            REQUIRE(name.size() >= 4);
            CHECK(std::isupper(static_cast<unsigned char>(name[0])));
            CHECK(source_of(key)->name() == name);
        }
    }
}

TEST_CASE("there is no picture for a key that nothing has") {
    CHECK(source_of("") == nullptr);
    CHECK(source_of("tip-") == nullptr);
    CHECK(source_of("tip-chalks") == nullptr);
    CHECK(source_of("Chalk") == nullptr);
}

TEST_CASE("a tip is as big as its square allows, never cut off, and has its weight in the middle") {
    for (const std::string& key : keys_of(tip_sources())) {
        CAPTURE(key);
        const Gray& g = *source_of(key);
        REQUIRE(g.w() == g.h());
        CHECK(g.w() >= 512);
        const Box b = box_of(g);
        const int nearest = std::min({b.left, b.top, g.w() - b.right, g.h() - b.bottom});
        CHECK(nearest >= 1);
        // Things with light on them have a shadow beside them, and some go through the middle of a stroke at another place.
        CHECK(nearest <= (is_light(key) ? 24 : 4));
        if (is_light(key)) continue;
        double all = 0, across = 0, down = 0;
        for (int y = 0; y < g.h(); y++)
            for (int x = 0; x < g.w(); x++) {
                const double v = at(g, x, y);
                all += v;
                across += v * (x + 0.5);
                down += v * (y + 0.5);
            }
        CHECK(std::abs(across / all - g.w() / 2.0) < 0.5);
        CHECK(std::abs(down / all - g.h() / 2.0) < 0.5);
    }
}

TEST_CASE("flat tips stand upright, because a stroke goes to the right in the picture of a tip") {
    for (const std::string what : {"flat-nib", "oval-nib", "chisel", "charcoal", "pastel", "side-of-lead", "flat-bristles", "fan", "dry-brush",
                                   "palette-knife", "oval-bristles", "wash", "stencil"}) {
        const std::string key = "tip-" + what;
        CAPTURE(key);
        const Box b = box_of(*source_of(key));
        CHECK(b.bottom - b.top > 1.4 * (b.right - b.left));
    }
}

TEST_CASE("a grain goes from black to white, and half of it is paint") {
    for (const std::string& key : keys_of(grain_sources())) {
        if (key == "grain-wire-fence") continue;  // most of it is holes
        CAPTURE(key);
        const Gray& g = *source_of(key);
        double all = 0, squares = 0;
        int black = 0, white = 0;
        for (uint8_t v : g.pixels()) {
            all += v / 255.0;
            squares += v / 255.0 * (v / 255.0);
            black += v < 8;
            white += v > 247;
        }
        const double count = double(g.pixels().size()), mean = all / count, spread = std::sqrt(squares / count - mean * mean);
        CHECK(std::abs(mean - 0.5) < 0.01);
        // Light and shade may be quieter, and only a few places are as bright or as dark as can be.
        CHECK(spread > (is_light(key) ? 0.11 : 0.18));
        CHECK(spread < 0.4);
        CHECK(black > (is_light(key) ? 0.002 : 0.01) * count);
        CHECK(white > (is_light(key) ? 0.002 : 0.01) * count);
    }
}

TEST_CASE("a grain goes on over its sides without a seam") {
    for (const std::string& key : keys_of(grain_sources())) {
        CAPTURE(key);
        const Gray& g = *source_of(key);
        const int side = g.w();
        REQUIRE(g.h() == side);
        CHECK((side == 512 || side == 1024));  // so that it can be halved again and again
        // How much each row and each column differs from the next one. After the last one comes the first.
        std::vector<int> down(size_t(side), 0), across(size_t(side), 0);
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++) {
                down[size_t(y)] += std::abs(at(g, x, y) - at(g, x, (y + 1) % side));
                across[size_t(x)] += std::abs(at(g, x, y) - at(g, (x + 1) % side, y));
            }
        CHECK(down.back() <= 1.02 * *std::max_element(down.begin(), down.end() - 1));
        CHECK(across.back() <= 1.02 * *std::max_element(across.begin(), across.end() - 1));
    }
}

// Where somebody changes a picture on purpose, this shows its new print.
TEST_CASE("tips and grains never change, or brushes that name them would paint differently") {
    const std::map<std::string, std::string> prints = {
        {"tip-rough-nib", "9feec6a1a59153ca"},
        {"tip-dry-ink", "7b593cc0293da21c"},
        {"tip-flat-nib", "fc3a53151eb302f9"},
        {"tip-oval-nib", "441692febfcba331"},
        {"tip-chisel", "1cf794833e59d890"},
        {"tip-pencil", "e65fb9752e16e1f5"},
        {"tip-charcoal", "6499298910ba0878"},
        {"tip-chalk", "70d573ecac34d312"},
        {"tip-crayon", "3844705c74cfa992"},
        {"tip-pastel", "31d33d73dc1ddfd1"},
        {"tip-side-of-lead", "6ec3542cf3fee0f3"},
        {"tip-bristles", "222073a9683b8c68"},
        {"tip-flat-bristles", "76500caf1fa2c01e"},
        {"tip-fan", "7a35d6ffc6bb7d8a"},
        {"tip-dry-brush", "97d08cb2e93f85bf"},
        {"tip-palette-knife", "ee75d5e61dcb2ce9"},
        {"tip-gouache", "a26a7e884dcb8591"},
        {"tip-oval-bristles", "90b4e5d8848438ee"},
        {"tip-watercolor", "cc747a9196b5acdd"},
        {"tip-bloom", "a9d25e8c6078c9b4"},
        {"tip-wash", "08d33a9b02432299"},
        {"tip-fine-spray", "b4fa36e5d11cbd8f"},
        {"tip-coarse-spray", "0adc1323121b1db8"},
        {"tip-splatter", "642b3f566846e2ca"},
        {"tip-stencil", "177db133f8d79b3d"},
        {"tip-sponge", "1b4e9f6874502eb3"},
        {"tip-foliage", "67582c20a7de9cde"},
        {"tip-leaf", "d1eeb7d25bddc602"},
        {"tip-grass", "ef7ad9ddb5aa1900"},
        {"tip-twig", "baebe07afd956db0"},
        {"tip-cloud", "acd790b17a3d2f84"},
        {"tip-smoke", "c22c4a9eab023665"},
        {"tip-rock", "1c6a13d0cb7bf7bc"},
        {"tip-cracks", "b65b4e9c7b1f98d9"},
        {"tip-crack-line", "de2d0d449c81fd6d"},
        {"tip-sparkle", "347f56f67401f31d"},
        {"tip-glow", "4bdc5c8b1e650ef1"},
        {"tip-light-disc", "c42223db9f0c43b5"},
        {"tip-snow", "9d0ea0a6f3c127e6"},
        {"tip-hatching", "ead96ead15b97f34"},
        {"tip-cross-hatching", "afd4210bfb1c10f6"},
        {"tip-halftone", "9bae00f0d4226af5"},
        {"tip-square", "5505cc86ac669b15"},
        {"tip-stitches", "f64c8b190fa6b6ad"},
        {"tip-chain", "84ceb68ea03c421e"},
        {"tip-rivet", "2cdd4ef0730b8432"},
        {"tip-hose", "2a088542a7b16556"},
        {"tip-tube", "ba731679cd5c9cf1"},
        {"tip-short-piece", "0abd85803ae3f441"},
        {"tip-barbed-wire", "dc76478cad42eb01"},
        {"tip-boulder", "dcd16b02ed3d7a30"},
        {"tip-tall-grass", "d6fcde9e86fd057b"},
        {"tip-fallen-leaf", "5f1827a28e329759"},
        {"tip-wheat", "8a3535df52e8d7ab"},
        {"grain-fine-paper", "e37505e0e795ff6f"},
        {"grain-paper", "3b69779e504d0624"},
        {"grain-rough-paper", "bafb13e5a2e1b212"},
        {"grain-cold-press", "fd83ebc15cb18c4c"},
        {"grain-laid-paper", "99490164704cf700"},
        {"grain-sketch-paper", "ab40e92fa479886e"},
        {"grain-canvas", "abc16e9685bc0d29"},
        {"grain-linen", "9a0da4423afffce9"},
        {"grain-felt", "f8ab511ea0d46eac"},
        {"grain-concrete", "c42600822f3b716c"},
        {"grain-plaster", "949675d52e2478fe"},
        {"grain-wood", "72fcc399293134a4"},
        {"grain-knotty-wood", "9cc165753481fddd"},
        {"grain-cobblestones", "010c664b6b3970da"},
        {"grain-fine-noise", "2dff4005b9292cf5"},
        {"grain-coarse-noise", "15b156b45bffbc70"},
        {"grain-clouds", "1ccec684ae572aec"},
        {"grain-bristles", "e6a93ed04f6d9051"},
        {"grain-sponge", "f21a02b8d562538b"},
        {"grain-halftone", "8174fb58a6723325"},
        {"grain-lines", "35ef1fc9070f772a"},
        {"grain-crossed-lines", "6120585c1b5e46fc"},
        {"grain-speckles", "801ff206226c6c25"},
        {"grain-brushed-steel", "6a69192128a6c540"},
        {"grain-rust", "f3a80d8c81d3058c"},
        {"grain-hammered", "809697ccab824ce8"},
        {"grain-tread-plate", "d38ef7ac150ca721"},
        {"grain-scratched", "f4e8715a1249c211"},
        {"grain-foil", "9ea26810fd3ce6f4"},
        {"grain-corrugated", "90990f3137968251"},
        {"grain-riveted-plates", "4dfde9a52dd70d6f"},
        {"grain-wire-fence", "07766d9a1521e0f9"},
        {"grain-pipe", "da2f35708bafb3e0"},
        {"grain-cable", "a1a10ff6fbc5c6ba"},
        {"grain-shale", "3c06da0369d37787"},
        {"grain-cliff", "97bdb72c40d34311"},
        {"grain-gravel", "1663913315f11445"},
        {"grain-granite", "73f16f7a9f85dc6f"},
        {"grain-marble", "88e9d44c7fe081ed"},
        {"grain-cracked-earth", "6d44410394863b47"},
        {"grain-stone-wall", "fc2d225536b6443a"},
        {"grain-lawn", "b44d1520c5c0d301"},
        {"grain-bark", "6604a2bf02859288"},
        {"grain-moss", "2a8bfc6c57a680fe"},
        {"grain-sand", "6f0fb914b64217f6"},
        {"grain-soil", "89bcdea1bbbd96ab"},
        {"grain-straw", "cc44eba654a5c0e3"},
        {"grain-scratches", "8a95f9b73ded23ec"},
    };
    for (const std::string& key : all_keys()) {
        CAPTURE(key);
        const auto found = prints.find(key);
        CHECK(print_of(*source_of(key)) == (found == prints.end() ? "nothing" : found->second));
    }
}

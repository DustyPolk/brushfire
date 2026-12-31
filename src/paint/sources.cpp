#include "paint/sources.hpp"

#include <map>
#include <mutex>
#include <vector>

#include "paint/makers.hpp"

namespace paint {

namespace {

std::vector<Source> sources_of(std::span<const formulas::Maker> makers) {
    std::vector<Source> out;
    for (const formulas::Maker& m : makers) out.push_back(m.source);
    return out;
}

Picture made(const formulas::Maker& m) {
    const formulas::Field f = m.make();
    std::vector<uint8_t> pixels;
    pixels.reserve(f.at.size());
    for (float v : f.at) pixels.push_back(uint8_t(formulas::held(v) * 255 + 0.5f));
    return std::make_shared<const Gray>(f.side, f.side, std::move(pixels), m.source.name);
}

// A picture that is only made once, even if two threads ask for it at the same time.
struct Kept {
    const formulas::Maker* maker = nullptr;
    std::once_flag once;
    Picture picture;
};
std::map<std::string_view, Kept> kept_by_key() {
    std::map<std::string_view, Kept> out;
    for (const std::span<const formulas::Maker> makers : {formulas::tip_makers(), formulas::grain_makers()})
        for (const formulas::Maker& m : makers) out[m.source.key].maker = &m;
    return out;
}

}  // namespace

std::span<const Source> tip_sources() {
    static const std::vector<Source> all = sources_of(formulas::tip_makers());
    return all;
}
std::span<const Source> grain_sources() {
    static const std::vector<Source> all = sources_of(formulas::grain_makers());
    return all;
}

Picture source_of(std::string_view key) {
    static std::map<std::string_view, Kept> all = kept_by_key();
    const auto found = all.find(key);
    if (found == all.end()) return nullptr;
    Kept& kept = found->second;
    std::call_once(kept.once, [&] { kept.picture = made(*kept.maker); });
    return kept.picture;
}

}  // namespace paint

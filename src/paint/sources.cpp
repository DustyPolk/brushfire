#include "paint/sources.hpp"

#include <map>
#include <vector>

#include "paint/makers.hpp"

namespace paint {

namespace {

// In the order in which they are offered.
using Table = std::span<const formulas::Maker> (*)();
constexpr Table TIPS[] = {formulas::tip_makers, formulas::metal_tips, formulas::stone_tips, formulas::nature_tips};
constexpr Table GRAINS[] = {formulas::grain_makers, formulas::metal_grains, formulas::stone_grains, formulas::nature_grains};

std::vector<Source> sources_of(std::span<const Table> tables) {
    std::vector<Source> out;
    for (const Table table : tables)
        for (const formulas::Maker& m : table()) out.push_back(m.source);
    return out;
}

std::vector<uint8_t> pixels_of(const formulas::Field& f) {
    std::vector<uint8_t> out;
    out.reserve(f.at.size());
    for (float v : f.at) out.push_back(uint8_t(formulas::held(v) * 255 + 0.5f));
    return out;
}

std::map<std::string_view, Picture> all_pictures() {
    std::map<std::string_view, Picture> out;
    for (const std::span<const Table> tables : {std::span(TIPS), std::span(GRAINS)})
        for (const Table table : tables)
            for (const formulas::Maker& m : table())
                out[m.source.key] = std::make_shared<const Gray>(m.side, m.side, [make = m.make] { return pixels_of(make()); }, m.source.name);
    return out;
}

}  // namespace

std::span<const Source> tip_sources() {
    static const std::vector<Source> all = sources_of(TIPS);
    return all;
}
std::span<const Source> grain_sources() {
    static const std::vector<Source> all = sources_of(GRAINS);
    return all;
}

Picture source_of(std::string_view key) {
    static const std::map<std::string_view, Picture> all = all_pictures();
    const auto found = all.find(key);
    return found == all.end() ? nullptr : found->second;
}

}  // namespace paint

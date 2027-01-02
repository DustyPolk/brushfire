#include "paint/cover.hpp"

#include <cmath>

#include "paint/pixels.hpp"
#include "paint/sample.hpp"

namespace paint {

// These go through eight pixels at a time. The order of the terms counts: the pixels depend on it to the last bit.

int Blocks::count() const {
    int n = 0;
    for (int y = top_; y < end_; y++) n += std::popcount(row(y));
    return n;
}

Patch Blocks::box() const {
    if (none()) return NOTHING;
    uint32_t any = 0;
    for (int y = top_; y < end_; y++) any |= row(y);
    return {std::countr_zero(any) * WIDE, top_, (32 - std::countl_zero(any)) * WIDE, end_};
}

uint32_t different(const float* row, const float* other, int from, int to) {
    uint32_t out = 0;
    for (int x = from; x < to; x += Blocks::WIDE) out |= uint32_t(!is_zero(U8(load(row + x)) ^ U8(load(other + x)))) << (x / Blocks::WIDE);
    return out;
}

void Marks::save(const float* planes, int many, int at) {
    places.push_back(at);
    for (int i = 0; i < many; i++) were.insert(were.end(), planes + at + i * AREA, planes + at + i * AREA + Blocks::WIDE);
}

void Marks::take_back(float* planes) {
    const size_t each = places.empty() ? 0 : were.size() / places.size();
    const float* from = were.data();
    for (const int at : places)
        for (size_t i = 0; i < each; i += Blocks::WIDE, from += Blocks::WIDE)
            std::copy(from, from + Blocks::WIDE, planes + at + i / Blocks::WIDE * AREA);
    changed = {}, ahead = false;
}

namespace {

enum class Adds {
    Some,       // goes `v` of the way to the opacity, if that is up
    All,        // as well, but the flow is full, so some places go all of it
    Strongest,  // however many there are, only the strongest one counts
};

template <Adds how> inline void add(float* at, F8 v, F8 opacity) {
    const F8 c = load(at);
    if constexpr (how == Adds::Strongest) store(at, most(c, v));
    else if constexpr (how == Adds::All) store(at, most(c, v < 1.0f ? c + v * (opacity - c) : opacity));
    else store(at, most(c, c + v * (opacity - c)));
}

// The dab is a copy: the compiler has to know that nothing which is written here changes it.
template <Adds how> bool lay(float* amount, Patch on, const Dab dab, Disc done) {
    const Tip tip = dab.tip;
    const F8 opacity = all(dab.opacity);
    const float outer = tip.tiny ? tip.extent + 0.75f : tip.extent;
    const float most = how == Adds::Strongest ? dab.flow : dab.opacity;  // that it leaves
    const bool fills = how != Adds::Some && tip.core > Blocks::WIDE;     // or there are hardly any blocks with that much everywhere
    const F8 solid = part(all(dab.flow), dab.halvings);
    bool any = false;
    for (int y = on.y0; y < on.y1; y++) {
        const float uy = float(y) + 0.5f - dab.y;
        const float half = half_width(outer, uy);
        if (half < 0) continue;
        const int x0 = std::max(on.x0, int(std::max(std::floor(dab.x - half), 0.0f))) & ~7;
        const int x1 = std::min(on.x1, int(std::max(std::ceil(dab.x + half), 0.0f)));
        if (x0 >= x1) continue;
        any = true;
        uint32_t wanted = Blocks::between(x0, x1);
        if (done.radius > 0)
            if (const float past = half_width(done.radius, float(y) + 0.5f - done.y); past >= 0)
                wanted &= ~within_row(done.x - past, done.x + past);
        float* const row = amount + y * SIDE;
        if (fills) wanted = below(most, row, wanted);
        if (tip.tiny) {
            Blocks::each_run(wanted, [&](int from, int to) {
                for (int x = from; x < to; x += 8)
                    add<how>(row + x, part(mean(tip, (float(x) - dab.x) + MIDDLES, uy) * dab.flow, dab.halvings), opacity);
            });
            continue;
        }
        // Blocks within the core need no square root.
        const float core = half_width(tip.core, uy);
        const uint32_t inside = core < 0 ? 0 : wanted & within_row(dab.x - core, dab.x + core);
        Blocks::each_run(inside, [&](int from, int to) {
            for (int x = from; x < to; x += 8)
                add<how>(row + x, solid, opacity);
        });
        Blocks::each_run(wanted & ~inside, [&](int from, int to) {
            for (int x = from; x < to; x += 8) {
                const F8 ux = (float(x) - dab.x) + MIDDLES;
                add<how>(row + x, part(falloff(tip, root(ux * ux + uy * uy)) * dab.flow, dab.halvings), opacity);
            }
        });
    }
    return any;
}

}  // namespace

bool lay_dab(float* amount, Patch on, const Dab& dab, Disc done) {
    if (dab.light) return lay<Adds::Strongest>(amount, on, dab, done);
    return dab.flow < 1 ? lay<Adds::Some>(amount, on, dab, done) : lay<Adds::All>(amount, on, dab, done);
}

void blend(uint32_t* to, const Pixels& before, const float* amount, const Blocks& on, uint32_t paint, float opacity, bool keeps,
           Paper paper, const Noise* noise, const uint32_t* beside) {
    const float fixed = keeps ? 0.0f : 1.0f, scaled = keeps ? 1.0f / 255.0f : 0.0f;
    on.each_run([&](int y, int from, int to_x) { for (int x = from; x < to_x; x += 8) {
        const int at = y * SIDE + x;
        U8 old = before.empty() ? all(0u) : load(before.data() + at), out = all(0u);
        F8 k = load(amount + at);
        if (paper.grain) k = on_hills(k, load(paper.grain + at), paper.deep);
        k *= opacity;
        if (beside) k *= 1.0f - channel8(load(beside + at), 24) * (1.0f / 255.0f);
        F8 share = fixed + channel8(old, 24) * scaled;
        const F8 round = noise ? rough_half(noise->x + uint32_t(x), noise->y + uint32_t(y), noise->seed) : all(0.5f);
        for (int s = 0; s < 32; s += 8) {
            F8 c = channel8(old, s);
            out |= cut(c + (channel(paint, s) * share - c) * k + round) << s;
        }
        store(to + at, out);
    } });
}

}  // namespace paint

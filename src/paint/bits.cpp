#include "paint/bits.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace paint {

namespace {

// The lowest n bits, for n up to 64.
uint64_t lowest(size_t n) { return n >= 64 ? ~uint64_t(0) : (uint64_t(1) << n) - 1; }

// Adds the pixels to the left and to the right of all that are in a row.
void widen(std::span<uint64_t> row) {
    uint64_t left = 0;
    for (size_t i = 0; i < row.size(); i++) {
        const uint64_t w = row[i], right = i + 1 < row.size() ? row[i + 1] : 0;
        row[i] = w | w << 1 | w >> 1 | left >> 63 | right << 63;
        left = w;
    }
}

// All of `m` that a bit of `x` gets to by going left and right.
uint64_t along(uint64_t x, uint64_t m) {
    if (m == ~uint64_t(0)) return m;
    uint64_t up = x, down = x, way_up = m, way_down = m;
    for (int step = 1; step < 64; step <<= 1) {
        up |= way_up & up << step;
        way_up &= way_up << step;
        down |= way_down & down >> step;
        way_down &= way_down >> step;
    }
    return up | down;
}

}  // namespace

int half_width(int r, int dy) { return int(std::sqrt(double(r * r + r - dy * dy))); }

void Bits::set_run(size_t x0, size_t x1, size_t y) {
    while (x0 < x1) {
        const size_t bit = x0 & 63, n = std::min(64 - bit, x1 - x0);
        words[y * wide + (x0 >> 6)] |= lowest(n) << bit;
        x0 += n;
    }
}

Bits Bits::operator~() const {
    Bits out = *this;
    for (uint64_t& w : out.words) w = ~w;
    return out;
}

Bits& Bits::operator|=(const Bits& b) {
    for (size_t i = 0; i < words.size(); i++) words[i] |= b.words[i];
    return *this;
}

Bits& Bits::operator&=(const Bits& b) {
    for (size_t i = 0; i < words.size(); i++) words[i] &= b.words[i];
    return *this;
}

Bits Bits::without(const Bits& b) const {
    Bits out = *this;
    for (size_t i = 0; i < words.size(); i++) out.words[i] &= ~b.words[i];
    return out;
}

Bits Bits::grown(int r) const {
    if (r == 0) return *this;
    Bits out = blank(wide, high);
    std::vector<uint64_t> row(wide);
    for (size_t y = 0; y < high; y++) {
        const uint64_t* from = &words[y * wide];
        uint64_t some = 0;
        for (size_t i = 0; i < wide; i++) some |= row[i] = from[i];
        if (!some) continue;
        // From the ends of the spot to its middle, the row only gets wider.
        int by = 0;
        for (int dy = r; dy >= 0; dy--) {
            for (; by < half_width(r, dy); by++) widen(row);
            const size_t d = size_t(dy);
            if (y >= d) for (size_t i = 0, to = (y - d) * wide; i < wide; i++) out.words[to + i] |= row[i];
            if (d > 0 && y + d < high) for (size_t i = 0, to = (y + d) * wide; i < wide; i++) out.words[to + i] |= row[i];
        }
    }
    return out;
}

Bits Bits::flooded(const Bits& m) const {
    Bits out = *this & m;
    std::vector<size_t> next;  // words that got new bits
    for (size_t i = 0; i < out.words.size(); i++)
        if (out.words[i]) next.push_back(i);
    while (!next.empty()) {
        const size_t i = next.back(), col = i % wide;
        next.pop_back();
        const uint64_t x = out.words[i] = along(out.words[i], m.words[i]);
        auto hand_on = [&](size_t j, uint64_t leads) {
            const uint64_t fresh = leads & m.words[j] & ~out.words[j];
            if (!fresh) return;
            out.words[j] |= fresh;
            next.push_back(j);
        };
        if (i >= wide) hand_on(i - wide, x);
        if (i + wide < out.words.size()) hand_on(i + wide, x);
        if (col > 0) hand_on(i - 1, x << 63);
        if (col + 1 < wide) hand_on(i + 1, x >> 63);
    }
    return out;
}

std::array<bool, 4> Bits::sides(size_t n) const {
    std::array<bool, 4> out{};
    const uint64_t low = lowest(n), top = ~lowest(64 - n);
    for (size_t y = 0; y < high; y++) {
        const uint64_t* row = &words[y * wide];
        if (row[0] & low) out[0] = true;
        if (row[wide - 1] & top) out[2] = true;
        if (y >= n && y + n < high) continue;
        if (std::any_of(row, row + wide, [](uint64_t w) { return w != 0; })) out[y < n ? 1 : 3] = true;
    }
    return out;
}

}  // namespace paint

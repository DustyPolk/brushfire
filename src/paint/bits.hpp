// A yes or no for every pixel of a part of the canvas, 64 of them to a word, so that many are dealt with at once.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace paint {

// The rows go from the top down, and the lowest bit of a word is its leftmost pixel.
struct Bits {
    size_t wide = 0, high = 0;  // words in a row, and rows
    std::vector<uint64_t> words;

    static Bits blank(size_t wide, size_t high) { return {wide, high, std::vector<uint64_t>(wide * high)}; }

    bool has(size_t x, size_t y) const { return words[y * wide + (x >> 6)] >> (x & 63) & 1; }
    void set(size_t x, size_t y) { words[y * wide + (x >> 6)] |= uint64_t(1) << (x & 63); }
    void set_run(size_t x0, size_t x1, size_t y);  // from x0 up to but not including x1

    Bits operator~() const;
    Bits& operator|=(const Bits& b);
    Bits& operator&=(const Bits& b);
    friend Bits operator|(Bits a, const Bits& b) { return std::move(a |= b); }
    friend Bits operator&(Bits a, const Bits& b) { return std::move(a &= b); }
    Bits without(const Bits& b) const;

    // What a round spot of radius `r` covers when its middle goes over all that is in it.
    Bits grown(int r) const;
    // All that can be reached from it by going up, down, left and right within `m`.
    Bits flooded(const Bits& m) const;
    // Whether it comes closer than `n` pixels to the left, the upper, the right and the lower side. `n` is below 64.
    std::array<bool, 4> sides(size_t n) const;
};

// How far a round spot of radius `r` goes to the left and right, `dy` rows from its middle.
int half_width(int r, int dy);

}  // namespace paint

// Eight numbers at once, for the loops that go over pixels. Only the .cpp files of the engine use this.
//
// Each lane does exactly what one float does: `least`, `most` and `within` choose like std::min, std::max and `clamp`.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#ifdef __AVX__
#include <immintrin.h>
#endif

namespace paint {

using F8 = float __attribute__((vector_size(32)));
using U8 = uint32_t __attribute__((vector_size(32)));
using I8 = int32_t __attribute__((vector_size(32)));
using U64 = uint64_t __attribute__((vector_size(32)));  // as many bits, in fewer or more numbers
using U16 = uint16_t __attribute__((vector_size(32)));

constexpr F8 MIDDLES = {0.5f, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6.5f, 7.5f};  // of eight pixels in a row

inline F8 all(float x) { return F8{x, x, x, x, x, x, x, x}; }
inline U8 all(uint32_t x) { return U8{x, x, x, x, x, x, x, x}; }
inline I8 all(int32_t x) { return I8{x, x, x, x, x, x, x, x}; }
inline F8 load(const float* p) { F8 v; std::memcpy(&v, p, sizeof v); return v; }
inline U8 load(const uint32_t* p) { U8 v; std::memcpy(&v, p, sizeof v); return v; }
inline void store(float* p, F8 v) { std::memcpy(p, &v, sizeof v); }
inline void store(uint32_t* p, U8 v) { std::memcpy(p, &v, sizeof v); }

// The processor has one step for each of these that does just that, also with zeros and with what is no number. The compilers make
// three steps of some. `lo` must not be above `hi`.
inline F8 least(F8 a, F8 b) {
#ifdef __AVX__
    return F8(_mm256_min_ps(__m256(b), __m256(a)));
#else
    return b < a ? b : a;
#endif
}
inline F8 most(F8 a, F8 b) {
#ifdef __AVX__
    return F8(_mm256_max_ps(__m256(b), __m256(a)));
#else
    return a < b ? b : a;
#endif
}
inline F8 within(F8 x, F8 lo, F8 hi) { return most(least(x, hi), lo); }
inline I8 least(I8 a, I8 b) { return b < a ? b : a; }
inline I8 most(I8 a, I8 b) { return a < b ? b : a; }
inline F8 root(F8 x) {
#ifdef __AVX__
    return F8(_mm256_sqrt_ps(__m256(x)));
#else
    for (int i = 0; i < 8; i++) x[i] = std::sqrt(x[i]);
    return x;
#endif
}
inline bool is_zero(U8 x) {  // all of them
#ifdef __AVX__
    return _mm256_testz_si256(__m256i(x), __m256i(x)) != 0;
#else
    return (x[0] | x[1] | x[2] | x[3] | x[4] | x[5] | x[6] | x[7]) == 0;
#endif
}
inline bool is_zero(F8 x) { return is_zero(U8(x)); }
inline bool is_all(I8 yes) {  // what comparing two of them gives
#ifdef __AVX__
    return _mm256_movemask_ps(__m256(yes)) == 255;
#else
    return is_zero(U8(~yes));
#endif
}
inline bool any_above(F8 x, float than) {
    bool any = false;
    for (int i = 0; i < 8; i++) any |= x[i] > than;
    return any;
}

// One channel of eight pixels.
inline F8 channel8(U8 p, int shift) { return __builtin_convertvector(I8((p >> shift) & 255), F8); }
// The part before the point. Only for numbers from 0 to below 2^31.
inline U8 cut(F8 x) { return U8(__builtin_convertvector(x, I8)); }
inline U8 whole8(F8 r, F8 g, F8 b, F8 a) {
    const F8 half = all(0.5f);
    return cut(r + half) | cut(g + half) << 8 | cut(b + half) << 16 | cut(a + half) << 24;
}

// A half, give or take less than half by a pattern of noise. With this instead of a half, soft paint is rounded without
// bands, and an exact number stays as it is. For eight pixels in a row, by the place of the first one on the canvas.
inline F8 rough_half(uint32_t x, uint32_t y, uint32_t seed) {
    constexpr U8 ALONG = {0, 1, 2, 3, 4, 5, 6, 7};
    U8 h = (x + ALONG) * 0x9e3779b1u + y * 0x85ebca77u + seed * 0xc2b2ae3du;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return 0.5f + (__builtin_convertvector(I8(h >> 16), F8) * (0.98f / 65536.0f) - 0.49f);
}

}  // namespace paint

#include "paint/gray.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "paint/numbers.hpp"
#include "paint/point.hpp"

namespace paint {

namespace {

constexpr uint32_t FULL = 32767;

uint64_t print_of(int w, int h, const std::vector<uint8_t>& pixels) {
    uint64_t p = 0xcbf29ce484222325u;
    auto add = [&](uint64_t v) { p = (p ^ v) * 0x100000001b3u; };
    add(uint64_t(w));
    add(uint64_t(h));
    for (uint8_t v : pixels) add(v);
    return p;
}

// A level without its rim, which `texel(x, y)` fills.
template <class F> Copies::Level level(int w, int h, F texel) {
    Copies::Level l{w, h, w + 3, {}};  // a row can be read two texels at a time up to its end
    l.texels.assign(size_t(l.stride) * size_t(h + 2), 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) l.texels[size_t(y + 1) * size_t(l.stride) + size_t(x + 1)] = texel(x, y);
    return l;
}

Copies::Level half_of(const Copies::Level& big) {
    const uint16_t* const from = big.first();
    const int w = std::max(big.w / 2, 1), h = std::max(big.h / 2, 1);
    return level(w, h, [&](int x, int y) {
        // A side of one texel is as wide as it gets.
        const int x0 = std::min(2 * x, big.w - 1), x1 = std::min(2 * x + 1, big.w - 1), y0 = std::min(2 * y, big.h - 1), y1 = std::min(2 * y + 1, big.h - 1);
        const uint32_t sum = uint32_t(from[y0 * big.stride + x0]) + from[y0 * big.stride + x1] + from[y1 * big.stride + x0] + from[y1 * big.stride + x1];
        return uint16_t((sum + 2) / 4);
    });
}

// Puts the other side of the picture around a level, so that it goes on without a seam.
void wrap(Copies::Level& l) {
    auto at = [&](int x, int y) -> uint16_t& { return l.texels[size_t(y + 1) * size_t(l.stride) + size_t(x + 1)]; };
    for (int y = 0; y < l.h; y++) {
        at(-1, y) = at(l.w - 1, y);
        at(l.w, y) = at(0, y);
        at(l.w + 1, y) = at(1 % l.w, y);
    }
    for (int x = -1; x <= l.w + 1; x++) {
        at(x, -1) = at(x, l.h - 1);
        at(x, l.h) = at(x, 0);
    }
}

// For each place in a row, the square of how far it is to the nearest one of the places whose own squares are given: the
// lowest of all the parabolas that stand on them.
void nearest(std::vector<double>& squares) {
    const int n = int(squares.size());
    std::vector<int> on(size_t(n), 0);
    std::vector<double> from(size_t(n) + 1, 0);
    auto meet = [&](int a, int b) { return (squares[size_t(b)] + double(b) * b - squares[size_t(a)] - double(a) * a) / (2.0 * (b - a)); };
    int last = 0;
    from[0] = -1e18;
    for (int i = 1; i < n; i++) {
        while (last > 0 && meet(on[size_t(last)], i) <= from[size_t(last)]) last--;
        const double at = meet(on[size_t(last)], i);
        if (at <= from[size_t(last)]) on[size_t(last)] = i;
        else on[size_t(++last)] = i, from[size_t(last)] = at;
    }
    std::vector<double> out(size_t(n), 0);
    for (int i = 0, k = 0; i < n; i++) {
        while (k < last && from[size_t(k) + 1] < i) k++;
        const double d = i - on[size_t(k)];
        out[size_t(i)] = d * d + squares[size_t(on[size_t(k)])];
    }
    squares.swap(out);
}

int next_power(int n) {
    int out = 1;
    while (out < n) out *= 2;
    return out;
}

// Finds the `ends` of all copies of a tip.
void measure(Copies& of) {
    for (Copies::Level& l : of.levels) {
        const double size = double(of.levels.front().w) / l.w;
        l.ends.fill(-std::numeric_limits<double>::infinity());
        for (int y = 0; y < l.h; y++) {
            const uint16_t* const row = l.first() + y * l.stride;
            auto is_any = [](uint16_t t) { return t != 0; };
            const uint16_t *const from = std::find_if(row, row + l.w, is_any), *to = row + l.w;
            if (from == to) continue;
            while (to[-1] == 0) to--;
            // Whoever reads less than a texel from the middle of one sees something of it.
            for (size_t i = 0; i < l.ends.size(); i++) {
                const Point way = ALL_AROUND[i];
                const double x = double((way.x > 0 ? to - 1 : from) - row) + 0.5, room = std::abs(way.x) + std::abs(way.y);
                l.ends[i] = std::max(l.ends[i], (way.x * x + way.y * (y + 0.5) + room) * size);
            }
        }
    }
}
Copies tip_of(const Gray& g) {
    Copies out;
    // The square is 2^n texels wide where the picture is not much smaller, so that each half of it is exact.
    const int w = g.w(), h = g.h(), longer = std::max(w, h), side = next_power(longer), left = (side - w) / 2, top = (side - h) / 2;
    auto pixel = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0u : uint32_t(g.pixels()[size_t(y) * size_t(w) + size_t(x)]); };
    if (longer == side) {
        out.levels.push_back(level(side, side, [&](int x, int y) { return uint16_t((pixel(x - left, y - top) * FULL + 127) / 255); }));
    } else {
        // Others are stretched over the whole square, evenly between their pixels.
        const double step = double(longer) / side, dx = (longer - w) / 2.0, dy = (longer - h) / 2.0;
        out.levels.push_back(level(side, side, [&](int x, int y) {
            const double u = (x + 0.5) * step - 0.5 - dx, v = (y + 0.5) * step - 0.5 - dy;
            const int x0 = int(std::floor(u)), y0 = int(std::floor(v));
            const double a = u - x0, b = v - y0;
            const double sum = (pixel(x0, y0) * (1 - a) + pixel(x0 + 1, y0) * a) * (1 - b) + (pixel(x0, y0 + 1) * (1 - a) + pixel(x0 + 1, y0 + 1) * a) * b;
            return uint16_t(sum * FULL / 255 + 0.5);
        }));
    }
    while (out.levels.back().w > 1) out.levels.push_back(half_of(out.levels.back()));
    measure(out);
    return out;
}

Copies grain_of(const Gray& g) {
    Copies out;
    // Stretched to the next 2^n on each side. Its seams still meet, as the places beside the edge come from the other side.
    const int gw = g.w(), gh = g.h(), w = next_power(gw), h = next_power(gh);
    auto pixel = [&](int x, int y) { return uint32_t(g.pixels()[size_t((y + gh) % gh) * size_t(gw) + size_t((x + gw) % gw)]); };
    const double across = double(gw) / w, down = double(gh) / h;
    out.levels.push_back(level(w, h, [&](int x, int y) {
        const double u = (x + 0.5) * across - 0.5, v = (y + 0.5) * down - 0.5;
        const int x0 = int(std::floor(u)), y0 = int(std::floor(v));
        const double a = u - x0, b = v - y0;
        const double sum = (pixel(x0, y0) * (1 - a) + pixel(x0 + 1, y0) * a) * (1 - b) + (pixel(x0, y0 + 1) * (1 - a) + pixel(x0 + 1, y0 + 1) * a) * b;
        return uint16_t(sum * FULL / 255 + 0.5);
    }));
    while (out.levels.back().w > 1 || out.levels.back().h > 1) out.levels.push_back(half_of(out.levels.back()));
    for (Copies::Level& l : out.levels) wrap(l);
    return out;
}

Copies depth_of(const Copies& all) {
    constexpr int ENOUGH = 256;
    const auto from = std::find_if(all.levels.begin(), all.levels.end(), [](const Copies::Level& l) { return l.w <= ENOUGH; });
    const int side = from->w, wide = side + 2;  // with a place outside of it on every side
    const uint16_t* const texels = from->first();
    uint16_t strongest = 1;
    for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) strongest = std::max(strongest, texels[y * from->stride + x]);
    std::vector<double> squares, line;
    // Each place has a way of its own, which `own` gives the square of. Now it gets the shortest one, there itself or by going to
    // another place and on with the way of that. Says how long the longest is.
    auto shorten = [&](auto own) {
        squares.assign(size_t(wide) * size_t(wide), 0);
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++)
                squares[size_t(y + 1) * size_t(wide) + size_t(x + 1)] = own(double(texels[y * from->stride + x]) / strongest);
        for (int y = 0; y < wide; y++) {
            const auto row = squares.begin() + y * wide;
            line.assign(row, row + wide);
            nearest(line);
            std::copy(line.begin(), line.end(), row);
        }
        double most = 0;
        for (int x = 0; x < wide; x++) {
            for (int y = 0; y < wide; y++) line[size_t(y)] = squares[size_t(y) * size_t(wide) + size_t(x)];
            nearest(line);
            for (int y = 0; y < wide; y++) squares[size_t(y) * size_t(wide) + size_t(x)] = line[size_t(y)], most = std::max(most, line[size_t(y)]);
        }
        return most;
    };
    // The outline is where a quarter of the strongest paint is left. With the way from there to the deepest place it is known how far
    // full paint is from none, and weaker paint is as much nearer to it.
    const double far = shorten([](double much) { return much >= 0.25 ? 1e9 : 0; });
    const double most = std::max(shorten([&](double much) { return much * much * far; }), 1.0);
    Copies out;
    out.levels.push_back(level(side, side, [&](int x, int y) {
        return uint16_t(std::sqrt(squares[size_t(y + 1) * size_t(wide) + size_t(x + 1)] / most) * FULL + 0.5);
    }));
    while (out.levels.back().w > 1) out.levels.push_back(half_of(out.levels.back()));
    return out;
}

// The same picture with other numbers in it.
template <class F> Copies changed(const Copies& all, F f) {
    const Copies::Level& from = all.levels.front();
    Copies out;
    out.levels.push_back(level(from.w, from.h, [&](int x, int y) { return uint16_t(f(uint32_t(from.first()[y * from.stride + x]))); }));
    while (out.levels.back().w > 1) out.levels.push_back(half_of(out.levels.back()));
    measure(out);
    return out;
}

float reach_of(const Gray& g) {
    // The faint rim of a soft picture does not count.
    const int w = g.w(), h = g.h();
    const double mx = w / 2.0, my = h / 2.0, half = std::max(w, h) / 2.0;
    double most = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (g.pixels()[size_t(y) * size_t(w) + size_t(x)] >= 64) most = std::max(most, (x + 0.5 - mx) * (x + 0.5 - mx) + (y + 0.5 - my) * (y + 0.5 - my));
    return float(clamp(std::sqrt(most) / half, 0.05, 1.42));
}

}  // namespace

Gray::Gray(int w, int h, std::vector<uint8_t> pixels, std::string name)
    : Gray(w, h, [all = std::move(pixels)]() mutable { return std::move(all); }, std::move(name)) {}
Gray::Gray(int w, int h, std::function<std::vector<uint8_t>()> make, std::string name)
    : w_(clamp(w, 1, MOST)), h_(clamp(h, 1, MOST)), name_(std::move(name)), make_(std::move(make)) {}

const std::vector<uint8_t>& Gray::pixels() const {
    std::call_once(has_pixels_, [&] {
        pixels_ = make_();
        make_ = nullptr;
        pixels_.resize(size_t(w_) * size_t(h_));
        print_ = print_of(w_, h_, pixels_);
    });
    return pixels_;
}
uint64_t Gray::print() const { return pixels(), print_; }

const Copies& Gray::tip() const {
    std::call_once(has_tip_, [&] { tip_ = tip_of(*this); });
    return tip_;
}
const Copies& Gray::grain() const {
    std::call_once(has_grain_, [&] { grain_ = grain_of(*this); });
    return grain_;
}
const Copies& Gray::depth() const {
    std::call_once(has_depth_, [&] { depth_ = depth_of(tip()); });
    return depth_;
}
const Gray::Lit& Gray::lit() const {
    std::call_once(has_lit_, [&] {
        lit_.solid = changed(tip(), [](uint32_t p) { return std::min(4 * p, FULL); });
        lit_.light = changed(tip(), [](uint32_t p) { return 4 * p > FULL ? (4 * p - FULL + 1) / 3 : 0; });
    });
    return lit_;
}
float Gray::reach() const {
    std::call_once(has_reach_, [&] { reach_ = reach_of(*this); });
    return reach_;
}

}  // namespace paint

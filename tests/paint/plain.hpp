// What stamps and tiles come to by docs/brush-suite.md: one pixel at a time, in doubles, and without a thought for speed.
// `stamp_tests` and `finish_tests` hold the loops of the engine against it.
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <random>
#include <vector>

#include "paint/finish.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"

namespace plain {

using namespace paint;

struct Any {
    std::mt19937 bits{11};
    float real(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(bits); }
    int whole(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(bits); }
    bool one_in(int n) { return whole(1, n) == 1; }
    // From 0 to 1, and often one of the two.
    float part() { return one_in(4) ? 0.0f : one_in(4) ? 1.0f : real(0, 1); }
    std::vector<float> parts(int n = AREA) {
        std::vector<float> out(size_t(n), 0);
        for (float& v : out) v = part();
        return out;
    }
    // So many in a row from anywhere among more of them. To make them all up anew takes longer than to paint with them.
    template <class T> std::vector<T> some(const std::vector<T>& of, int n = AREA) {
        const auto first = of.begin() + whole(0, int(of.size()) - n);
        return {first, first + n};
    }
    Picture picture(int w, int h) {
        std::vector<uint8_t> out(size_t(w) * size_t(h), 0);
        for (uint8_t& v : out) v = uint8_t(part() * 255);
        return std::make_shared<const Gray>(w, h, std::move(out));
    }
};

// A picture made by a formula: `f` gets places from -1 to 1 and gives 0 to 1.
inline Picture picture(int side, const std::function<double(double, double)>& f) {
    std::vector<uint8_t> out;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) out.push_back(uint8_t(clamp(f((x + 0.5) * 2 / side - 1, (y + 0.5) * 2 / side - 1), 0.0, 1.0) * 255 + 0.5));
    return std::make_shared<const Gray>(side, side, std::move(out));
}

inline uint64_t hash_of(const auto& numbers) {
    uint64_t out = 0xcbf29ce484222325u;
    for (const auto n : numbers) {
        uint32_t bits;
        static_assert(sizeof n == sizeof bits);
        std::copy_n(reinterpret_cast<const char*>(&n), sizeof bits, reinterpret_cast<char*>(&bits));
        out = (out ^ bits) * 0x100000001b3u;
    }
    return out;
}

inline double part(double x) { return clamp(x, 0.0, 1.0); }

// A picture as the pixels of the canvas see it.
class Seen {
public:
    // `way` times `scale` leads from one place on the canvas to another in texels of the first copy. `middle` is the texel to start from.
    Seen(const Copies& of, bool repeats, const Turned& way, double scale, Point middle)
        : of_(of), repeats_(repeats), right_(times({double(way.xx), double(way.yx)}, scale)), down_(times({double(way.xy), double(way.yy)}, scale)),
          middle_(middle) {
        // In which direction does the picture go by the fastest?
        double most = 0, least = 1e300;
        for (int i = 0; i < 20000; i++) {
            const Point there{std::cos(std::numbers::pi * i / 20000), std::sin(std::numbers::pi * i / 20000)};
            const double far = length(texels(there));
            if (far > most) most = far, squeezed_ = there;
            least = std::min(least, far);
        }
        const double wide = std::abs(squeezed_.x) + std::abs(squeezed_.y);
        const int reads = most > 1.25 * least ? clamp(int(std::ceil(most * wide / least - 0.25)), 2, 8) : 1;
        // They cut the pixel into slices of the same width. Each one lies in the middle of its slice, and counts for as much as that is.
        constexpr int FINE = 300;
        std::vector<double> much(size_t(reads), 0), spot(size_t(reads), 0);
        for (int y = 0; y < FINE; y++) for (int x = 0; x < FINE; x++) {
            const double at = dot({(x + 0.5) / FINE - 0.5, (y + 0.5) / FINE - 0.5}, squeezed_);
            const size_t slice = size_t((at / wide + 0.5) * reads);
            much[slice] += 1.0 / (FINE * FINE), spot[slice] += at / (FINE * FINE);
        }
        double left = 1;  // of the width of the pixel, squared
        for (size_t i = 0; i < size_t(reads); i++) spot[i] /= much[i], left -= 12 * spot[i] * spot[i] * much[i];
        const double gap = std::sqrt(left);
        double tiny = 0;
        if (!repeats) {
            const double side = of.levels[0].w, longer = side / least, shorter = side / most;  // of the stamp, in pixels
            tiny = 1 - part((longer - 4) / 2);
            thin_ = std::min(shorter / (4 * gap * (1 - tiny) + tiny), 1.0), small_ = std::min(longer, 1.0);
            most *= thin_, least *= small_;
        }
        for (size_t i = 0; i < size_t(reads); i++) add(times(squeezed_, spot[i]), std::max(most * gap * 0.7, least), (1 - tiny) * much[i]);
        for (int i = 0; i < 8; i++) add({(i + 0.5) / 8 - 0.5, (3 * i % 8 + 0.5) / 8 - 0.5}, std::max(most / 4, least * 0.35), tiny / 8);
    }
    // What a pixel sees that lies so far from where the stamp does.
    double at(double dx, double dy) const {
        double sum = 0;
        for (const Read& read : reads_) {
            const Point d = plus({dx, dy}, read.spot);
            const Point there = plus(middle_, texels(plus(times(d, small_), times(squeezed_, dot(d, squeezed_) * (thin_ - small_)))));
            sum += read.much * between(of_.levels[read.level], there.x, there.y);
        }
        return sum * thin_ * small_;
    }

private:
    struct Read {
        Point spot;  // from the middle of the pixel
        size_t level;
        double much;
    };
    // From the smallest copy whose texels are not farther from each other than the places are. Shortly before the turn of the next one
    // comes, that gives a part.
    void add(Point spot, double apart, double much) {
        size_t level = 0;
        for (; apart >= 2 && level + 1 < of_.levels.size(); level++) apart /= 2;
        const double next = level + 1 < of_.levels.size() ? part((apart - 1.6) / 0.4) : 0;
        reads_.push_back({spot, level, much * (1 - next)});
        if (next > 0) reads_.push_back({spot, level + 1, much * next});
    }
    Point texels(Point way) const { return plus(times(right_, way.x), times(down_, way.y)); }
    // Evenly between the four texels around a place.
    double between(const Copies::Level& l, double u, double v) const {
        u = u * l.w / of_.levels[0].w - 0.5, v = v * l.h / of_.levels[0].h - 0.5;
        const double x = std::floor(u), y = std::floor(v), a = u - x, b = v - y;
        return (texel(l, x, y) * (1 - a) + texel(l, x + 1, y) * a) * (1 - b) + (texel(l, x, y + 1) * (1 - a) + texel(l, x + 1, y + 1) * a) * b;
    }
    double texel(const Copies::Level& l, double x, double y) const {
        if (repeats_) x -= std::floor(x / l.w) * l.w, y -= std::floor(y / l.h) * l.h;
        else if (x < 0 || y < 0 || x >= l.w || y >= l.h) return 0;
        return l.first()[int(y) * l.stride + int(x)] / 32767.0;
    }

    const Copies& of_;
    bool repeats_;
    Point right_, down_, middle_, squeezed_;
    double thin_ = 1, small_ = 1;  // how much smaller than on the canvas the picture is taken to be, in the squeezed direction and across it
    std::vector<Read> reads_;
};

inline double cut(Cut cut, double a, double m, double depth) {
    double r = m;
    switch (cut) {
        case Cut::Height: return part((a - depth * (1 - m)) / (1 - 0.9 * depth));
        case Cut::LinearHeight: {
            const double q = a * (1 + 11 * depth), n = 1 - depth * (1 - m);
            return part(q < 1 ? q * n : q - 1 + n);
        }
        case Cut::Multiply: r = a * m; break;
        case Cut::Darken: r = std::min(a, m); break;
        case Cut::ColorBurn: r = a == 1 ? 1 : m == 0 ? 0 : part(1 - (1 - a) / m); break;
        case Cut::LinearBurn: r = a + m - 1; break;
        case Cut::Subtract: r = a - m; break;
        case Cut::HardMix: r = part((a + m - 1) * 8); break;
        case Cut::Overlay: r = a < 0.5 ? 2 * a * m : 1 - 2 * (1 - a) * (1 - m); break;
        case Cut::ColorDodge: r = a == 0 ? 0 : m == 1 ? 1 : part(a / (1 - m)); break;
        case Cut::Lighten: r = std::max(a, m); break;
        case Cut::Screen: r = a + m - a * m; break;
        case Cut::Difference: r = std::abs(a - m); break;
        case Cut::Divide: r = a == 0 ? 0 : m == 0 ? 1 : part(a / m); break;
        case Cut::Normal: break;
    }
    if (cut >= Cut::Overlay) r *= std::min(8 * a, 1.0);
    return part(a + (r - a) * depth);
}

// Light and shade: a half leaves paint as it is, 1 makes it white and 0 black, `much` of the way.
inline double shade(double m, double much) { return (2 * part(m) - 1) * much; }
inline double shaded(double ink, double white, double shade) { return shade > 0 ? ink + (white - ink) * shade : ink * (1 + shade); }

// What a pixel has gathered of a stroke.
struct Gathered {
    double amount, color[4], rim;
};
// One more stamp on it, which is `t` strong here, grain and all, and `deep` inside.
inline void lay(Gathered& to, Glaze glaze, const Stamp& stamp, double t, double deep, double shade = 0) {
    const bool uniform = glaze == Glaze::Uniform || glaze == Glaze::UniformBlending;
    const double f = double(stamp.flow), o = double(stamp.opacity);
    t = std::min(t * double(stamp.gain), 1.0);
    double v = uniform ? t * f : t * f * o;
    if (glaze == Glaze::Light) to.amount = std::max(to.amount, v);
    else {
        v = 1 - std::pow(1 - v, std::pow(2.0, -stamp.halvings));
        if (glaze == Glaze::Heavy) v = 1 - (1 - v) * (1 - v);
        const double goal = uniform ? o : 1;
        if (to.amount < goal) to.amount += v * (goal - to.amount);
    }
    if (uniform) v *= o;
    for (int i = 0; i < 4; i++) to.color[i] = to.color[i] * (1 - v) + (i < 3 ? shaded(double(stamp.ink[i]), 255, shade) : 1) * v;
    to.rim = std::max(to.rim, deep);
}

// The tones, as the W3C writes them.
struct Color { double c[3]; };
inline double light(const Color& c) { return 0.3 * c.c[0] + 0.59 * c.c[1] + 0.11 * c.c[2]; }
inline double vivid(const Color& c) { return std::max({c.c[0], c.c[1], c.c[2]}) - std::min({c.c[0], c.c[1], c.c[2]}); }
inline Color with_light(Color c, double l) {
    const double d = l - light(c);
    for (double& v : c.c) v += d;
    const double least = std::min({c.c[0], c.c[1], c.c[2]}), most = std::max({c.c[0], c.c[1], c.c[2]});
    if (least < 0 && least < l) for (double& v : c.c) v = l + (v - l) * l / (l - least);
    if (most > 1 && most > l) for (double& v : c.c) v = l + (v - l) * (1 - l) / (most - l);
    return c;
}
inline Color as_vivid(Color c, double s) {
    double* order[3] = {&c.c[0], &c.c[1], &c.c[2]};
    std::sort(order, order + 3, [](const double* a, const double* b) { return *a < *b; });
    if (*order[2] > *order[0]) *order[1] = (*order[1] - *order[0]) * s / (*order[2] - *order[0]), *order[2] = s;
    else *order[1] = *order[2] = 0;
    *order[0] = 0;
    return c;
}
inline double mixed(Tone tone, double b, double s) {
    auto burn = [](double x, double y) { return x == 1 ? 1 : y == 0 ? 0 : 1 - std::min((1 - x) / y, 1.0); };
    auto dodge = [](double x, double y) { return x == 0 ? 0 : y == 1 ? 1 : std::min(x / (1 - y), 1.0); };
    auto screen = [](double x, double y) { return x + y - x * y; };
    auto hard = [&](double x, double y) { return y <= 0.5 ? x * 2 * y : screen(x, 2 * y - 1); };
    switch (tone) {
        case Tone::Multiply: return b * s;
        case Tone::Darken: return std::min(b, s);
        case Tone::ColorBurn: return burn(b, s);
        case Tone::LinearBurn: return part(b + s - 1);
        case Tone::Lighten: return std::max(b, s);
        case Tone::Screen: return screen(b, s);
        case Tone::ColorDodge: return dodge(b, s);
        case Tone::Add: return part(b + s);
        case Tone::Overlay: return hard(s, b);
        case Tone::SoftLight:
            if (s <= 0.5) return b - (1 - 2 * s) * b * (1 - b);
            return b + (2 * s - 1) * ((b <= 0.25 ? ((16 * b - 12) * b + 4) * b : std::sqrt(b)) - b);
        case Tone::HardLight: return hard(b, s);
        case Tone::VividLight: return s <= 0.5 ? burn(b, 2 * s) : dodge(b, 2 * s - 1);
        case Tone::LinearLight: return part(b + 2 * s - 1);
        case Tone::PinLight: return s <= 0.5 ? std::min(b, 2 * s) : std::max(b, 2 * s - 1);
        case Tone::HardMix: return b + s > 1 - 0.5 / 255 ? 1 : 0;
        case Tone::Difference: return std::abs(b - s);
        case Tone::Exclusion: return b + s - 2 * b * s;
        case Tone::Subtract: return part(b - s);
        case Tone::Divide: return b == 0 ? 0 : s == 0 ? 1 : part(b / s);
        default: return s;
    }
}
inline Color mixed(Tone tone, const Color& b, const Color& s) {
    switch (tone) {
        case Tone::DarkerColor: return light(s) < light(b) ? s : b;
        case Tone::LighterColor: return light(s) > light(b) ? s : b;
        case Tone::Hue: return with_light(as_vivid(s, vivid(b)), light(b));
        case Tone::Saturation: return with_light(as_vivid(b, vivid(s)), light(b));
        case Tone::Color: return with_light(s, light(b));
        case Tone::Luminosity: return with_light(b, light(s));
        default: return {{mixed(tone, b.c[0], s.c[0]), mixed(tone, b.c[1], s.c[1]), mixed(tone, b.c[2], s.c[2])}};
    }
}

// What a pixel of a tile becomes. `second`, `grain`, `paper` and `beside` are null if there are none.
inline uint32_t finish(uint32_t before, const Gathered& gathered, bool colors, const double* second, const double* grain, const double* paper,
                       const Finish& how, const double* beside) {
    double c = gathered.amount;
    const double e = gathered.rim, wet = double(how.wet), burnt = double(how.burnt), level = double(how.level);
    if (wet > 0) c *= smoothstep(0, 0.6 * wet, e);
    if (second) c = cut(how.second, c, *second, 1);
    if (grain) c = cut(how.cut, c, part(*grain * double(how.grain_gain) + double(how.grain_lift)), double(how.depth));
    if (paper) c = part((c * double(how.paper.deep) * 1.45 - (1 - *paper)) * 2.6) * (0.3 + 0.7 * c);
    if (level > 0) c = part((c - level) * std::max({double(how.sharp), 0.5 / level, 0.5 / (1 - level)}) + 0.5);
    c *= double(how.opacity);
    if (beside) c *= 1 - *beside;

    const bool rubs = !colors && how.paint == 0;
    double old[4], out[4];
    for (int i = 0; i < 4; i++) old[i] = double(channel(before, i * 8)) / 255, out[i] = old[i] * (1 - c);  // as far as the paint does not cover it
    if (!rubs) {
        Color ink{}, below{};
        for (int i = 0; i < 3; i++) {
            ink.c[i] = part((colors ? (gathered.color[3] > 0 ? gathered.color[i] / gathered.color[3] : 0) : double(channel(how.paint, i * 8))) / 255);
            below.c[i] = old[3] > 0 ? old[i] / old[3] : 0;
        }
        const double lit = grain ? shade(*grain * double(how.grain_gain) + double(how.grain_lift), double(how.light)) : 0;
        for (double& v : ink.c) v = shaded(v, 1, lit);
        if (burnt > 0) {
            const double k = burnt * (1 - smoothstep(0, 0.1 + 0.4 * burnt, e));
            const Color twice = mixed(how.burnt_tone, ink, ink);
            for (int i = 0; i < 3; i++) ink.c[i] = part(ink.c[i] + (twice.c[i] - ink.c[i]) * k);
        }
        const Color mix = mixed(how.tone, below, ink);
        for (int i = 0; i < 3; i++) out[i] += c * ((how.keeps ? 0 : (1 - old[3]) * ink.c[i]) + old[3] * mix.c[i]);
        out[3] = how.keeps ? old[3] : out[3] + c;
    }
    return whole(float(out[0] * 255), float(out[1] * 255), float(out[2] * 255), float(out[3] * 255));
}

}  // namespace plain

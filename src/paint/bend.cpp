#include "paint/bend.hpp"

#include <algorithm>
#include <cmath>

#include "paint/numbers.hpp"

namespace paint {

Bend::Bend(std::vector<Knot> knots) {
    auto part = [](float v) { return v > 0 ? std::min(v, 1.0f) : 0.0f; };  // also for what is no number
    for (Knot& k : knots) k = {part(k.x), part(k.y)};
    std::stable_sort(knots.begin(), knots.end(), [](Knot a, Knot b) { return a.x < b.x; });
    knots.erase(std::unique(knots.begin(), knots.end(), [](Knot a, Knot b) { return b.x - a.x < 1e-4f; }), knots.end());
    if (knots.size() > MOST) knots.resize(MOST);
    if (knots.size() < 2) return;
    knots_ = std::move(knots);
    straight_ = knots_ == std::vector<Knot>{{0, 0}, {1, 1}};
    // Fritsch and Carlson: a slope is the harmonic mean of the chords beside it, or 0 where the curve turns back. So it
    // never swings beyond its knots.
    const size_t n = knots_.size();
    std::vector<float> chords(n - 1);
    for (size_t i = 0; i + 1 < n; i++) chords[i] = (knots_[i + 1].y - knots_[i].y) / (knots_[i + 1].x - knots_[i].x);
    slopes_.assign(n, 0);
    slopes_.front() = chords.front();
    slopes_.back() = chords.back();
    for (size_t i = 1; i + 1 < n; i++) {
        const float a = chords[i - 1], b = chords[i];
        if (a * b <= 0) continue;
        const float left = knots_[i].x - knots_[i - 1].x, right = knots_[i + 1].x - knots_[i].x;
        const float w1 = 2 * right + left, w2 = right + 2 * left;
        slopes_[i] = (w1 + w2) / (w1 / a + w2 / b);
    }
}

float Bend::at(float x) const {
    if (straight_) return clamp(x, 0.0f, 1.0f);
    if (!(x > knots_.front().x)) return knots_.front().y;
    if (x >= knots_.back().x) return knots_.back().y;
    size_t i = 0;
    while (x >= knots_[i + 1].x) i++;
    const Knot a = knots_[i], b = knots_[i + 1];
    const float wide = b.x - a.x, t = (x - a.x) / wide, t2 = t * t, t3 = t2 * t;
    const float y = (2 * t3 - 3 * t2 + 1) * a.y + (t3 - 2 * t2 + t) * wide * slopes_[i] + (3 * t2 - 2 * t3) * b.y + (t3 - t2) * wide * slopes_[i + 1];
    return clamp(y, std::min(a.y, b.y), std::max(a.y, b.y));
}

}  // namespace paint

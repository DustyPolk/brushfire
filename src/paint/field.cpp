#include "paint/field.hpp"

#include <numeric>

#include "paint/numbers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }

// The mean of `wide` rows around each one.
void average_rows(const Field& from, Field& to, float wide) {
    const int side = from.side, whole = int((wide - 1) / 2);
    const float rest = (wide - 1) / 2 - float(whole), share = 1 / wide;
    auto row = [&](int y) { return from.row(from.inside(y)); };
    std::vector<float> all(size_t(side), 0);
    for (int i = -whole; i <= whole; i++)
        for (int x = 0; x < side; x++) all[size_t(x)] += row(i)[x];
    for (int y = 0; y < side; y++) {
        const float *const above = row(y - whole - 1), *const below = row(y + whole + 1), *const last = row(y - whole);
        float *const out = to.row(y), *const now = all.data();
        for (int x = 0; x < side; x++) {
            out[x] = (now[x] + rest * (above[x] + below[x])) * share;
            now[x] += below[x] - last[x];
        }
    }
}
void soften_down(Field& f, Field& spare, double pixels) {
    if (pixels <= 0) return;
    // Three times the mean of a few rows comes close to a bell curve.
    const float wide = float(std::sqrt(4 * pixels * pixels + 1));
    for (int i = 0; i < 3; i++) {
        average_rows(f, spare, wide);
        std::swap(f.at, spare.at);
    }
}

// Rows become columns.
void turn_over(const Field& from, Field& to) {
    constexpr int BLOCK = 16;
    const int side = from.side;
    for (int by = 0; by < side; by += BLOCK)
        for (int bx = 0; bx < side; bx += BLOCK)
            for (int y = by; y < std::min(by + BLOCK, side); y++)
                for (int x = bx; x < std::min(bx + BLOCK, side); x++) to.row(x)[y] = from.row(y)[x];
}

struct Slope {
    float x, y;
};
const std::vector<Slope>& slopes_all_around() {
    static const std::vector<Slope> all = [] {
        std::vector<Slope> out;
        for (int i = 0; i < 64; i++) {
            const Point way = heading((i + 0.5) / 64);
            out.push_back({float(way.x), float(way.y)});
        }
        return out;
    }();
    return all;
}

// Each corner of the cells has a slope of its own, and between the corners one goes over into the next.
Field hills(int side, int across, int down, uint32_t seed) {
    std::vector<Slope> slopes;
    for (int y = 0; y <= down; y++)
        for (int x = 0; x <= across; x++) {
            const float by_chance = chance(seed, uint32_t(x % across), Luck(uint32_t(y % down)));
            slopes.push_back(slopes_all_around()[size_t(by_chance * 64)]);
        }
    // Where the cells begin is by chance, so that those of two fields do not fall together.
    constexpr Luck START = Luck(1u << 30);
    const double left = double(chance(seed, 0, START)) * across, top = double(chance(seed, 1, START)) * down;
    struct Run {
        int cell, from, to;  // the places of a row that are in the same cell
    };
    std::vector<Run> runs;
    std::vector<float> parts, fades;
    for (int x = 0; x < side; x++) {
        const double at = (x + 0.5) * across / side + left;
        const int cell = int(at) % across;
        if (runs.empty() || runs.back().cell != cell) runs.push_back({cell, x, x});
        runs.back().to = x + 1;
        parts.push_back(float(at - int(at)));
        fades.push_back(fade(parts.back()));
    }
    Field out(side);
    for (int y = 0; y < side; y++) {
        const double at = (y + 0.5) * down / side + top;
        const float part = float(at - int(at)), down_there = fade(part);
        const Slope *const above = &slopes[size_t(int(at) % down) * size_t(across + 1)], *const below = above + across + 1;
        float* const row = out.row(y);
        for (const Run& r : runs) {
            const Slope a = above[r.cell], b = above[r.cell + 1], c = below[r.cell], d = below[r.cell + 1];
            const float ay = a.y * part, by = b.y * part, cy = c.y * (part - 1), dy = d.y * (part - 1);
            const float *const p = parts.data(), *const across_there = fades.data();
            for (int x = r.from; x < r.to; x++) {
                const float high = mixed(a.x * p[x] + ay, b.x * (p[x] - 1) + by, across_there[x]);
                const float low = mixed(c.x * p[x] + cy, d.x * (p[x] - 1) + dy, across_there[x]);
                row[x] = mixed(high, low, down_there);
            }
        }
    }
    return out;
}

}  // namespace

Field noise(int across, int down, int times, uint32_t seed, int side) {
    Field out(side);
    float high = 1;
    for (int i = 0; i < times; i++) {
        const Field finer = hills(side, across << i, down << i, seed + uint32_t(i) * 1013);
        for (size_t k = 0; k < out.at.size(); k++) out.at[k] += finer.at[k] * high;
        high /= 2;
    }
    balance(out);
    return out;
}

Field bumps(double across, double down, uint32_t seed) {
    Field out;
    for (int y = 0; y < WIDE; y++)
        for (int x = 0; x < WIDE; x++) out.row(y)[x] = sway(seed, uint32_t(x), Luck(uint32_t(y)));
    soften(out, across, down);
    balance(out);
    return out;
}

Field sum(std::initializer_list<Part> parts) {
    Field out(parts.begin()->field.side);
    for (const Part& p : parts)
        for (size_t i = 0; i < out.at.size(); i++) out.at[i] += p.field.at[i] * p.much;
    return out;
}

void soften(Field& f, double across, double down) {
    Field spare(f.side);
    soften_down(f, spare, down);
    turn_over(f, spare);
    soften_down(spare, f, across);
    turn_over(spare, f);
}

void balance(Field& f) {
    double all = 0, squares = 0;
    for (float v : f.at) {
        all += double(v);
        squares += double(v) * double(v);
    }
    const double count = double(f.at.size()), mean = all / count, spread = std::sqrt(std::max(squares / count - mean * mean, 1e-12));
    const float middle = float(mean), times = float(1 / spread);
    for (float& v : f.at) v = (v - middle) * times;
}

void even(Field& f) {
    constexpr int STEPS = 4096;
    const auto [low, high] = std::minmax_element(f.at.begin(), f.at.end());
    const float least = *low, times = float(STEPS) / std::max(*high - least, 1e-9f);
    std::vector<uint32_t> below(STEPS + 1, 0);  // how many numbers are below each step
    auto step_of = [&](float v) { return std::min(int((v - least) * times), STEPS - 1); };
    for (float v : f.at) below[size_t(step_of(v)) + 1]++;
    std::partial_sum(below.begin(), below.end(), below.begin());
    const float share = 1 / float(f.at.size());
    for (float& v : f.at) {
        const int step = step_of(v);
        const float part = held((v - least) * times - float(step));
        v = mixed(float(below[size_t(step)]), float(below[size_t(step) + 1]), part) * share;
    }
}

void settle(Field& f, float lost) {
    constexpr int STEPS = 1024;
    auto counts = [&](float least, float times) {
        std::vector<uint32_t> out(STEPS, 0);
        for (float v : f.at) out[size_t(clamp((v - least) * times, 0.0f, STEPS - 1.0f))]++;
        return out;
    };
    const auto [lowest, highest] = std::minmax_element(f.at.begin(), f.at.end());
    const float least = *lowest, times = float(STEPS) / std::max(*highest - least, 1e-9f);
    const std::vector<uint32_t> before = counts(least, times);
    const uint32_t many = uint32_t(lost * float(f.at.size()));
    int low = 0, high = STEPS - 1;
    for (uint32_t gone = 0; low < STEPS - 2 && (gone += before[size_t(low)]) <= many;) low++;
    for (uint32_t gone = 0; high > low + 1 && (gone += before[size_t(high)]) <= many;) high--;
    const float from = least + float(low) / times, wide = float(high - low + 1) / times;
    for (float& v : f.at) v = held((v - from) / wide);
    // A curve that keeps both ends lifts or lowers the rest, until the mean is where it should be.
    auto curved = [](float v, float bend) { return v / (bend * (1 - v) + 1); };
    const std::vector<uint32_t> after = counts(0, STEPS);
    float least_bend = -0.95f, most_bend = 20;
    for (int i = 0; i < 30; i++) {
        const float bend = (least_bend + most_bend) / 2;
        double all = 0;
        for (int k = 0; k < STEPS; k++) all += double(after[size_t(k)]) * double(curved((float(k) + 0.5f) / STEPS, bend));
        (all > double(f.at.size()) / 2 ? least_bend : most_bend) = bend;
    }
    for (float& v : f.at) v = curved(v, least_bend);
}

Field bent(const Field& f, const Field& dx, const Field& dy, float by) {
    Field out(f.side);
    size_t i = 0;
    for (int y = 0; y < f.side; y++)
        for (int x = 0; x < f.side; x++, i++) {
            const float u = float(x) + dx.at[i] * by, v = float(y) + dy.at[i] * by, left = std::floor(u), top = std::floor(v);
            const int x0 = f.inside(int(left)), x1 = f.inside(x0 + 1), y0 = f.inside(int(top)), y1 = f.inside(y0 + 1);
            const float *const high = f.row(y0), *const low = f.row(y1);
            out.at[i] = mixed(mixed(high[x0], high[x1], u - left), mixed(low[x0], low[x1], u - left), v - top);
        }
    return out;
}

void cut_out(Field& f, float wide) {
    const Field from = f;
    const int last = f.side - 1;
    for (int y = 0; y <= last; y++) {
        const float *const row = from.row(y), *const above = from.row(std::max(y - 1, 0)), *const below = from.row(std::min(y + 1, last));
        float* const out = f.row(y);
        for (int x = 0; x <= last; x++) {
            const float steep = far(row[std::min(x + 1, last)] - row[std::max(x - 1, 0)], below[x] - above[x]) / 2 + 1e-6f;
            out[x] = held(row[x] / (steep * wide) + 0.5f);
        }
    }
}

Field fitted(const Field& f) {
    constexpr double RIM = 3;  // pixels that stay empty on each side
    const int side = f.side;
    double all = 0, across = 0, down = 0;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            const double v = double(f.row(y)[x]);
            all += v;
            across += v * x;
            down += v * y;
        }
    if (!(all > 0)) return f;
    const double middle_x = across / all, middle_y = down / all;
    auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= side || y >= side ? 0.0f : f.row(y)[x]; };
    double reach = 1;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            const double away = std::max(std::abs(x - middle_x), std::abs(y - middle_y));
            // A speck of a single faint pixel does not count, and what is fainter than this is black in a picture.
            if (away > reach && (at(x, y) + at(x + 1, y) + at(x, y + 1) + at(x + 1, y + 1)) / 4 > 0.0019f) reach = away;
        }
    const double times = reach / (side / 2.0 - RIM), half = side / 2.0 - 0.5;
    Field out(side);
    for (int y = 0; y < side; y++) {
        const double v = middle_y + (y - half) * times;
        const int y0 = int(std::floor(v));
        for (int x = 0; x < side; x++) {
            const double u = middle_x + (x - half) * times;
            const int x0 = int(std::floor(u));
            const float part = float(u - x0), high = mixed(at(x0, y0), at(x0 + 1, y0), part), low = mixed(at(x0, y0 + 1), at(x0 + 1, y0 + 1), part);
            out.row(y)[x] = mixed(high, low, float(v - y0));
        }
    }
    return out;
}

Cells cells(int across, uint32_t seed) {
    Cells out{Field(WIDE, 1e9f), Field(WIDE, 1e9f), std::vector<uint32_t>(size_t(WIDE) * size_t(WIDE))};
    const float wide = float(WIDE) / float(across);
    // Each point is only looked at from its own cell and from those around it. Hardly ever a nearest one is further away.
    auto begin = [&](int cell) { return int(std::floor(float(cell - 1) * wide)); };
    auto end = [&](int cell) { return int(std::ceil(float(cell + 2) * wide)); };
    for (int cy = 0; cy < across; cy++)
        for (int cx = 0; cx < across; cx++) {
            const float px = float(cx) + chance(seed, uint32_t(cx), Luck(uint32_t(cy)));
            const float py = float(cy) + chance(seed + 77, uint32_t(cx), Luck(uint32_t(cy)));
            const uint32_t me = uint32_t(cy * across + cx);
            for (int y = begin(cy); y < end(cy); y++) {
                const int row = out.first.inside(y);
                const float dy = (float(y) + 0.5f) / wide - py;
                for (int x = begin(cx); x < end(cx);) {
                    // As far as the side, and then on from the other one.
                    const int start = out.first.inside(x), count = std::min(end(cx) - x, WIDE - start);
                    float *const first = out.first.row(row) + start, *const second = out.second.row(row) + start;
                    uint32_t* const which = out.which.data() + size_t(row) * WIDE + start;
                    for (int i = 0; i < count; i++) {
                        const float dx = (float(x + i) + 0.5f) / wide - px, away = dx * dx + dy * dy, was = first[i];
                        const bool nearer = away < was;
                        const float next = away < second[i] ? away : second[i];
                        second[i] = nearer ? was : next;
                        first[i] = nearer ? away : was;
                        which[i] = nearer ? me : which[i];
                    }
                    x += count;
                }
            }
        }
    for (float& v : out.first.at) v = std::sqrt(v);
    for (float& v : out.second.at) v = std::sqrt(v);
    return out;
}

Field holes(std::initializer_list<int> counts, float most, uint32_t seed) {
    Field out(WIDE, 1e9f);
    for (int count : counts) {
        const float cell = float(WIDE) / float(count);
        for (uint32_t i = 0; i < uint32_t(count * count); i++) {
            const float x = (float(i % uint32_t(count)) + chance(seed, i, Luck::Across)) * cell;
            const float y = (float(i / uint32_t(count)) + chance(seed, i, Luck::Along)) * cell;
            const float radius = (most * chance(seed, i, Luck::Size) - 0.02f) * cell;
            // The nearest one is at most as far away as the corners of a cell are from each other.
            around(out, {x, y}, cell * 1.42f, [&](float& v, float dx, float dy) { v = std::min(v, far(dx, dy) - radius); });
        }
        seed++;
    }
    return out;
}

void spot(Field& f, Point at, float radius, float strength, float soft) {
    around(f, at, radius + soft, [&](float& v, float dx, float dy) { v = std::max(v, held((radius - far(dx, dy)) / soft + 0.5f) * strength); });
}

void line(Field& f, const LineEnd& from, const LineEnd& to, float soft) {
    const Point way = minus(to.at, from.at);
    const double length = std::sqrt(dot(way, way));
    const float most = std::max(from.wide, to.wide) / 2;
    // In short pieces, so that not all places of a big square have to be looked at.
    const int pieces = std::max(int(length / 16), 1);
    const float step = 1 / float(pieces), wx = float(way.x / pieces), wy = float(way.y / pieces), share = 1 / std::max(wx * wx + wy * wy, 1e-9f);
    for (int i = 0; i < pieces; i++) {
        const Point middle = plus(from.at, times(way, (i + 0.5) / pieces));
        around(f, middle, length / pieces / 2 + double(most + soft), [&](float& v, float dx, float dy) {
            const float px = dx + wx / 2, py = dy + wy / 2, along = held((px * wx + py * wy) * share), t = (float(i) + along) * step;
            const float away = far(px - along * wx, py - along * wy), radius = mixed(from.wide, to.wide, t) / 2;
            v = std::max(v, held((radius - away) / soft + 0.5f) * mixed(from.strength, to.strength, t));
        });
    }
}

}  // namespace paint::formulas

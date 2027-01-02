#include "paint/wet.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "paint/numbers.hpp"
#include "paint/sample.hpp"

namespace paint {

namespace {

constexpr int LINES = 2 * LANES;  // along the way, side by side, on which the lanes look at the tip and at the canvas
constexpr int READS = 4;          // places of the canvas on each of them
constexpr int STEPS = 48;         // from the front of the tip to its back, or up to twice as many

// Above 0 only the strong parts of a tip and its grain are left. Below 0 the faint ones get strong as well.
inline F8 graded(F8 v, float grade) {
    if (grade > 0) return v + (v * v * (v * v) - v) * grade;
    if (grade < 0) return v + (root(root(v)) - v) * -grade;
    return v;
}

// Eight places in a list of numbers, each evenly between two of them: 2.5 is half of the third and half of the fourth. They go up or
// down in a row, and the list is `ROOM` longer than it says.
constexpr int ROOM = 8;
class Between {
public:
    Between(F8 x, int count) : at_(least(I8(cut(x)), all(count - 2))), part_(x - __builtin_convertvector(at_, F8)) {
        first_ = std::min(at_[0], at_[7]);
        near_ = std::max(at_[0], at_[7]) - first_ < 8;
    }
    F8 of(const float* from) const {
        const F8 a = look_up(from), b = look_up(from + 1);
        return a + (b - a) * part_;
    }

private:
    F8 look_up(const float* from) const {
#ifdef __AVX2__
        if (near_) return F8(_mm256_permutevar8x32_ps(__m256(load(from + first_)), __m256i(at_ - first_)));
#endif
        F8 out;
        for (int i = 0; i < 8; i++) out[i] = from[at_[i]];
        return out;
    }
    I8 at_;
    F8 part_;
    int first_;
    bool near_;
};

// How far a round tip goes from its middle, if so much of its shoulder counts. One of a single pixel has no shoulder.
float reach_of(const Tip& t, float part) { return std::max(t.core + part * t.shoulder, t.half); }

// The way on the canvas from the middle of a tip to the right end of what is on its picture, and to the lower one.
struct Sides { Point right, down; };
Sides sides_of(const Kit& kit, const Turned& t) {
    const double xx = double(t.xx), xy = double(t.xy), yx = double(t.yx), yy = double(t.yy), whole = xx * yy - xy * yx;
    return {times({yy, -yx}, double(kit.across) / whole), times({-xy, xx}, double(kit.down) / whole)};
}

// How strong a stamp is along each line, and how much of what each step meets there no stamp before it has touched.
struct Meeting {
    int rows = 0;
    double front = 0, step = 1;  // the way from the middle to the front of the first row, and from one row to the next
    alignas(32) float strong[2 * STEPS + 2][LINES], fresh[2 * STEPS + 2][LINES];
    alignas(32) float much[LINES] = {};  // of the paint on a line it comes to, 1 is all of it
};

void meet(Meeting& m, const Kit& kit, const Stamp& s, Point across, double half, bool first) {
    const Wet& wet = s.wet;
    const Sides sides = kit.tip ? sides_of(kit, s.tip) : Sides{};
    m.front = kit.tip ? std::abs(dot(sides.right, wet.along)) + std::abs(dot(sides.down, wet.along)) : double(s.round.extent);
    // The stamps before this one were on the same place some rows farther on. With a small gap several of them come to one row.
    const double rough = std::max(2 * m.front / STEPS, 0.5), gap = double(wet.gap);
    const int apart = first ? 2 * STEPS + 2 : std::max(int(std::ceil(gap / rough)), 1);
    const int many = first ? 1 : int(clamp(rough / gap, 1.0, 1.0e6));  // two places can be as close as rounding lets them
    m.step = first ? rough : gap * many / apart;
    m.rows = int(std::ceil(std::min(2 * m.front / m.step, 2.0 * STEPS + 2)));

    std::optional<Reader> picture;
    const double side = 2 * half / LINES;
    if (kit.tip) {
        auto turned = [&](float x, float y) {
            return Point{(double(x) * across.x + double(y) * across.y) * side, -(double(x) * wet.along.x + double(y) * wet.along.y) * m.step};
        };
        const Point u = turned(s.tip.xx, s.tip.xy), v = turned(s.tip.yx, s.tip.yy);
        const double texels = kit.tip->levels.front().w / 2.0;
        picture.emplace(*kit.tip, false, Turned{float(u.x), float(u.y), float(v.x), float(v.y)}, texels, Point{LINES / 2.0, m.front / m.step},
                        Point{texels, texels});
    }
    alignas(32) float left[2 * STEPS + 2][LINES];  // of the canvas as it was
    for (int y = 0; y < m.rows; y++) {
        const float ahead = float(m.front - (y + 0.5) * m.step);
        if (picture) picture->read(y, 0, LINES, m.strong[y]);
        for (int x = 0; x < LINES; x += 8) {
            const F8 aside = (float(x) + MIDDLES) * float(side) - float(half);
            const F8 tip = picture ? load(m.strong[y] + x) : falloff(s.round, root(aside * aside + ahead * ahead));
            const F8 v = graded(least(tip * s.gain, all(1.0f)), wet.grade), was = y >= apart ? load(left[y - apart] + x) : all(1.0f);
            F8 rest = was, spared = 1.0f - v;
            for (int n = many; n > 0; n /= 2, spared *= spared) if (n % 2 == 1) rest *= spared;
            store(m.strong[y] + x, v), store(m.fresh[y] + x, was - rest), store(left[y] + x, rest);
            store(m.much + x, load(m.much + x) + (was - rest) * (1.0f / float(first ? 1 : apart)));
        }
    }
    for (float& much : m.much) much = std::min(much, 1.0f);
}

// What the canvas is like where a line comes to it, and where the tip begins and ends on it.
struct Met { Rgba color{}; float front = 0, end = 0; };
Met met(const Meeting& m, int line, const Stamp& s, Point side, const Canvas& canvas) {
    Met out;
    float all_of_it = 0, strongest = 0;
    for (int y = 0; y < m.rows; y++) all_of_it += m.fresh[y][line], strongest = std::max(strongest, m.strong[y][line]);
    int first = 0, last = m.rows - 1;
    while (first < last && m.strong[first][line] < strongest / 2) first++;
    while (last > first && m.strong[last][line] < strongest / 2) last--;
    out.front = float(m.front - first * m.step), out.end = float(m.front - (last + 1) * m.step);
    if (all_of_it <= 0) return out;
    int y = 0;
    float before = 0;
    for (int i = 0; i < READS; i++) {
        const float goal = all_of_it * (float(i) + 0.5f) / READS;
        while (y < m.rows - 1 && before + m.fresh[y][line] < goal) before += m.fresh[y++][line];
        const float here = m.fresh[y][line];
        const double way = m.front - (y + (here > 0 ? double((goal - before) / here) : 0.5)) * m.step;
        const Rgba seen = canvas(plus({s.x, s.y}, plus(side, times(s.wet.along, way))));
        for (size_t c = 0; c < 4; c++) out.color[c] += seen[c] / READS;
    }
    return out;
}

// Changes what the brush carries for what it meets.
void swap(Load& load, Ink& ink, const Kit& kit, const Stamp& s, double half, bool first, const Canvas& canvas) {
    Meeting m;
    meet(m, kit, s, load.across, half, first);
    Rgba seen[LANES] = {};
    // A lane that the tip covers only in part has less paint in it, but that changes as fast as any. So the line that meets the most counts.
    float much[LANES] = {}, together[LANES] = {};
    for (int i = 0; i < LINES; i++) {
        const int lane = i * LANES / LINES;
        const Met here = met(m, i, s, times(load.across, ((i + 0.5) * 2 / LINES - 1) * half), canvas);
        for (size_t c = 0; c < 4; c++) seen[lane][c] += here.color[c] * m.much[i];
        together[lane] += m.much[i], much[lane] = std::max(much[lane], m.much[i]);
        ink.front[lane] += here.front * LANES / LINES, ink.end[lane] += here.end * LANES / LINES;
    }
    for (int i = 0; i < LANES; i++) if (much[i] > 0) for (float& c : seen[i]) c /= together[i];
    // Where there is nothing of the tip, as between two hairs, a lane is like the one next to it.
    auto like = [&](int i, int next) {
        if (much[i] <= 0) much[i] = much[next], seen[i] = seen[next], ink.front[i] = ink.front[next], ink.end[i] = ink.end[next];
    };
    for (int i = 1; i < LANES; i++) like(i, i - 1);
    for (int i = LANES - 2; i >= 0; i--) like(i, i + 1);

    for (int i = 0; i < LANES; i++) {
        const float has = load.carried.of[3][i], meets = seen[i][3];
        const float part = first ? 1 : s.wet.swaps * much[i];
        // What it lacks it takes up faster, and gives nothing for that. Otherwise the lanes that got less of the first color would lose it
        // sooner, too, and a brush that is set down at the border of some paint would leave a streak.
        const float more = !first && meets > has ? (s.wet.fills * much[i] - part) * (1 - has / meets) : 0;
        for (int c = 0; c < 4; c++) {
            float& v = load.carried.of[c][i];
            v += (seen[i][size_t(c)] - v) * part + seen[i][size_t(c)] * more;
            // It would never get to 0, but to numbers so small that they take the processor many times as long.
            if (v < 1.0e-20f) v = 0;
        }
    }
}

// How much of a pixel a stamp can cover. Uniform goes toward the opacity. The other one goes toward the whole, and is weaker by the opacity.
float goal_of(const Kit& kit, const Stamp& s) { return kit.glaze == Glaze::UniformBlending ? clamp(s.opacity, 0.0f, 1.0f) : 1; }

// Takes eight pixels so much of the way to a color. The stroke covers no more of them than `goal`. Where it covers more already
// it still changes them, but by less.
inline void mix(const Planes& to, int at, const F8 (&color)[4], F8 much, float goal) {
    // All of it is read first. The planes lie so that a processor takes a number it writes to one of them for one it reads from the next.
    const F8 was = load(to.amount + at);
    F8 old[4];
    for (int c = 0; c < 4; c++) old[c] = load(to.color + at + c * AREA);
    if (!to.touch(at, !is_zero(much))) return;
    const F8 up_to = goal < 1 ? most(was, all(goal)) : all(1.0f), share = goal < 1 ? goal / up_to : all(1.0f);
    store(to.amount + at, was + (up_to - was) * much);
    for (int c = 0; c < 4; c++) store(to.color + at + c * AREA, old[c] + (color[c] * goal - old[c] * share) * much);
}

}  // namespace

Ink take_up(Load& load, const Kit& kit, const Stamp& stamp, const Canvas& canvas) {
    const Wet& wet = stamp.wet;
    const bool first = !load.down;
    // When the hand goes back, each lane keeps to its side of the canvas.
    Point across{-wet.along.y, wet.along.x};
    if (!first && dot(across, load.across) < 0) across = times(across, -1);
    load.across = across, load.down = true;
    double half = double(reach_of(stamp.round, 1.7f));
    if (kit.tip) {
        const Sides sides = sides_of(kit, stamp.tip);
        half = length({dot(sides.right, across), dot(sides.down, across)});
    }

    Ink ink;
    ink.across = times(across, LANES / 2 / half);
    if (first || wet.gap > 0) swap(load, ink, kit, stamp, half, first, canvas);
    float most_change = 0, paint = 0;
    for (int i = 0; i < LANES; i++) {
        const float at = float(i) * (Wet::KNOTS - 1) / (LANES - 1), carries = load.carried.of[3][i];
        const int knot = std::min(int(at), Wet::KNOTS - 2);
        const float t = at - float(knot), fresh = lerp(wet.fresh[knot], wet.fresh[knot + 1], t * t * (3 - 2 * t));
        paint += fresh / LANES;
        for (int c = 0; c < 4; c++) {
            const float own = c < 3 ? stamp.ink[c] : 1, carried = load.carried.of[c][i];
            const float stained = own + (carried - own * carries) * wet.stains, laid = carried + (stained - carried) * fresh;
            most_change = std::max(most_change, std::abs(laid - load.laid.of[c][i]) * (c < 3 ? 1 : 255));
            load.laid.of[c][i] = laid;
            // As long as the brush has not moved, there is only paint in it, and the water leaves the canvas as it is.
            ink.row.of[c][i] = wet.moved ? laid : stained;
        }
    }
    if (!wet.moved) ink.strong = paint;
    // Nobody sees the outline of a stamp whose colors differ from the last ones by less than a level.
    if (!first && wet.seam > 0) ink.seam = wet.seam, ink.builds = wet.builds, ink.turns = wet.builds ? 1 : std::min(most_change / 2, 1.0f);
    return ink;
}

bool lay_ink(const Planes& to, Patch on, const Kit& kit, const Stamp& stamp, const Ink& ink, double ox, double oy) {
    const float goal = goal_of(kit, stamp), flow = (goal < 1 ? stamp.flow : stamp.flow * stamp.opacity) * ink.strong;
    if (!(flow > 0 && goal > 0)) return false;
    const float dx = float(ox - stamp.x), dy = float(oy + 0.5 - stamp.y);
    const Point way = ink.seam > 0 ? times(stamp.wet.along, 1 / double(ink.seam)) : Point{};
    return Strength(on, kit, stamp, ox, oy, to.rim != nullptr).each([&](int at, F8 much, F8 deep) {
        const F8 x = (dx + float(at & (SIDE - 1))) + MIDDLES;
        const float y = dy + float(at / SIDE);
        const Between lane(within(x * float(ink.across.x) + (y * float(ink.across.y) + (LANES - 1) / 2.0f), all(0.0f), all(LANES - 1.0f)), LANES);
        F8 v = part(graded(much, stamp.wet.grade) * flow, stamp.halvings);
        if (ink.turns > 0) {
            const F8 along = x * float(way.x) + y * float(way.y), end = lane.of(ink.end) * (1 / ink.seam);
            v *= 1.0f - within(1.0f + end - along, all(0.0f), all(1.0f)) * ink.turns;
            if (ink.builds) v *= within(lane.of(ink.front) * (1 / ink.seam) - along, all(0.0f), all(1.0f));
        }
        F8 color[4];
        for (int c = 0; c < 4; c++) color[c] = lane.of(ink.row.of[c]);
        mix(to, at, color, v, goal);
        if (!to.rim) return;
        const F8 was = load(to.rim + at), now = most(was, deep);
        if (to.touch(at, !is_zero(U8(now) ^ U8(was)))) store(to.rim + at, now);
    });
}

// The mean of each square, and then each with a share of those around it.
Afar from_afar(const Stamp& s, const Canvas& canvas) {
    Afar out;
    out.size = double(s.wet.blur) / 2;
    out.many = int(std::ceil(2 * double(s.extent) / out.size)) + 6;
    out.corner = minus({s.x, s.y}, times({1, 1}, out.size * out.many / 2));
    out.squares.assign(size_t(4 * out.many * out.many), 0);
    const int reads = out.size < 2 ? 1 : 2;  // of each square, on its diagonal
    float* to = out.squares.data();
    for (int y = 0; y < out.many; y++) for (int x = 0; x < out.many; x++, to += 4) for (int i = 0; i < reads; i++) {
        const double in = (i + 0.5) / reads;
        const Rgba seen = canvas(plus(out.corner, times({x + in, y + in}, out.size)));
        for (size_t c = 0; c < 4; c++) to[c] += seen[c] / float(reads);
    }
    for (const int next : {4, 4 * out.many}) {
        const std::vector<float> was = out.squares;
        for (int at = 2 * next; at < int(was.size()) - 2 * next; at++) {
            const float* const v = was.data() + at;
            out.squares[size_t(at)] = (v[-2 * next] + v[2 * next] + 4 * (v[-next] + v[next]) + 6 * v[0]) / 16;
        }
    }
    return out;
}

// Softly rounded, as far as the tip goes and a little beyond.
bool blur(const Planes& to, Patch on, const Kit& kit, const Stamp& s, const Afar& afar, double ox, double oy) {
    Turned lies = s.tip;
    if (!kit.tip) lies.xx = lies.yy = 1 / reach_of(s.round, 1.2f);
    for (const auto& [side, part] : {std::pair{&lies.xx, kit.across}, std::pair{&lies.yx, kit.down}}) {
        const float k = 1 / (part + s.wet.blur * std::sqrt(side[0] * side[0] + side[1] * side[1]));
        side[0] *= k, side[1] *= k;
    }
    const float goal = goal_of(kit, s), last = float(afar.many - 1), step = float(1 / afar.size), middle = float(s.x - ox);
    const int stride = afar.many + ROOM;
    std::vector<float> row(size_t(4 * stride));
    bool any = false;
    for (int y = on.y0; y < on.y1; y++) {
        const float dy = float(oy + y + 0.5 - s.y), wide = half_width(s.extent, dy);
        const int from = std::max(int(middle - wide), on.x0), end = std::min(int(middle + wide) + 1, on.x1);
        if (from >= end) continue;
        const float v = clamp(float((oy + y + 0.5 - afar.corner.y) / afar.size - 0.5), 0.0f, last);
        const int above = std::min(int(v), afar.many - 2);
        const float* const squares = afar.squares.data() + 4 * above * afar.many;
        for (int x = 0; x < afar.many; x++) for (int c = 0; c < 4; c++) {
            const float here = squares[4 * x + c], below = squares[4 * (x + afar.many) + c];
            row[size_t(c * stride + x)] = here + (below - here) * (v - float(above));
        }
        for (int x = from & ~7; x < end; x += 8) {
            const F8 dx = (float(x) - middle) + MIDDLES, u = dx * lies.xx + dy * lies.xy, w = dx * lies.yx + dy * lies.yy;
            const F8 inside = within((1.0f - (u * u + w * w)) * 2.5f, all(0.0f), all(1.0f));
            if (is_zero(inside)) continue;
            const Between place(within((dx + float(s.x - afar.corner.x)) * step - 0.5f, all(0.0f), all(last)), afar.many);
            F8 color[4];
            for (int c = 0; c < 4; c++) color[c] = place.of(row.data() + c * stride);
            mix(to, y * SIDE + x, color, inside * inside * (3.0f - 2.0f * inside) * s.wet.blurs, goal);
            any = true;
        }
    }
    return any;
}

}  // namespace paint

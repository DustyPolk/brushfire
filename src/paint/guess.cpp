// Finds out which shape a line that was drawn by hand is meant to be.
//
// The line is looked at by places that are evenly spread along it. Where it turns sharply there is a corner. If all is
// straight between the corners, it is a line, a rectangle or the like. If not, it may be an ellipse. Whatever is left
// becomes a smooth curve with as few bends as will do.
#include <algorithm>
#include <array>
#include <span>

#include "paint/numbers.hpp"
#include "paint/shape.hpp"

namespace paint {

namespace {

using Path = std::vector<Point>;
using Part = std::span<const Point>;

constexpr size_t PLACES = 200;
// How many places before and after one tell whether there is a corner, and how far the line has to turn there.
constexpr size_t NEAR = 10;
constexpr double CORNER = 0.85;
constexpr size_t MOST_CORNERS = 8;

// How far a hand may be off, as parts of the length.
constexpr double GAP = 0.12;         // between the ends of a closed shape
constexpr double SMALL_GAP = 0.04;   // the same for a smooth loop, which nothing else tells from an open curve
constexpr double LINE_OFF = 0.04;    // how far a line strays from being straight
constexpr double SIDE_OFF = 0.07;    // and a side of a shape
constexpr double BACK = 0.1;         // how far a line goes back on its way
constexpr double CURVE_OFF = 0.015;  // how far a smooth curve may be from the drawn one
constexpr double ROUND_OFF = 0.09;   // how far an ellipse strays, as a part of its radius
constexpr double CIRCLE = 0.8;       // how even its half axes have to be to make it a circle
// Angles: how far the corners of a rectangle are from right ones, and what still counts as upright.
constexpr double RIGHT_OFF = 0.3;
constexpr double TILT = 0.14;
constexpr double QUARTER = std::numbers::pi / 2;

constexpr double THIN = 0.5;
constexpr size_t PIECES[] = {1, 2, 3, 4, 5, 6, 8, 11, 15, 20, 26};  // a curve may have, from the smoothest one on

double far(Point a, Point b) { return length(minus(a, b)); }

double length_of(Part path) {
    double sum = 0;
    for (size_t i = 1; i < path.size(); i++) sum += far(path[i], path[i - 1]);
    return sum;
}

// Places along a path, all as far apart, from its first one to its last.
Path evenly(Part path, size_t n) {
    const double whole = length_of(path);
    Path out;
    out.reserve(n);
    size_t i = 1;
    double gone = 0;  // how long the path is before the place i - 1
    for (size_t k = 0; k < n; k++) {
        const double goal = whole * double(k) / double(n - 1);
        while (i + 1 < path.size() && gone + far(path[i], path[i - 1]) < goal) {
            gone += far(path[i], path[i - 1]);
            i++;
        }
        const double piece = far(path[i], path[i - 1]);
        const double t = piece > 0 ? clamp((goal - gone) / piece, 0.0, 1.0) : 0;
        out.push_back(plus(path[i - 1], times(minus(path[i], path[i - 1]), t)));
    }
    out.front() = path.front();
    out.back() = path.back();
    return out;
}

// The two places near the ends that are closest together. A closed shape often goes on a bit beyond where it began.
struct Ends { size_t from, to; double gap; };
Ends nearest_ends(const Path& all) {
    const size_t n = all.size();
    Ends best{0, n - 1, far(all[0], all[n - 1])};
    for (size_t i = 0; i < n / 6; i++)
        for (size_t j = n - n / 6; j < n; j++) {
            const double d = far(all[i], all[j]);
            if (d < best.gap) best = {i, j, d};
        }
    return best;
}

// How far the places are at most from the line through the first and the last one.
double strays(Part places) {
    const Point way = minus(places.back(), places.front());
    const double whole = std::max(length(way), 1e-9);
    double most = 0;
    for (Point p : places) most = std::max(most, std::abs(cross(way, minus(p, places.front()))) / whole);
    return most;
}

// How far the line goes back at most, on its way from the first place to the last one.
double turns_back(Part places) {
    const Point way = minus(places.back(), places.front());
    const double whole = std::max(length(way), 1e-9);
    double best = 0, most = 0;
    for (Point p : places) {
        const double gone = dot(minus(p, places.front()), way) / whole;
        best = std::max(best, gone);
        most = std::max(most, best - gone);
    }
    return most;
}

double turn_between(Point before, Point after) { return std::abs(std::atan2(cross(before, after), dot(before, after))); }

// Where the line has corners. A closed one goes on at its first place after its last.
std::vector<size_t> corners_of(Part all, bool closed) {
    const size_t n = all.size();
    std::vector<double> turns(n);
    for (size_t i = 0; i < n; i++) {
        if (!closed && (i < NEAR || i + NEAR >= n)) continue;
        turns[i] = turn_between(minus(all[i], all[(i + n - NEAR) % n]), minus(all[(i + NEAR) % n], all[i]));
    }
    std::vector<size_t> out;
    for (size_t i = 0; i < n; i++) {
        if (turns[i] < CORNER) continue;
        bool sharpest = true;
        for (size_t d = 1; d <= NEAR; d++)
            if (turns[(i + n - d) % n] >= turns[i] || turns[(i + d) % n] > turns[i]) sharpest = false;
        if (sharpest) out.push_back(i);
    }
    return out;
}

Part side_of(const Path& all, const std::vector<size_t>& marks, size_t i) {
    return Part(all).subspan(marks[i], marks[i + 1] - marks[i] + 1);
}

// Whether the line is straight from each of these places to the next.
bool are_straight(const Path& all, const std::vector<size_t>& marks) {
    for (size_t i = 0; i + 1 < marks.size(); i++) {
        Part side = side_of(all, marks, i);
        if (strays(side) > SIDE_OFF * far(side.front(), side.back())) return false;
    }
    return true;
}

// A closed line that begins at a corner, and where on it the corners are. The last one is the first one again. No
// marks if there are no corners.
struct Ring { Path all; std::vector<size_t> marks; };
Ring from_corner(const Path& ring) {
    const size_t n = ring.size() - 1;
    const auto found = corners_of(Part(ring).first(n), true);
    if (found.empty()) return {ring, {}};
    Ring out;
    for (size_t i : found) out.marks.push_back(i - found[0]);
    out.marks.push_back(n);
    for (size_t i = 0; i <= n; i++) out.all.push_back(ring[(i + found[0]) % n]);
    return out;
}

// The middle of some places, and the angle of the line along which they are spread the most.
struct Spread { Point mid; double turn; };
Spread spread(Part places) {
    const double part = 1.0 / double(places.size());
    Point mid;
    for (Point p : places) mid = plus(mid, times(p, part));
    double xx = 0, xy = 0, yy = 0;
    for (Point p : places) {
        const Point d = minus(p, mid);
        xx += d.x * d.x;
        xy += d.x * d.y;
        yy += d.y * d.y;
    }
    return {mid, 0.5 * std::atan2(2 * xy, xx - yy)};
}

// The corners at these places. The hand rounds them, so they are where the sides would meet.
Path sharpened(const Path& all, const std::vector<size_t>& marks, bool closed) {
    std::vector<Spread> sides;
    for (size_t i = 0; i + 1 < marks.size(); i++) {
        // Without the parts near the corners.
        Part side = side_of(all, marks, i);
        const size_t skip = (marks[i + 1] - marks[i]) / 6;
        sides.push_back(spread(side.subspan(skip, side.size() - 2 * skip)));
    }
    const size_t n = sides.size();
    Path out;
    for (size_t i = 0; i < (closed ? n : n + 1); i++) {
        const Point drawn = all[marks[i]];
        if (!closed && (i == 0 || i == n)) {
            out.push_back(drawn);
            continue;
        }
        const Spread &a = sides[(i + n - 1) % n], &b = sides[i];
        const Point u = rotate({1, 0}, a.turn), v = rotate({1, 0}, b.turn);
        const double across = cross(u, v);
        const Point meet = std::abs(across) < 0.2 ? drawn : plus(a.mid, times(u, cross(minus(b.mid, a.mid), v) / across));
        const double near = std::min(far(a.mid, drawn), far(b.mid, drawn)) * 0.5;
        out.push_back(far(meet, drawn) <= near ? meet : drawn);
    }
    return out;
}

// The same pose, turned as little as it can be, and not at all if it is almost upright.
Pose upright(Pose p) {
    const double quarters = std::round(p.turn / QUARTER);
    double turn = p.turn - quarters * QUARTER;
    if (std::abs(turn) < TILT) turn = 0;
    const bool lies = std::fmod(std::abs(quarters), 2.0) == 1;
    return {p.mid, lies ? p.h : p.w, lies ? p.w : p.h, turn};
}

// The rectangle with about these corners. None if they are not about right.
std::optional<Pose> rectangle_of(const Path& c) {
    if (c.size() != 4) return {};
    for (size_t i = 0; i < 4; i++) {
        const double turn = turn_between(minus(c[(i + 1) % 4], c[i]), minus(c[(i + 2) % 4], c[(i + 1) % 4]));
        if (std::abs(turn - QUARTER) > RIGHT_OFF) return {};
    }
    // Both sides of each pair, one after the other.
    const Point wide = minus(plus(minus(c[1], c[0]), c[2]), c[3]);
    const Point high = minus(plus(minus(c[2], c[1]), c[3]), c[0]);
    const double turn = angle(plus(wide, rotate(high, -std::copysign(QUARTER, cross(wide, high)))));
    const Point mid = times(plus(plus(plus(c[0], c[1]), c[2]), c[3]), 0.25);
    return upright({mid, length(wide) / 4, length(high) / 4, turn});
}

// The ellipse that comes closest to a closed line, and how far that strays from it as a part of its radius.
struct Round { Pose pose; double off; };
Round ellipse_of(const Path& ring) {
    const Part places = Part(ring).first(ring.size() - 1);
    const auto [mid, turn] = spread(places);
    // How much of the squares of both axes makes 1 for every place, as well as it can be.
    double uu = 0, uv = 0, vv = 0, u1 = 0, v1 = 0, most_u = 0, most_v = 0;
    for (Point p : places) {
        const Point d = rotate(minus(p, mid), -turn);
        const double u = d.x * d.x, v = d.y * d.y;
        uu += u * u;
        uv += u * v;
        vv += v * v;
        u1 += u;
        v1 += v;
        most_u = std::max(most_u, u);
        most_v = std::max(most_v, v);
    }
    const double n = double(places.size());
    const double all = uu * vv - uv * uv;
    const double a = all > 0 ? (u1 * vv - v1 * uv) / all : 0, b = all > 0 ? (v1 * uu - u1 * uv) / all : 0;
    // A line goes all the way to the ends of an ellipse that it is. One that goes straight out and back fits the middle of
    // one that may be of any length, so an ellipse over twice as long as the line reaches is none.
    if (!(a * most_u > 0.25 && b * most_v > 0.25)) {
        return {upright({mid, std::max(std::sqrt(2 * u1 / n), THIN), std::max(std::sqrt(2 * v1 / n), THIN), turn}), 1};
    }
    double off = 0;
    for (Point p : places) {
        const Point d = rotate(minus(p, mid), -turn);
        off += std::abs(std::sqrt(d.x * d.x * a + d.y * d.y * b) - 1) / n;
    }
    return {upright({mid, 1 / std::sqrt(a), 1 / std::sqrt(b), turn}), off};
}

// The rectangle, the ellipse or the like that a closed line is meant to be. None if it is something else.
std::optional<Shape> closed_shape(const Path& ring) {
    const auto [all, marks] = from_corner(ring);
    if (marks.size() >= 4 && marks.size() <= MOST_CORNERS + 1 && are_straight(all, marks)) {
        Path corners = sharpened(all, marks, true);
        if (auto pose = rectangle_of(corners)) return Shape{Formed{Form::Rectangle, *pose}};
        return Shape{Straight{std::move(corners), true}};
    }
    auto [pose, off] = ellipse_of(ring);
    if (off > ROUND_OFF) return {};
    if (std::min(pose.w, pose.h) >= std::max(pose.w, pose.h) * CIRCLE) {
        const double r = (pose.w + pose.h) / 2;
        pose = {pose.mid, r, r};
    }
    return Shape{Formed{Form::Ellipse, pose}};
}

// Smooth curves

using Shares = std::array<double, 4>;

// How much each of the four places that pull a piece of a spline counts, some part of the way along the piece.
Shares shares(double t) {
    const double u = 1 - t;
    return {u * u * u / 6, (3 * t * t * t - 6 * t * t + 4) / 6, (3 * u * u * u - 6 * u * u + 4) / 6, t * t * t / 6};
}
// The same for which way it goes there, and how fast.
Shares speeds(double t) {
    const double u = 1 - t;
    return {-u * u / 2, (3 * t * t - 4 * t) / 2, (4 * u - 3 * u * u) / 2, t * t / 2};
}
Point mixed_by(const Path& pulls, size_t piece, const Shares& by) {
    Point out;
    for (size_t k = 0; k < 4; k++) out = plus(out, times(pulls[(piece + k) % pulls.size()], by[k]));
    return out;
}

// Finds what makes `b` when it is multiplied by the rows of the table `a`, which is as wide as it is high.
Path solved(std::vector<double> a, Path b) {
    const size_t n = b.size();
    // Where no place is near, anything would do.
    for (size_t i = 0; i < n; i++) a[i * n + i] += 1e-9;
    for (size_t i = 0; i < n; i++)
        for (size_t row = i + 1; row < n; row++) {
            const double k = a[row * n + i] / a[i * n + i];
            if (k == 0) continue;
            for (size_t col = i; col < n; col++) a[row * n + col] -= a[i * n + col] * k;
            b[row] = minus(b[row], times(b[i], k));
        }
    for (size_t i = n; i-- > 0;) {
        for (size_t col = i + 1; col < n; col++) b[i] = minus(b[i], times(b[col], a[i * n + col]));
        b[i] = times(b[i], 1 / a[i * n + i]);
    }
    return b;
}

// The spline of `n` pieces that comes closest to all places, by what pulls it, and how far it strays from them. It has
// no kinks, and neither does the way it bends.
struct Spline { Path pulls; double strays; };
Spline spline(Part places, size_t n, bool round) {
    const size_t count = places.size(), k = round ? n : n + 3;
    const double end = double(n), steps = double(round ? count : count - 1);
    // Which part of the curve belongs to each place. That is not known before there is a curve, so it gets better with
    // every round.
    std::vector<double> at;
    for (size_t i = 0; i < count; i++) at.push_back(double(i) / steps * end);
    auto is_end = [&](size_t i) { return !round && (i == 0 || i == count - 1); };
    auto piece_at = [&](size_t i) { return std::min(size_t(at[i]), n - 1); };
    Spline out{{}, 0};
    for (int turn = 0; turn < 8; turn++) {
        std::vector<double> table(k * k);
        Path goal(k);
        for (size_t i = 0; i < count; i++) {
            const size_t piece = piece_at(i);
            const Shares by = shares(at[i] - double(piece));
            const double much = is_end(i) ? 10'000 : 1;  // the ends stay where the hand put them
            for (size_t p = 0; p < 4; p++) {
                const size_t row = (piece + p) % k;
                goal[row] = plus(goal[row], times(places[i], by[p] * much));
                for (size_t q = 0; q < 4; q++) table[row * k + (piece + q) % k] += by[p] * by[q] * much;
            }
        }
        out = {solved(std::move(table), std::move(goal)), 0};
        for (size_t i = 0; i < count; i++) {
            const size_t piece = piece_at(i);
            const double t = at[i] - double(piece);
            const Point off = minus(places[i], mixed_by(out.pulls, piece, shares(t)));
            out.strays = std::max(out.strays, length(off));
            if (is_end(i)) continue;
            const Point way = mixed_by(out.pulls, piece, speeds(t));
            double next = at[i] + clamp(dot(off, way) / std::max(dot(way, way), 1e-9), -0.3, 0.3);
            if (round) next = next < 0 ? next + end : next >= end ? next - end : next;
            at[i] = clamp(next, 0.0, end);
        }
    }
    return out;
}

// The spline as pieces that each begin where the last one ended.
Path pieces_of(const Path& pulls, size_t n) {
    const double third = 1.0 / 3.0;
    Path out = {mixed_by(pulls, 0, shares(0))};
    for (size_t i = 0; i < n; i++) {
        const Point b = pulls[(i + 1) % pulls.size()], c = pulls[(i + 2) % pulls.size()];
        out.push_back(plus(times(b, 2 * third), times(c, third)));
        out.push_back(plus(times(b, third), times(c, 2 * third)));
        out.push_back(mixed_by(pulls, i, shares(1)));
    }
    return out;
}

// The curve with the fewest pieces that comes close enough to all places. A `round` one ends where it begins.
Path smooth(Part places, bool round, double off) {
    Path out;
    for (size_t n : PIECES) {
        // Fewer pieces than there are pulls on each cannot go around.
        if (round && n < 4) continue;
        const Spline s = spline(places, n, round);
        out = pieces_of(s.pulls, n);
        if (s.strays <= off) break;
    }
    if (round) out.back() = out.front();
    else {
        out.front() = places.front();
        out.back() = places.back();
    }
    return out;
}

// A curve along a line that has corners at these places, and is smooth between them.
Path curve_through(const Path& all, const std::vector<size_t>& marks, double whole) {
    Path out = {all[0]};
    for (size_t i = 0; i + 1 < marks.size(); i++) {
        const Path side = smooth(evenly(side_of(all, marks, i), PLACES / 2), false, whole * CURVE_OFF);
        out.insert(out.end(), side.begin() + 1, side.end());
    }
    return out;
}

// The same for a closed line.
Path loop_through(const Path& ring, double whole) {
    const auto [all, marks] = from_corner(ring);
    if (marks.empty()) return smooth(Part(ring).first(ring.size() - 1), true, whole * CURVE_OFF);
    return curve_through(all, marks, whole);
}

}  // namespace

Pose pose_around(const Path& ring) { return ellipse_of(evenly(ring, PLACES + 1)).pose; }

std::optional<Shape> Shape::meant(const Path& path, double pixel) {
    const double whole = length_of(path);
    if (path.size() < 2 || whole < 12 * pixel) return {};
    const Path all = evenly(path, PLACES);
    const auto [from, to, gap] = nearest_ends(all);
    if (gap <= GAP * whole) {
        Path ring(all.begin() + std::ptrdiff_t(from), all.begin() + std::ptrdiff_t(to) + 1);
        ring.push_back(all[from]);
        ring = evenly(ring, PLACES + 1);  // the last place is the first one again
        if (auto shape = closed_shape(ring)) return shape;
        if (gap <= SMALL_GAP * whole) return Shape{Curve{loop_through(ring, whole)}};
    }
    const Point first = all.front(), last = all.back();
    const double apart = far(first, last);
    if (strays(all) <= std::max(apart * LINE_OFF, 1.5 * pixel) && turns_back(all) <= apart * BACK) return line(first, last, false);
    std::vector<size_t> marks = {0};
    for (size_t i : corners_of(all, false)) marks.push_back(i);
    marks.push_back(PLACES - 1);
    if (marks.size() > 2 && marks.size() <= MOST_CORNERS + 2 && are_straight(all, marks))
        return Shape{Straight{sharpened(all, marks, false), false}};
    return Shape{Curve{curve_through(all, marks, whole)}};
}

}  // namespace paint

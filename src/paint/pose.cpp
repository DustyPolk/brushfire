#include "paint/pose.hpp"

#include <algorithm>

#include "paint/numbers.hpp"

namespace paint {

constexpr double ROOM = 56;   // units that a side needs for a handle in its middle
constexpr double APART = 26;  // units from the box to the handle that turns it

std::array<Point, 4> Pose::corners() const { return {at(-w, -h), at(w, -h), at(w, h), at(-w, h)}; }

Area Pose::bounds() const {
    auto c = corners();
    double x0 = c[0].x, x1 = x0, y0 = c[0].y, y1 = y0;
    for (Point q : c) {
        x0 = std::min(x0, q.x);
        x1 = std::max(x1, q.x);
        y0 = std::min(y0, q.y);
        y1 = std::max(y1, q.y);
    }
    return {whole_number<int64_t>(std::floor(x0)), whole_number<int64_t>(std::floor(y0)),
            whole_number<int64_t>(std::ceil(x1)), whole_number<int64_t>(std::ceil(y1))};
}

bool Pose::holds(Point q) const {
    Point local = rotate(minus(q, mid), -turn);
    return std::abs(local.x) <= w && std::abs(local.y) <= h;
}

std::vector<Handle> Pose::grips(double unit, double by) const {
    Pose around = wider(by);
    std::vector<Handle> out;
    for (double y : {-1.0, 0.0, 1.0})
        for (double x : {-1.0, 0.0, 1.0}) {
            if (x == 0 && y == 0) continue;
            if ((x == 0 && w * 2 < ROOM * unit) || (y == 0 && h * 2 < ROOM * unit)) continue;
            out.push_back({{GripKind::Edge, 0, x, y}, around.at(x * around.w, y * around.h)});
        }
    out.push_back({{GripKind::Turn}, around.at(0, -around.h - APART * unit)});
    return out;
}

// port: pose
Pose Pose::pulled(Grip g, Point from, Point to, bool alter, Sides sides) const {
    Pose out = *this;
    if (g.kind == GripKind::Edge) {
        Point way = rotate(minus(to, from), -turn);
        double nw = w + g.x * way.x / 2, nh = h + g.y * way.y / 2;
        double least_w = std::min(4.0, w), least_h = std::min(4.0, h);
        if (g.x != 0 && g.y != 0 && !alter) {  // a corner keeps the proportions
            Point diag{g.x * w * 2, g.y * h * 2};
            double k = 1 + dot(way, diag) / dot(diag, diag);
            if (sides == Sides::Stop) k = std::max(k, std::max(least_w / w, least_h / h));
            nw = w * k;
            nh = h * k;
        } else if (sides == Sides::Stop) {
            nw = std::max(nw, least_w);
            nh = std::max(nh, least_h);
        }
        out.mid = at(g.x * (nw - w), g.y * (nh - h));  // the opposite side stays
        out.w = std::max(std::abs(nw), 0.5);
        out.h = std::max(std::abs(nh), 0.5);
    } else if (g.kind == GripKind::Turn) {
        double t = turn + angle(minus(to, mid)) - angle(minus(from, mid));
        out.turn = alter ? in_steps(t) : t;
    } else out.mid = minus(plus(mid, to), from);
    return out;
}

}  // namespace paint

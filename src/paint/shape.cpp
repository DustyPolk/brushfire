#include "paint/shape.hpp"

#include <algorithm>

#include "paint/numbers.hpp"

namespace paint {

namespace {

constexpr double APART = 26;                  // units from there to the handle that moves it
constexpr double THIN = 0.5;                  // forms get no thinner than this to each side
constexpr double EQUAL = 0.8660254037844386;  // height of a triangle with three equal sides, for its width

template <class... F> struct Cases : F... { using F::operator()...; };

// The end of a line from `a` to `b` that goes exactly up, across, or some steps from that.
Point exact_end(Point a, Point b) {
    Point way = minus(b, a);
    return plus(a, rotate({length(way), 0}, in_steps(angle(way))));
}

// port: outline
std::vector<Point> ellipse_outline(const Pose& p) {
    double most = std::max({p.w, p.h, 1.0});
    int n = int(clamp(std::ceil(std::numbers::pi / std::acos(1 - 0.1 / most)), 16.0, 4096.0));
    std::vector<Point> out;
    for (int i = 0; i <= n; i++) {
        double a = double(i % n) / n * 2 * std::numbers::pi;
        out.push_back(p.at(p.w * std::cos(a), p.h * std::sin(a)));
    }
    return out;
}
Point on_piece(Point a, Point b, Point c, Point d, double t) {
    double u = 1 - t;
    return plus(plus(plus(times(a, u * u * u), times(b, 3 * u * u * t)), times(c, 3 * u * t * t)), times(d, t * t * t));
}
void add_piece(std::vector<Point>& out, Point a, Point b, Point c, Point d) {
    double bend = std::max(length(plus(minus(a, times(b, 2)), c)), length(plus(minus(b, times(c, 2)), d)));
    int n = int(clamp(std::ceil(std::sqrt(0.75 * bend / 0.1)), 1.0, 4096.0));
    for (int i = 1; i <= n; i++) out.push_back(on_piece(a, b, c, d, double(i) / n));
}

// The middle of the lower side of the box around some places.
Point below(const std::vector<Point>& places) {
    double left = places[0].x, right = left, low = places[0].y;
    for (Point p : places) {
        left = std::min(left, p.x);
        right = std::max(right, p.x);
        low = std::max(low, p.y);
    }
    return {(left + right) / 2, low};
}

// Moves the middle of a single piece, whose ends stay. The middle goes three quarters of the way that these two go.
void bend(std::vector<Point>& piece, Point way) {
    piece[1] = plus(piece[1], times(way, 4.0 / 3.0));
    piece[2] = plus(piece[2], times(way, 4.0 / 3.0));
}

// Moves a place where two pieces meet along with what pulls them there, so that they still meet smoothly.
void pull_node(std::vector<Point>& places, size_t at, Point way) {
    for (size_t i = at == 0 ? 0 : at - 1; i < std::min(at + 2, places.size()); i++) places[i] = plus(places[i], way);
}

// As many corners, at even distances around the same middle, the same way round.
std::vector<Point> even_corners(const std::vector<Point>& corners) {
    const size_t count = corners.size();
    const double n = double(count);
    Point mid;
    for (Point p : corners) mid = plus(mid, times(p, 1 / n));
    double far = 0, area = 0;
    for (size_t i = 0; i < count; i++) {
        far += length(minus(corners[i], mid)) / n;
        area += cross(minus(corners[i], mid), minus(corners[(i + 1) % count], mid));
    }
    const double step = std::copysign(2 * std::numbers::pi / n, area), first = angle(minus(corners[0], mid));
    std::vector<Point> out;
    for (size_t i = 0; i < count; i++) out.push_back(plus(mid, rotate({far, 0}, first + double(i) * step)));
    return out;
}

}  // namespace

Shape Shape::line(Point a, Point b, bool exact) { return {Straight{{a, exact ? exact_end(a, b) : b}, false}}; }

Shape Shape::formed(Form form, Point a, Point b, bool even) {
    Point way = times(minus(b, a), 0.5);
    if (even) {
        double most = std::max(std::abs(way.x), std::abs(way.y));
        way = {std::copysign(most, way.x), std::copysign(most, way.y)};
    }
    return {Formed{form, {plus(a, way), std::max(std::abs(way.x), THIN), std::max(std::abs(way.y), THIN)}}};
}

Shape Shape::turned(double by) const {
    Shape out = *this;
    std::visit(Cases{
        [&](Straight& s) { for (Point& p : s.corners) p = rotate(p, by); },
        [&](Curve& c) { for (Point& p : c.places) p = rotate(p, by); },
        [&](Formed& f) {
            f.pose.mid = rotate(f.pose.mid, by);
            f.pose.turn += by;
        },
    }, out.is);
    return out;
}

bool Shape::is_closed() const {
    return std::visit(Cases{
        [](const Straight& s) { return s.closed; },
        [](const Curve& c) { return c.is_loop(); },
        [](const Formed&) { return true; },
    }, is);
}

std::vector<Point> Shape::outline() const {
    return std::visit(Cases{
        [](const Straight& s) {
            std::vector<Point> out = s.corners;
            if (s.closed) out.push_back(s.corners[0]);
            return out;
        },
        [](const Curve& c) {
            std::vector<Point> out = {c.places[0]};
            for (size_t i = 0; i + 3 < c.places.size(); i += 3)
                add_piece(out, c.places[i], c.places[i + 1], c.places[i + 2], c.places[i + 3]);
            return out;
        },
        [](const Formed& f) {
            const Pose& p = f.pose;
            switch (f.form) {
                case Form::Rectangle:
                    return std::vector{p.at(-p.w, -p.h), p.at(p.w, -p.h), p.at(p.w, p.h), p.at(-p.w, p.h), p.at(-p.w, -p.h)};
                case Form::Triangle: return std::vector{p.at(0, -p.h), p.at(p.w, p.h), p.at(-p.w, p.h), p.at(0, -p.h)};
                case Form::Ellipse: break;
            }
            return ellipse_outline(p);
        },
    }, is);
}

std::vector<Handle> Shape::grips(double unit, double reach) const {
    std::vector<Handle> out;
    if (auto* f = as<Formed>()) {
        const double by = reach + BESIDE * unit;
        out = f->pose.grips(unit, by);
        out.push_back({{GripKind::Whole}, f->pose.at(0, f->pose.h + by + APART * unit)});
        return out;
    }
    if (auto* s = as<Straight>()) {
        for (size_t i = 0; i < s->corners.size(); i++) out.push_back({{GripKind::Node, int(i)}, s->corners[i]});
        if (s->corners.size() == 2) out.push_back({{GripKind::Bend}, times(plus(s->corners[0], s->corners[1]), 0.5)});
    } else if (auto* c = as<Curve>()) {
        const auto& p = c->places;
        const size_t n = p.size() / 3, ends = c->is_loop() ? n : n + 1;
        for (size_t i = 0; i < ends; i++) out.push_back({{GripKind::Node, int(i)}, p[i * 3]});
        if (n == 1) out.push_back({{GripKind::Bend}, on_piece(p[0], p[1], p[2], p[3], 0.5)});
    }
    Point low = below(outline());
    out.push_back({{GripKind::Whole}, {low.x, low.y + reach + APART * unit}});
    return out;
}

std::optional<std::array<Point, 4>> Shape::frame(double unit, double reach) const {
    if (auto* f = as<Formed>()) return f->pose.wider(reach + BESIDE * unit).corners();
    return {};
}

Shape Shape::pulled(Grip g, Point from, Point to, bool alter) const {
    const Point way = minus(to, from);
    const size_t node = size_t(g.node);
    return std::visit(Cases{
        [&](Straight s) -> Shape {
            auto& all = s.corners;
            if (g.kind == GripKind::Bend) {
                Point a = all[0], b = all[1], third = times(minus(b, a), 1.0 / 3.0);
                Curve c{{a, plus(a, third), minus(b, third), b}};
                bend(c.places, way);
                return {c};
            }
            if (g.kind == GripKind::Node) {
                all[node] = plus(all[node], way);
                if (alter) all[node] = exact_end(all[node == 0 ? 1 : node - 1], all[node]);
            } else for (Point& p : all) p = plus(p, way);
            return {s};
        },
        [&](Curve c) -> Shape {
            if (g.kind == GripKind::Node) {
                const bool round = c.is_loop();
                pull_node(c.places, node * 3, way);
                if (round && node == 0) pull_node(c.places, c.places.size() - 1, way);
            } else if (g.kind == GripKind::Bend) bend(c.places, way);
            else for (Point& p : c.places) p = plus(p, way);
            return {c};
        },
        [&](const Formed& f) -> Shape { return {Formed{f.form, f.pose.pulled(g, from, to, alter, Sides::Pass)}}; },
    }, is);
}

Shape Shape::regular() const {
    return std::visit(Cases{
        [&](const Straight& s) -> Shape {
            if (s.corners.size() == 2) {
                Point mid = times(plus(s.corners[0], s.corners[1]), 0.5), end = exact_end(mid, s.corners[1]);
                return {Straight{{minus(times(mid, 2), end), end}, s.closed}};
            }
            return s.closed ? Shape{Straight{even_corners(s.corners), true}} : *this;
        },
        [&](const Curve& c) -> Shape {
            if (c.is_loop()) return {Formed{Form::Ellipse, pose_around(outline())}};
            return line(c.places.front(), c.places.back(), false);
        },
        [](const Formed& f) -> Shape {
            const double high = f.form == Form::Triangle ? EQUAL : 1;
            const double w = std::sqrt(f.pose.w * f.pose.h / high);
            return {Formed{f.form, {f.pose.mid, w, w * high, f.form == Form::Ellipse ? 0 : in_steps(f.pose.turn)}}};
        },
    }, is);
}

}  // namespace paint

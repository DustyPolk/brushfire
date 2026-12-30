#include "app/report.hpp"

#include "app/app.hpp"
#include "app/features.hpp"

namespace app {

using look::Board;
using look::Font;

namespace {

constexpr double ROW = 18, AROUND_ROWS = 10;  // the height of a row, and what is free above and below all of them
constexpr double LEFT = 28, LETTERS = 12.5;

}  // namespace

Report Report::of(std::string title, const std::vector<std::string>& lines, const Font& font) {
    Report out{std::move(title), {}};
    for (const std::string& line : lines) {
        bool begins = true;
        for (std::string& row : font.wrap(line, LETTERS, REPORT_W - LEFT - 16)) out.rows.push_back({std::move(row), std::exchange(begins, false)});
    }
    return out;
}

double report_h(size_t rows) { return TITLE_H + 2 * AROUND_ROWS + double(rows) * ROW; }

std::vector<Part> report_parts(size_t rows, bool scrolls) {
    constexpr Panel p = Panel::Report;
    std::vector<Part> out{{Spot::close(p), {REPORT_W - TITLE_H, 0, TITLE_H, TITLE_H}}, {Spot::title(p), {0, 0, REPORT_W, TITLE_H}}};
    if (scrolls) out.push_back({{What::ReportBar}, {REPORT_W - 10, TITLE_H, 10, report_h(rows) - TITLE_H}});
    return out;
}

ReportFace ReportFace::of(const App& a) {
    const size_t all = a.report.rows.size(), above = a.first_report_row();
    ReportFace f{.scale = a.scale, .title = a.report.title, .all = all, .above = above, .hover = on(a, Panel::Report)};
    for (size_t i = 0; i < a.report_rows(); i++) f.rows.push_back(a.report.rows[f.above + i]);
    return f;
}

Board ReportFace::draw(const Font& font) const {
    const double high = report_h(rows.size());
    Board b = titled(high, scale, title.c_str(), hover, font, REPORT_W);
    for (size_t i = 0; i < rows.size(); i++) {
        const double y = TITLE_H + AROUND_ROWS + double(i) * ROW;
        if (rows[i].begins) b.disc(LEFT - 11, y + 9, 2, {SOFT});
        b.text(font, rows[i].text, LEFT, y + 13.5, LETTERS, {TEXT});
    }
    if (all <= rows.size()) return b;
    const double part = (high - TITLE_H) / double(all);
    b.rect(REPORT_W - 5, TITLE_H + part * double(above), 3, part * double(rows.size()), 1.5, {WHITE, hover == Spot{What::ReportBar} ? 0.6 : 0.35});
    return b;
}

}  // namespace app

// A panel with something to read that is too long for a note, like what of some brushes could not be imported.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "app/panels.hpp"
#include "look/board.hpp"

namespace app {

class App;

struct Report {
    struct Row {
        std::string text;
        bool begins = true;  // or else it goes on with what the row above says
        bool operator==(const Row&) const = default;
    };
    std::string title;
    std::vector<Row> rows;

    // Breaks each line into rows that fit on the panel.
    static Report of(std::string title, const std::vector<std::string>& lines, const look::Font& font);
};

constexpr double REPORT_W = 440;
// So many rows are in sight at most.
constexpr size_t REPORT_ROWS = 14;
double report_h(size_t rows);
std::vector<Part> report_parts(size_t rows, bool scrolls);

struct ReportFace {
    double scale = 1;
    std::string title = {};
    std::vector<Report::Row> rows = {};  // those that are in sight
    size_t all = 0, above = 0;
    std::optional<Spot> hover = {};
    bool operator==(const ReportFace&) const = default;

    static ReportFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

}  // namespace app

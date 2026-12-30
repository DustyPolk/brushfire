#include "app/values.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace app {

using paint::Setting;
using paint::Unit;

namespace {

constexpr std::string_view MINUS = "−";

bool in_percent(const Setting& s) { return s.unit == Unit::Part || s.unit == Unit::Sway; }

const char* sign_of(Unit u) {
    switch (u) {
        case Unit::Part:
        case Unit::Sway: return "%";
        case Unit::Degrees: return "°";
        case Unit::Places: return " px";
        case Unit::Widths:
        case Unit::Times: return "×";
        default: return "";
    }
}

// How far apart the values are that a slider stops at, near some value. Where a slider covers a wide range, big values
// need no small steps.
double step_near(const Setting& s, double value) {
    switch (s.unit) {
        case Unit::Part:
        case Unit::Sway: return 0.01;
        case Unit::Widths: return 0.1;
        case Unit::Times: return value < 0.5 ? 0.01 : value < 2 ? 0.05 : 0.1;
        case Unit::Places: return value < 100 ? 1 : 5;
        default: return 1;
    }
}

// Takes `what` from the beginning of a text, if it is there.
bool takes(std::string_view& text, std::string_view what) {
    if (text.substr(0, what.size()) != what) return false;
    text.remove_prefix(what.size());
    return true;
}

void take_blanks(std::string_view& text) {
    while (!text.empty() && (text[0] == ' ' || text[0] == '\t')) text.remove_prefix(1);
}

}  // namespace

// Written by hand, as the system's way would use the comma of the user's language.
std::string bare(const Setting& s, float value) {
    const int digits = s.unit == Unit::Times || s.unit == Unit::Widths ? 2 : 1;
    const int64_t unit = digits == 2 ? 100 : 10;
    const int64_t n = std::llround(double(value) * (in_percent(s) ? 100 : 1) * double(unit)), size = std::abs(n);
    std::string out = std::string(n < 0 ? MINUS : "") + std::to_string(size / unit);
    std::string rest = std::to_string(size % unit);
    rest.insert(0, size_t(digits) - rest.size(), '0');
    while (!rest.empty() && rest.back() == '0') rest.pop_back();
    return rest.empty() ? out : out + "." + rest;
}

std::string written(const Setting& s, float value) { return bare(s, value) + sign_of(s.unit); }

std::optional<float> understood(const Setting& s, std::string_view text) {
    take_blanks(text);
    const bool below = takes(text, "-") || takes(text, MINUS);
    if (!below) takes(text, "+");
    take_blanks(text);
    double value = 0, place = 1;
    bool any = false, behind = false;
    for (; !text.empty(); text.remove_prefix(1)) {
        const char c = text[0];
        if ((c == '.' || c == ',') && !behind) behind = true;
        else if (c >= '0' && c <= '9') {
            any = true;
            if (behind) place /= 10;
            value = behind ? value + (c - '0') * place : value * 10 + (c - '0');
        } else break;
    }
    take_blanks(text);
    for (const std::string_view unit : {"%", "°", "px", "×", "x"})
        if (takes(text, unit)) break;
    take_blanks(text);
    if (!any || !text.empty()) return {};
    if (below) value = -value;
    if (in_percent(s)) value /= 100;
    return float(std::clamp(value, double(s.least), double(s.most)));
}

float snapped(const Setting& s, double value) {
    const double step = step_near(s, value);
    return float(std::clamp(std::round(value / step) * step, double(s.least), double(s.most)));
}

float moved(const Setting& s, float value, int steps) {
    double now = double(value);
    for (int i = 0; i < std::abs(steps); i++) {
        // On the way down, the steps are those of the smaller values.
        const double step = step_near(s, steps > 0 ? now : now - 1e-6);
        now = std::round(now / step) * step + (steps > 0 ? step : -step);
    }
    return float(std::clamp(now, double(s.least), double(s.most)));
}

}  // namespace app

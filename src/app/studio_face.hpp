// How the studio looks. It is made of panels like the rest of the app, and each is drawn again only when its face is
// another one.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "app/studio.hpp"
#include "look/board.hpp"

namespace app::studio_face {

using Spot = Studio::Spot;
using Part = Studio::Part;

struct Bar {
    double w, scale;
    std::vector<Part> parts;
    std::optional<Spot> lit;
    std::string name;
    std::optional<Line> line;  // the name while it is typed
    bool changed, can_undo, can_redo, can_reset;
    bool operator==(const Bar&) const = default;

    static Bar of(const Studio& s);
    look::Board draw(const look::Font& font) const;
};

struct Sections {
    double w, h, scale;
    std::vector<Part> parts;
    std::optional<Spot> lit;
    paint::Section chosen;
    bool second;
    std::vector<bool> differ, count;  // for each section: has something that a new brush has not, has something at all
    bool operator==(const Sections&) const = default;

    static Sections of(const Studio& s);
    look::Board draw(const look::Font& font) const;
};

struct Settings {
    double w, h, scale;
    double scroll, all_h;  // how far it is scrolled, and how high all of it is
    std::vector<Part> parts;
    std::optional<Spot> lit, open;
    std::optional<Studio::Typing> typing;
    paint::Recipe recipe;                  // the one that the settings are of
    std::vector<paint::Picture> pictures;  // to choose from: one for each `Source` or `Found` among the parts
    std::vector<std::string> others;       // the names of the brushes to choose from
    bool operator==(const Settings&) const = default;

    static Settings of(const Studio& s);
    look::Board draw(const look::Font& font) const;
};

struct Words {
    double w, h, scale;
    std::string words, idle;
    bool operator==(const Words&) const = default;

    static Words of(const Studio& s);
    look::Board draw(const look::Font& font) const;
};

struct Foot {
    double w, scale;
    std::vector<Part> parts;
    std::optional<Spot> lit;
    float size, opacity, pressure;
    double size_place, opacity_place;  // on their sliders
    bool pen;                          // tells its own pressure
    bool changed;                      // so there is something to look back at
    bool operator==(const Foot&) const = default;

    static Foot of(const Studio& s);
    look::Board draw(const look::Font& font) const;
};

struct Question {
    double scale;
    std::vector<Part> parts;
    std::optional<Spot> lit;
    std::string name;
    bool is_new;
    bool operator==(const Question&) const = default;

    static Question of(const Studio& s);
    look::Board draw(const look::Font& font) const;
};

}  // namespace app::studio_face

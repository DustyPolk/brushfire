// The library: where everything on its panel is, and how it looks.
//
// On the left are groups of brushes: the pinned ones, those that were painted with last, and the sets. On the right are the
// brushes of the group that is chosen, each with a stroke. The buttons are above and below that.
#pragma once

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/line.hpp"
#include "app/panels.hpp"
#include "app/previews.hpp"
#include "look/board.hpp"

namespace app {

class App;

struct Group {
    enum Kind { Pinned, Recent, Set } kind = Set;
    std::string set = {};  // its id, if it is one
    bool operator==(const Group&) const = default;
};
constexpr size_t FIXED_GROUPS = 2;  // which are above the sets, and stay there

// What a button of the library does: to the brush that is marked, to the set that is open, or for the library as a whole.
enum class Act {
    Change, Copy, SendBrush, Pin, NameBrush, DeleteBrush,
    NameSet, SendSet, DeleteSet,
    NewBrush, NewSet, Import, EndSearch, BringBack, BringShipped,
};
constexpr size_t ACTS = 15;

// How the library stands: what is chosen and typed on it, and how far its lists are scrolled.
struct Browse {
    enum class Types { Nothing, Search, BrushName, SetName };
    Group group;
    Line search;
    Types types = Types::Nothing;          // where the letters go
    std::string named;                     // the brush or the set that is given a name
    double group_scroll = 0, scroll = 0;   // so many rows are above the ones in sight
    bool moved = false;                    // the user has put the panel somewhere
    double wide = 0;                       // how wide it was when the app put it there
};

// Where something that is dragged on the library would go: onto a group, or before a row of one of the lists. A row more than
// there are stands for the end.
struct Goal {
    enum Kind { OnGroup, BeforeGroup, BeforeBrush } kind;
    size_t n;
    bool operator==(const Goal&) const = default;
};

// How much there is on the panel, which is what its parts go by.
struct Stock {
    double w = 0;                   // of the panel
    size_t rows = 0;                // of brushes that there is room for. There is room for twice as many groups
    size_t groups = 0, first_group = 0;  // how many there are, and which is the first in sight
    size_t brushes = 0, first = 0;  // the same for the brushes of the group
    bool searches = false, has_gone = false, lacks_some = false;  // whether some of the buttons are needed
    bool operator==(const Stock&) const = default;

    double h() const;
    double foot() const;  // where the lists end
    size_t groups_in_sight() const { return std::min(2 * rows, groups - first_group); }
    size_t in_sight() const { return std::min(rows, brushes - first); }
};

constexpr double LIBRARY_W = 560, LEAST_LIBRARY_W = 440;  // it is as wide as there is room for beside the other panels
constexpr double GROUPS_W = 164, GROUP_H = 25, ENTRY_H = 50;  // the list on the left, and the rows of both
constexpr double LISTS_Y = 66;  // where they begin
// Where the stroke is in the row of a brush. It goes down first, and so makes room for the name.
constexpr double SAMPLE_Y = 15, SAMPLE_H = 35;

std::vector<Part> library_parts(const Stock& s);

struct LibraryFace {
    struct GroupRow {
        std::string name;
        size_t count = 0;
        bool chosen = false;
        bool operator==(const GroupRow&) const = default;
    };
    struct BrushRow {
        std::string name, set = {};  // the set is only told where there may be others beside it
        size_t pin = 0;              // the key that takes it, if there is one
        bool marked = false;
        std::shared_ptr<const Preview> stroke = {};  // none while it is not painted yet
        bool operator==(const BrushRow&) const = default;
    };
    double scale = 1;
    Stock stock;
    std::optional<Spot> hover = {};
    std::vector<GroupRow> groups = {};  // those that are in sight
    std::vector<BrushRow> brushes = {};
    std::string instead = {};           // what is said where there is no brush
    Line search = {};
    bool searching = false;             // it is typed right now
    std::optional<size_t> named_group = {}, named_brush = {};  // the row where a name is typed
    Line line = {};                                            // and that name so far
    std::array<bool, ACTS> works = {};
    bool is_pinned = false;  // the brush that is marked
    std::string gone = {};   // the name of what can be brought back
    std::string hint = {};   // what the thing under the pointer does
    std::optional<Goal> goal = {};
    bool operator==(const LibraryFace&) const = default;

    static LibraryFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

// The name of what is dragged, which goes along with the pointer.
struct DraggedFace {
    double scale = 1;
    std::string name = {};
    bool operator==(const DraggedFace&) const = default;

    static DraggedFace of(const App& a);
    look::Board draw(const look::Font& font) const;
};

}  // namespace app

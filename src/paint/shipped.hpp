// How the brushes that come with the app are written down. Only the files with their recipes use this.
//
// What stays the same in every version of the app is the id. A brush that nobody has changed gets the recipe of the version
// that runs, and one that somebody has changed is a file with that id.
#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "paint/library.hpp"
#include "paint/sources.hpp"

namespace paint {

using Ships = std::vector<Library::Shipped>;

// A new recipe with a name, and what `make` changes in it.
template <class F> Library::Shipped ship(const char* id, const char* set, const char* name, F make) {
    Recipe r;
    r.name = name;
    make(r);
    return {id, set, std::make_shared<const Recipe>(std::move(r))};
}

// Set by set, in the order in which the library shows them.
Ships inking_brushes();
Ships sketching_brushes();
Ships painting_brushes();
Ships wet_brushes();
Ships air_brushes();
Ships texture_brushes();
Ships effect_brushes();

}  // namespace paint

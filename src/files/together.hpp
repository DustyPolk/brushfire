// Several windows of the app may change the same brushes. This brings together what each of them has made of them.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "paint/library.hpp"

namespace files {

using Ids = std::vector<std::string>;

bool has(const Ids& in, const std::string& id);
// Both lists in one, but only what `stays`. The order is that of the first one. What only the second one has goes behind the
// one that it follows there.
Ids woven(const Ids& first, const Ids& second, const std::function<bool(const std::string&)>& stays);

// `before` is what both had once, `mine` what this window has made of it, and `theirs` what the others have. What was changed
// here counts, and all else is as the others have it. So whatever is new in one of the two is there, and what was removed
// in one of them is gone. But a brush that was removed in one and changed in the other stays, and comes into the set
// "Found" if its own is gone. An order that both have changed is that of `mine`.
//
// `theirs` may have brushes in its lists without telling what they are like. They stay in there.
paint::Library::Kept together(const paint::Library::Kept& before, const paint::Library::Kept& mine, const paint::Library::Kept& theirs);

// Whether two brushes with the same id are the same but for their sliders.
bool is_same(const paint::Entry& a, const paint::Entry& b);

}  // namespace files

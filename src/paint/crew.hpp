// Threads that share out work which falls into parts, such as the tiles of a stroke. They are there from the first time on
// that they are needed.
#pragma once

#include <cstddef>
#include <functional>

namespace paint {

// Calls f(0) up to f(n - 1), each of them once, and comes back when all are done. They run at the same time and in any
// order, so none may need what another one does. None may throw. If one of them shares out work itself, it does that alone.
void share_out(size_t n, const std::function<void(size_t)>& f);

}  // namespace paint

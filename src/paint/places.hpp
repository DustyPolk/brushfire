// Things in a row that have an `id` which they keep, wherever they go: layers and reference images.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace paint {

template <class T> std::optional<size_t> place_of(const std::vector<T>& all, uint64_t id) {
    for (size_t i = 0; i < all.size(); i++)
        if (all[i].id == id) return i;
    return {};
}
// Puts one in another place. The ones between make room.
template <class T> void shift(std::vector<T>& all, size_t from, size_t to) {
    auto b = all.begin();
    auto i = [&](size_t n) { return b + std::ptrdiff_t(n); };
    if (from < to) std::rotate(i(from), i(from + 1), i(to + 1));
    else std::rotate(i(to), i(from), i(from + 1));
}
template <class T> void put(std::vector<T>& all, size_t i, T one) {
    all.insert(all.begin() + std::ptrdiff_t(std::min(i, all.size())), std::move(one));
}
template <class T> T take_out(std::vector<T>& all, size_t i) {
    T out = std::move(all[i]);
    all.erase(all.begin() + std::ptrdiff_t(i));
    return out;
}
// "WORD n" with the first n after their number that none of them has for a name yet.
template <class T> std::string fresh_name(const std::vector<T>& all, const std::string& word) {
    for (size_t n = all.size() + 1;; n++) {
        std::string name = word + " " + std::to_string(n);
        if (std::none_of(all.begin(), all.end(), [&](const T& t) { return t.name == name; })) return name;
    }
}

}  // namespace paint

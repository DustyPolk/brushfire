// Writes property lists of the binary kind, good ones and broken ones, to see what is made of them.
#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "files/plist.hpp"

namespace samples {

inline void put_high_first(files::Bytes& to, uint64_t n, int bytes) {
    for (int i = bytes - 1; i >= 0; i--) to.push_back(uint8_t(n >> (8 * i)));
}

// A file out of objects as they are written, the first of which holds all others.
inline files::Bytes list_of(const std::vector<files::Bytes>& objects) {
    files::Bytes out{'b', 'p', 'l', 'i', 's', 't', '0', '0'};
    std::vector<size_t> places;
    for (const files::Bytes& o : objects) {
        places.push_back(out.size());
        out.insert(out.end(), o.begin(), o.end());
    }
    const size_t table = out.size();
    for (size_t p : places) put_high_first(out, p, 4);
    put_high_first(out, 0x0404, 8);  // a place has 4 bytes, and so has the number of an object
    put_high_first(out, objects.size(), 8);
    put_high_first(out, 0, 8);
    put_high_first(out, table, 8);
    return out;
}

inline files::Bytes written(const files::Plist& value) {
    using files::Plist;
    std::vector<files::Bytes> objects;
    std::function<size_t(const Plist&)> add = [&](const Plist& p) {
        const size_t n = objects.size();
        objects.emplace_back();  // what is inside of it gets the numbers after this one
        files::Bytes out;
        auto mark = [&](unsigned kind, size_t many) {
            out.push_back(uint8_t(kind << 4 | std::min<size_t>(many, 15)));
            if (many < 15) return;
            out.push_back(0x12);
            put_high_first(out, many, 4);
        };
        if (const bool* b = p.as<bool>()) {
            out = {uint8_t(*b ? 9 : 8)};
        } else if (const double* d = p.as<double>()) {
            const bool is_whole = std::floor(*d) == *d && std::abs(*d) < 1e9;
            out = {uint8_t(is_whole ? 0x13 : 0x23)};
            put_high_first(out, is_whole ? uint64_t(int64_t(*d)) : std::bit_cast<uint64_t>(*d), 8);
        } else if (const std::string* s = p.as<std::string>()) {
            mark(0x7, s->size());
            out.insert(out.end(), s->begin(), s->end());
        } else if (const Plist::Link* l = p.as<Plist::Link>()) {
            out = {0x83};
            put_high_first(out, l->to, 4);
        } else if (const Plist::List* list = p.as<Plist::List>()) {
            mark(0xa, list->size());
            for (const Plist& one : *list) put_high_first(out, add(one), 4);
        } else if (const Plist::Object* all = p.as<Plist::Object>()) {
            mark(0xd, all->size());
            for (const auto& [name, one] : *all) put_high_first(out, add({name}), 4);
            for (const auto& [name, one] : *all) put_high_first(out, add(one), 4);
        } else {
            out = {0};
        }
        objects[n] = std::move(out);
        return n;
    };
    add(value);
    return list_of(objects);
}

}  // namespace samples

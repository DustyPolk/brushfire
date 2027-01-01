// Property lists, which programs of Apple write their settings into, and the archives of objects that they keep in them.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "files/disk.hpp"

namespace files {

struct Plist {
    struct Link { uint64_t to; };  // in an archive: the number of another object
    using List = std::vector<Plist>;
    using Object = std::vector<std::pair<std::string, Plist>>;
    // Dates and raw bytes come as nothing, since nobody here asks for them.
    std::variant<std::nullptr_t, bool, double, std::string, Link, List, Object> is = nullptr;

    // The value of a name in an object, or nullptr if this is no object or has no such name.
    const Plist* at(std::string_view name) const;
    template <class T> const T* as() const { return std::get_if<T>(&is); }
};

// The binary kind or the one in XML. Throws BadFile, also if the values would take more than 4 MB or go too deep: an object may
// be in many places of a list, so a small file can stand for a very big one.
Plist parse_plist(std::span<const uint8_t> data);

// A property list that holds a table of objects. They have links to each other instead of lying in each other.
class Archive {
public:
    explicit Archive(std::span<const uint8_t> data);  // throws BadFile
    // The first object of a class, or nullptr if there is none.
    const Plist* find(std::string_view kind) const;
    // What an object has under a key, or nullptr if that is nothing.
    const Plist* at(const Plist& object, std::string_view key) const { return behind(object.at(key)); }
    // What a link leads to, or the value itself if it is none. Texts and lists come without the objects that they are wrapped in.
    const Plist* behind(const Plist* value) const;

private:
    Plist::List table_;
};

}  // namespace files

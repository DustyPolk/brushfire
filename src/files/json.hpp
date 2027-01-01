// Text with values in it, the way the settings of brushes are written down.
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace files {

struct Json {
    using List = std::vector<Json>;
    using Object = std::vector<std::pair<std::string, Json>>;  // in the order of the file
    std::variant<std::nullptr_t, bool, double, std::string, List, Object> is = nullptr;

    // The value of a name in an object, or nullptr if this is no object or has no such name.
    const Json* at(std::string_view name) const;
    template <class T> const T* as() const { return std::get_if<T>(&is); }
};

// Throws BadFile. Keeps to RFC 8259, but goes at most 64 levels deep and takes at most a million values.
Json parse_json(std::string_view text);
std::string write_json(const Json& value);  // with line breaks, for people who look at it. Numbers come back as they were

}  // namespace files

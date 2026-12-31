// ZIP files, which brushes are kept in: our own and those of Procreate.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "files/disk.hpp"

namespace files {

struct Part {
    std::string name;  // with slashes between folders
    Bytes data;
    bool is_packed = false;  // as a PNG file is, so it takes no time to try and make it smaller
};
// The parts in this order. Those that would not get smaller are stored as they are.
Bytes zip(const std::vector<Part>& parts);

// Reads one. What it says about itself is not to be trusted: nothing is unpacked beyond the room that whoever asks has.
class Zip {
public:
    explicit Zip(std::span<const uint8_t> data);  // throws BadFile. The data must stay where it is
    const std::vector<std::string>& names() const { return names_; }
    bool has(std::string_view name) const;
    // How many bytes a part has, or says that it has: no more are ever unpacked. Throws BadFile if there is no such part.
    size_t size_of(std::string_view name) const { return entry(name).size; }
    // Throws BadFile if there is no such part, if it is damaged, or if it has more than `most` bytes.
    Bytes read(std::string_view name, size_t most) const;

private:
    struct Entry { size_t at, packed, size; uint32_t check; bool is_deflated; };
    const Entry& entry(std::string_view name) const;
    std::span<const uint8_t> data_;
    std::vector<std::string> names_;
    std::vector<Entry> entries_;
};

bool is_zip(std::span<const uint8_t> data);

}  // namespace files

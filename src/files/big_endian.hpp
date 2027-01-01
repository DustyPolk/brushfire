// Goes through the bytes of a file that another program wrote. Its numbers have their biggest byte first.
#pragma once

#include <bit>
#include <cstdint>
#include <span>

#include "files/disk.hpp"

namespace files {

class BigEndian {
public:
    explicit BigEndian(std::span<const uint8_t> data) : left_(data) {}

    size_t left() const { return left_.size(); }
    // The next bytes. Throws BadFile if there are fewer, so a length can come straight from the file, whatever it says.
    std::span<const uint8_t> take(uint64_t n) {
        if (n > left_.size()) throw BadFile("it is damaged");
        const auto out = left_.first(size_t(n));
        left_ = left_.subspan(size_t(n));
        return out;
    }
    uint8_t u8() { return take(1)[0]; }
    uint16_t u16() { return uint16_t(number(2)); }
    uint32_t u32() { return uint32_t(number(4)); }
    int16_t i16() { return int16_t(u16()); }
    int32_t i32() { return int32_t(u32()); }
    double f64() { return std::bit_cast<double>(number(8)); }

private:
    uint64_t number(size_t bytes) {
        uint64_t out = 0;
        for (const uint8_t b : take(bytes)) out = out << 8 | b;
        return out;
    }

    std::span<const uint8_t> left_;
};

}  // namespace files

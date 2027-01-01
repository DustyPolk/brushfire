#include "files/zip.hpp"

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace files {

namespace {

constexpr uint32_t LOCAL = 0x04034b50, CENTRAL = 0x02014b50, END = 0x06054b50;
constexpr size_t LOCAL_SIZE = 30, CENTRAL_SIZE = 46, END_SIZE = 22;
constexpr size_t MOST_PARTS = 20'000;

[[noreturn]] void damaged() { throw BadFile("it is damaged"); }

uint32_t number(std::span<const uint8_t> from, size_t at, size_t bytes) {
    if (at > from.size() || from.size() - at < bytes) damaged();
    uint32_t out = 0;
    for (size_t i = 0; i < bytes; i++) out |= uint32_t(from[at + i]) << (8 * i);
    return out;
}
void put(Bytes& to, uint32_t value, size_t bytes) {
    for (size_t i = 0; i < bytes; i++) to.push_back(uint8_t(value >> (8 * i)));
}
uint32_t check_of(std::span<const uint8_t> data) { return uint32_t(crc32_z(0, data.data(), data.size())); }

// Without the header that zlib would put around it. Empty if that is no smaller.
Bytes deflated(const Bytes& data) {
    z_stream z{};
    if (data.empty() || deflateInit2(&z, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) return {};
    Bytes out(data.size());
    z.next_in = const_cast<uint8_t*>(data.data());
    z.avail_in = uInt(data.size());
    z.next_out = out.data();
    z.avail_out = uInt(out.size());
    const bool fits = deflate(&z, Z_FINISH) == Z_STREAM_END;
    out.resize(fits ? size_t(z.total_out) : 0);
    deflateEnd(&z);
    return out;
}

}  // namespace

bool is_zip(std::span<const uint8_t> data) { return data.size() >= END_SIZE && (number(data, 0, 4) == LOCAL || number(data, 0, 4) == END); }

Bytes zip(const std::vector<Part>& parts) {
    constexpr uint32_t DATE = (2026 - 1980) << 9 | 1 << 5 | 1;  // the same for all, so that the same parts make the same file
    constexpr uint32_t UTF8 = 0x0800;
    Bytes out, list;
    for (const Part& p : parts) {
        if (p.data.size() > std::numeric_limits<uint32_t>::max() / 2 || p.name.size() > 0xffff) throw BadFile("it is too big");
        const Bytes smaller = p.is_packed ? Bytes{} : deflated(p.data);
        const Bytes& body = smaller.empty() ? p.data : smaller;
        Bytes head;
        put(head, 20, 2);
        put(head, UTF8, 2);
        put(head, smaller.empty() ? 0 : 8, 2);
        put(head, DATE << 16, 4);
        put(head, check_of(p.data), 4);
        put(head, uint32_t(body.size()), 4);
        put(head, uint32_t(p.data.size()), 4);
        put(head, uint32_t(p.name.size()), 2);
        put(head, 0, 2);

        put(list, CENTRAL, 4);
        put(list, 20, 2);
        list.insert(list.end(), head.begin(), head.end());
        for (int i = 0; i < 2; i++) put(list, 0, 4);  // no comment, one file, and nothing about it
        put(list, 0, 2);
        put(list, uint32_t(out.size()), 4);
        list.insert(list.end(), p.name.begin(), p.name.end());

        put(out, LOCAL, 4);
        out.insert(out.end(), head.begin(), head.end());
        out.insert(out.end(), p.name.begin(), p.name.end());
        out.insert(out.end(), body.begin(), body.end());
    }
    const uint32_t at = uint32_t(out.size());
    out.insert(out.end(), list.begin(), list.end());
    put(out, END, 4);
    put(out, 0, 4);
    for (int i = 0; i < 2; i++) put(out, uint32_t(parts.size()), 2);
    put(out, uint32_t(list.size()), 4);
    put(out, at, 4);
    put(out, 0, 2);
    return out;
}

Zip::Zip(std::span<const uint8_t> data) : data_(data) {
    // The list of parts is at the end, before a comment that may have up to 65535 bytes.
    if (data.size() < END_SIZE) damaged();
    size_t end = data.size() - END_SIZE;
    const size_t stop = end > 0xffff ? end - 0xffff : 0;
    while (number(data, end, 4) != END) {
        if (end == stop) damaged();
        end--;
    }
    const size_t count = number(data, end + 10, 2);
    size_t at = number(data, end + 16, 4);
    if (count > MOST_PARTS) throw BadFile("it has too many parts");
    for (size_t i = 0; i < count; i++) {
        if (number(data, at, 4) != CENTRAL) damaged();
        const uint32_t flags = number(data, at + 8, 2), way = number(data, at + 10, 2);
        const size_t name = number(data, at + 28, 2), extra = number(data, at + 30, 2), comment = number(data, at + 32, 2);
        Entry e{number(data, at + 42, 4), number(data, at + 20, 4), number(data, at + 24, 4), number(data, at + 16, 4), way == 8};
        if (data.size() - at - CENTRAL_SIZE < name) damaged();
        if (flags & 1) throw BadFile("it has a password");
        if (way != 0 && way != 8) throw BadFile("it is packed in a way that is not known here");
        names_.emplace_back(reinterpret_cast<const char*>(data.data()) + at + CENTRAL_SIZE, name);
        entries_.push_back(e);
        at += CENTRAL_SIZE + name + extra + comment;
    }
}

bool Zip::has(std::string_view name) const { return std::find(names_.begin(), names_.end(), name) != names_.end(); }

const Zip::Entry& Zip::entry(std::string_view name) const {
    const auto it = std::find(names_.begin(), names_.end(), name);
    if (it == names_.end()) throw BadFile("“" + std::string(name) + "” is missing in it");
    return entries_[size_t(it - names_.begin())];
}

Bytes Zip::read(std::string_view name, size_t most) const {
    const Entry& e = entry(name);
    if (number(data_, e.at, 4) != LOCAL) damaged();
    const size_t at = e.at + LOCAL_SIZE + number(data_, e.at + 26, 2) + number(data_, e.at + 28, 2);
    if (at > data_.size() || data_.size() - at < e.packed) damaged();
    if (e.size > most) throw BadFile("it is too big");
    const auto body = data_.subspan(at, e.packed);
    Bytes out;
    if (!e.is_deflated) {
        if (e.packed != e.size) damaged();
        out.assign(body.begin(), body.end());
    } else {
        // Room is taken as it is needed, as the size may be a lie.
        z_stream z{};
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) damaged();
        z.next_in = const_cast<uint8_t*>(body.data());
        z.avail_in = uInt(body.size());
        int state = Z_OK;
        while (state == Z_OK) {
            const size_t had = out.size();
            out.resize(std::min(e.size + 1, had + std::max<size_t>(had, 1 << 16)));
            z.next_out = out.data() + had;
            z.avail_out = uInt(out.size() - had);
            state = inflate(&z, Z_NO_FLUSH);
            out.resize(out.size() - z.avail_out);
            if (out.size() > e.size || (state == Z_OK && out.size() == had)) break;
        }
        inflateEnd(&z);
        if (state != Z_STREAM_END || out.size() != e.size) damaged();
    }
    if (check_of(out) != e.check) damaged();
    return out;
}

}  // namespace files

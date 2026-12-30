#include "files/plist.hpp"

#include <bit>
#include <charconv>

#include "files/format.hpp"

namespace files {

namespace {

constexpr int MOST_DEEP = 32;
constexpr size_t MOST_ROOM = 4u << 20;  // bytes in memory. The settings of a brush take less than a tenth of that

[[noreturn]] void damaged() { throw BadFile("it is damaged"); }

// Counts down the memory that values may still take.
class Room {
public:
    void take(uint64_t bytes) {
        if (bytes > left_) throw BadFile("it is too big");
        left_ -= bytes;
    }

private:
    uint64_t left_ = MOST_ROOM;
};

void put_letter(std::string& to, uint32_t c) {
    if (c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) c = 0xfffd;  // no letter, or half of one
    if (c < 0x80) {
        to += char(c);
        return;
    }
    const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    to += char((0xff00 >> (more + 1) & 0xff) | (c >> (6 * more)));
    for (int i = more - 1; i >= 0; i--) to += char(0x80 | (c >> (6 * i) & 0x3f));
}

// The binary kind. A table near its end says where each object starts, and objects name what is in them by the numbers of
// that table.
class Binary {
public:
    explicit Binary(std::span<const uint8_t> data) : data_(data) {
        constexpr size_t LAST = 32;  // bytes that say where the table is
        if (data.size() < LAST) damaged();
        const size_t end = data.size() - LAST;
        place_size_ = number(end + 6, 1);
        link_size_ = number(end + 7, 1);
        count_ = number(end + 8, 8);
        top_ = number(end + 16, 8);
        table_ = number(end + 24, 8);
        if (place_size_ < 1 || place_size_ > 8 || link_size_ < 1 || link_size_ > 8) damaged();
        if (table_ > end || count_ > (end - table_) / place_size_) damaged();
    }

    Plist all() { return object(top_, 0); }

private:
    std::span<const uint8_t> part(uint64_t at, uint64_t bytes) const {
        if (at > data_.size() || bytes > data_.size() - at) damaged();
        return data_.subspan(size_t(at), size_t(bytes));
    }
    // The first byte is the highest. Of more than 8 bytes only the last 8 count.
    uint64_t number(uint64_t at, uint64_t bytes) const {
        uint64_t out = 0;
        for (uint8_t b : part(at, bytes)) out = out << 8 | b;
        return out;
    }

    Plist object(uint64_t n, int deep) {
        if (n >= count_) damaged();
        // This is also where objects end up that hold each other in a circle.
        if (deep > MOST_DEEP) throw BadFile("it is nested too deeply");
        room_.take(sizeof(Plist));
        uint64_t at = number(table_ + n * place_size_, place_size_);
        const unsigned mark = unsigned(number(at, 1)), kind = mark >> 4, low = mark & 15;
        at++;
        switch (kind) {
            case 0x0: return low == 8 || low == 9 ? Plist{low == 9} : Plist{};
            case 0x1: return {whole(at, low)};
            case 0x2:
                if (low == 2) return {double(std::bit_cast<float>(uint32_t(number(at, 4))))};
                if (low == 3) return {std::bit_cast<double>(number(at, 8))};
                damaged();
            case 0x3: case 0x4: return {};
            case 0x8: return {Plist::Link{number(at, low + 1)}};
        }
        const uint64_t many = count(at, low);
        switch (kind) {
            case 0x5: case 0x7: return {text(at, many)};
            case 0x6: return {wide_text(at, many)};
            case 0xa: case 0xb: case 0xc: return {list(at, many, deep + 1)};
            case 0xd: return {names(at, many, deep + 1)};
        }
        damaged();
    }

    // Only those of 8 bytes can be below 0.
    double whole(uint64_t at, unsigned low) const {
        if (low > 4) damaged();
        const uint64_t n = number(at, uint64_t(1) << low);
        return low == 3 ? double(int64_t(n)) : double(n);
    }

    // How many parts an object has. If that is 15 or more, it stands behind the mark as a number of its own.
    uint64_t count(uint64_t& at, unsigned low) const {
        if (low < 15) return low;
        const unsigned mark = unsigned(number(at, 1));
        if (mark >> 4 != 0x1 || (mark & 15) > 3) damaged();
        const uint64_t bytes = uint64_t(1) << (mark & 15), many = number(at + 1, bytes);
        if (many > data_.size()) damaged();  // each part takes a byte at least
        at += 1 + bytes;
        return many;
    }

    std::string text(uint64_t at, uint64_t many) {
        room_.take(many);
        return as_utf8(part(at, many));
    }

    // Two bytes for each letter.
    std::string wide_text(uint64_t at, uint64_t many) {
        const auto bytes = part(at, 2 * many);
        room_.take(bytes.size());
        std::string out;
        for (size_t i = 0; i < bytes.size(); i += 2) {
            uint32_t c = uint32_t(number(at + i, 2));
            // Letters beyond the first 65536 are written as two halves.
            if (c >= 0xd800 && c < 0xdc00 && i + 2 < bytes.size()) {
                const uint32_t low = uint32_t(number(at + i + 2, 2));
                if (low >= 0xdc00 && low < 0xe000) {
                    c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
                    i += 2;
                }
            }
            put_letter(out, c);
        }
        return out;
    }

    uint64_t link(uint64_t at, uint64_t i) const { return number(at + i * link_size_, link_size_); }

    Plist::List list(uint64_t at, uint64_t many, int deep) {
        Plist::List out;
        for (uint64_t i = 0; i < many; i++) out.push_back(object(link(at, i), deep));
        return out;
    }

    // First all names, then all values.
    Plist::Object names(uint64_t at, uint64_t many, int deep) {
        Plist::Object out;
        for (uint64_t i = 0; i < many; i++) {
            Plist name = object(link(at, i), deep);
            std::string* text = std::get_if<std::string>(&name.is);
            if (!text) damaged();
            out.emplace_back(std::move(*text), object(link(at, many + i), deep));
        }
        return out;
    }

    std::span<const uint8_t> data_;
    uint64_t place_size_, link_size_, count_, top_, table_;
    Room room_;
};

// The kind in XML. Only what Apple writes is known here, so a file cannot bring entities of its own that grow without end.
class Xml {
public:
    explicit Xml(std::string text) : text_(std::move(text)) {}

    Plist all() {
        const Tag plist = next();
        if (plist.name != "plist" || plist.is_empty) damaged();
        return value(next(), 0);
    }

private:
    struct Tag {
        std::string_view name;
        bool is_end = false;    // </name>
        bool is_empty = false;  // <name/>
    };

    void pass(std::string_view mark) {
        const size_t found = text_.find(mark, at_);
        if (found == std::string::npos) damaged();
        at_ = found + mark.size();
    }

    // The next tag, past spaces, remarks and what stands at the top.
    Tag next() {
        const std::string_view all = text_;
        for (;;) {
            at_ = std::min(all.find_first_not_of(" \t\r\n", at_), all.size());
            const std::string_view left = all.substr(at_);
            if (left.starts_with("\xef\xbb\xbf")) at_ += 3;  // a mark that some editors put at the start of a file
            else if (left.starts_with("<!--")) pass("-->");
            else if (left.starts_with("<?")) pass("?>");
            else if (left.starts_with("<!")) pass(">");
            else break;
        }
        if (at_ == all.size() || all[at_] != '<') damaged();
        const size_t from = at_ + 1;
        pass(">");
        std::string_view inside = all.substr(from, at_ - 1 - from);
        Tag tag;
        if (inside.starts_with('/')) {
            tag.is_end = true;
            inside.remove_prefix(1);
        } else if (inside.ends_with('/')) {
            tag.is_empty = true;
            inside.remove_suffix(1);
        }
        tag.name = inside.substr(0, inside.find_first_of(" \t\r\n"));
        return tag;
    }

    // The next tag inside of this one, or the end of it.
    Tag next_in(const Tag& outer) {
        const Tag tag = next();
        if (tag.is_end && tag.name != outer.name) damaged();
        return tag;
    }

    Plist value(const Tag& tag, int deep) {
        if (tag.is_end) damaged();
        if (deep > MOST_DEEP) throw BadFile("it is nested too deeply");
        room_.take(sizeof(Plist));
        if (tag.name == "array") {
            Plist::List out;
            if (!tag.is_empty)
                for (Tag t = next_in(tag); !t.is_end; t = next_in(tag)) out.push_back(value(t, deep + 1));
            return {std::move(out)};
        }
        if (tag.name == "dict") {
            Plist::Object out;
            if (!tag.is_empty)
                for (Tag t = next_in(tag); !t.is_end; t = next_in(tag)) {
                    if (t.name != "key") damaged();
                    std::string name = text(t);
                    out.emplace_back(std::move(name), value(next(), deep + 1));
                }
            return {std::move(out)};
        }
        std::string inside = text(tag);
        if (tag.name == "string") return {std::move(inside)};
        if (tag.name == "true" || tag.name == "false") return {tag.name == "true"};
        if (tag.name == "date" || tag.name == "data") return {};
        if (tag.name != "integer" && tag.name != "real") damaged();
        double number = 0;
        if (std::from_chars(inside.data(), inside.data() + inside.size(), number).ec != std::errc{}) damaged();
        return {number};
    }

    // What stands between a tag and its end.
    std::string text(const Tag& tag) {
        if (tag.is_empty) return {};
        const size_t from = at_, end = std::min(text_.find('<', from), text_.size());
        room_.take(sizeof(Plist) + (end - from));
        std::string out;
        for (at_ = from; at_ < end;) {
            if (text_[at_] == '&') entity(out);
            else out += text_[at_++];
        }
        if (!next_in(tag).is_end) damaged();
        return out;
    }

    // A letter that is written as &amp; or &#228;
    void entity(std::string& to) {
        const size_t from = at_ + 1;
        pass(";");
        std::string_view name = std::string_view(text_).substr(from, at_ - 1 - from);
        constexpr std::pair<std::string_view, char> KNOWN[] = {{"lt", '<'}, {"gt", '>'}, {"amp", '&'}, {"quot", '"'}, {"apos", '\''}};
        for (const auto& [known, letter] : KNOWN)
            if (name == known) {
                to += letter;
                return;
            }
        const bool is_hex = name.starts_with("#x");
        if (!name.starts_with('#')) damaged();
        name.remove_prefix(is_hex ? 2 : 1);
        uint32_t c = 0;
        const char* const stop = name.data() + name.size();
        if (std::from_chars(name.data(), stop, c, is_hex ? 16 : 10).ptr != stop || name.empty()) damaged();
        put_letter(to, c);
    }

    const std::string text_;
    size_t at_ = 0;
    Room room_;
};

}  // namespace

const Plist* Plist::at(std::string_view name) const {
    if (const auto* all = as<Object>())
        for (const auto& [key, value] : *all)
            if (key == name) return &value;
    return nullptr;
}

Plist parse_plist(std::span<const uint8_t> data) {
    const std::string_view start(reinterpret_cast<const char*>(data.data()), data.size());
    return start.starts_with("bplist00") ? Binary(data).all() : Xml(as_utf8(data)).all();
}

Archive::Archive(std::span<const uint8_t> data) {
    const Plist all = parse_plist(data);
    const Plist* table = all.at("$objects");
    const Plist::List* list = table ? table->as<Plist::List>() : nullptr;
    if (!list) damaged();
    table_ = *list;
}

const Plist* Archive::find(std::string_view kind) const {
    for (const Plist& p : table_) {
        const Plist* its = at(p, "$class");
        const Plist* name = its ? its->at("$classname") : nullptr;
        const std::string* text = name ? name->as<std::string>() : nullptr;
        if (text && *text == kind) return &p;
    }
    return nullptr;
}

const Plist* Archive::behind(const Plist* value) const {
    const auto* link = value ? value->as<Plist::Link>() : nullptr;
    if (link) value = link->to < table_.size() ? &table_[size_t(link->to)] : nullptr;
    if (!value || value->as<std::nullptr_t>()) return nullptr;
    // An entry with this text, which is always the first one, stands for nothing.
    if (const std::string* text = value->as<std::string>(); text && *text == "$null") return nullptr;
    for (const char* inside : {"NS.string", "NS.objects"})
        if (const Plist* p = value->at(inside)) return p;
    return value;
}

}  // namespace files

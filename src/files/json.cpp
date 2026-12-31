#include "files/json.hpp"

#include <cfloat>
#include <charconv>
#include <cmath>
#include <cstdint>

#include "files/disk.hpp"

namespace files {

namespace {

constexpr int MOST_DEEP = 64;
constexpr std::string_view UNKNOWN = "\xef\xbf\xbd";  // U+FFFD, which stands for what cannot be read

// How many bytes the letter at the start of this has in UTF-8, or 0 if it is none.
size_t letter(std::string_view text) {
    const auto byte = [&](size_t i) { return i < text.size() ? uint8_t(text[i]) : 0u; };
    const unsigned a = byte(0);
    if (!text.empty() && a < 0x80) return 1;
    const size_t n = a >= 0xc2 && a <= 0xdf ? 2 : a >= 0xe0 && a <= 0xef ? 3 : a >= 0xf0 && a <= 0xf4 ? 4 : 0;
    if (n == 0) return 0;
    // The second byte keeps out what is written too long, halves of surrogate pairs, and what is beyond the last letter.
    const unsigned least = a == 0xe0 ? 0xa0 : a == 0xf0 ? 0x90 : 0x80, most = a == 0xed ? 0x9f : a == 0xf4 ? 0x8f : 0xbf;
    if (byte(1) < least || byte(1) > most) return 0;
    for (size_t i = 2; i < n; i++)
        if ((byte(i) & 0xc0) != 0x80) return 0;
    return n;
}

void put_letter(std::string& to, uint32_t c) {
    if (c < 0x80) {
        to += char(c);
        return;
    }
    const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    to += char((0xff00 >> (more + 1) & 0xff) | (c >> (6 * more)));
    for (int i = more - 1; i >= 0; i--) to += char(0x80 | (c >> (6 * i) & 0x3f));
}

class Reader {
public:
    explicit Reader(std::string_view text) : text_(text) {
        // Some editors put this mark at the start of a file.
        if (text_.starts_with("\xef\xbb\xbf")) at_ = 3;
    }

    Json all() {
        Json out = value(0);
        skip_space();
        if (at_ != text_.size()) damaged();
        return out;
    }

private:
    [[noreturn]] void damaged() const {
        size_t line = 1;
        for (size_t i = 0; i < std::min(at_, text_.size()); i++) line += text_[i] == '\n';
        throw BadFile("it is damaged at line " + std::to_string(line));
    }
    char next() const { return at_ < text_.size() ? text_[at_] : '\0'; }
    bool take(char c) {
        if (next() != c) return false;
        at_++;
        return true;
    }
    void skip_space() {
        while (next() == ' ' || next() == '\n' || next() == '\r' || next() == '\t') at_++;
    }
    bool take_word(std::string_view word) {
        if (!text_.substr(at_).starts_with(word)) return false;
        at_ += word.size();
        return true;
    }

    Json value(int deep) {
        skip_space();
        if (next() == '{' || next() == '[') {
            if (deep == MOST_DEEP) throw BadFile("it is nested too deeply");
            return next() == '{' ? object(deep + 1) : list(deep + 1);
        }
        if (next() == '"') return {string()};
        if (take_word("true")) return {true};
        if (take_word("false")) return {false};
        if (take_word("null")) return {nullptr};
        return {number()};
    }

    Json object(int deep) {
        Json::Object out;
        at_++;
        skip_space();
        if (take('}')) return {std::move(out)};
        do {
            skip_space();
            if (next() != '"') damaged();
            std::string name = string();
            skip_space();
            if (!take(':')) damaged();
            out.emplace_back(std::move(name), value(deep));
            skip_space();
        } while (take(','));
        if (!take('}')) damaged();
        return {std::move(out)};
    }

    Json list(int deep) {
        Json::List out;
        at_++;
        skip_space();
        if (take(']')) return {std::move(out)};
        do {
            out.push_back(value(deep));
            skip_space();
        } while (take(','));
        if (!take(']')) damaged();
        return {std::move(out)};
    }

    uint32_t four_digits() {
        uint32_t n = 0;
        const char* const from = text_.data() + at_;
        if (text_.size() - at_ < 4 || std::from_chars(from, from + 4, n, 16).ptr != from + 4) damaged();
        at_ += 4;
        return n;
    }

    // What comes after a backslash.
    void escaped(std::string& to) {
        const char c = next();
        at_++;
        switch (c) {
            case '"': case '\\': case '/': to += c; return;
            case 'b': to += '\b'; return;
            case 'f': to += '\f'; return;
            case 'n': to += '\n'; return;
            case 'r': to += '\r'; return;
            case 't': to += '\t'; return;
            case 'u': break;
            default: damaged();
        }
        uint32_t n = four_digits();
        // Letters beyond the first 65536 are written as two halves.
        if (n >= 0xd800 && n <= 0xdbff) {
            if (!take_word("\\u")) damaged();
            const uint32_t low = four_digits();
            if (low < 0xdc00 || low > 0xdfff) damaged();
            n = 0x10000 + ((n - 0xd800) << 10) + (low - 0xdc00);
        } else if (n >= 0xdc00 && n <= 0xdfff) {
            damaged();
        }
        put_letter(to, n);
    }

    std::string string() {
        std::string out;
        at_++;
        while (!take('"')) {
            if (take('\\')) {
                escaped(out);
                continue;
            }
            const size_t n = letter(text_.substr(at_));
            if (n == 0 || uint8_t(next()) < 0x20) damaged();
            out += text_.substr(at_, n);
            at_ += n;
        }
        return out;
    }

    bool digits() {
        const size_t from = at_;
        while (next() >= '0' && next() <= '9') at_++;
        return at_ > from;
    }

    double number() {
        const size_t from = at_;
        take('-');
        if (!take('0') && !digits()) damaged();
        if (take('.') && !digits()) damaged();
        if (take('e') || take('E')) {
            if (!take('+')) take('-');
            if (!digits()) damaged();
        }
        double out = 0;
        if (std::from_chars(text_.data() + from, text_.data() + at_, out).ec != std::errc{}) throw BadFile("a number in it is out of range");
        return out;
    }

    std::string_view text_;
    size_t at_ = 0;
};

void write_string(std::string& to, std::string_view text) {
    to += '"';
    for (size_t i = 0; i < text.size();) {
        const char c = text[i];
        const size_t n = letter(text.substr(i));
        if (c == '"' || c == '\\') to += '\\', to += c;
        else if (c == '\n') to += "\\n";
        else if (c == '\t') to += "\\t";
        else if (c == '\r') to += "\\r";
        else if (uint8_t(c) < 0x20) to += "\\u00", to += "0123456789abcdef"[c >> 4], to += "0123456789abcdef"[c & 15];
        // Names of files need not be UTF-8, and they become names of brushes.
        else if (n == 0) to += UNKNOWN;
        else to += text.substr(i, n);
        i += std::max<size_t>(n, 1);
    }
    to += '"';
}

// As few digits as give the same number again. Most numbers here were floats, and those need fewer.
void write_number(std::string& to, double d) {
    if (!std::isfinite(d)) {
        to += "null";  // JSON has no word for it
        return;
    }
    char room[40];
    char* end = room;
    if (std::abs(d) <= double(FLT_MAX) && double(float(d)) == d) {
        end = std::to_chars(room, room + sizeof room, float(d)).ptr;
        // Read as a double and then made a float, a few of the shortest ones would come out one step off.
        double back = 0;
        std::from_chars(room, end, back);
        if (float(back) != float(d)) end = room;
    }
    if (end == room) end = std::to_chars(room, room + sizeof room, d).ptr;
    to.append(room, end);
}

// Whether it fits on one line: no object in it anywhere.
bool is_flat(const Json& v) {
    if (v.as<Json::Object>()) return false;
    if (const auto* list = v.as<Json::List>())
        for (const Json& item : *list)
            if (!is_flat(item)) return false;
    return true;
}

void write_value(std::string& to, const Json& v, size_t deep) {
    const auto line = [&](size_t indent) { to += '\n', to.append(2 * indent, ' '); };
    if (const auto* b = v.as<bool>()) {
        to += *b ? "true" : "false";
    } else if (const auto* d = v.as<double>()) {
        write_number(to, *d);
    } else if (const auto* s = v.as<std::string>()) {
        write_string(to, *s);
    } else if (const auto* list = v.as<Json::List>()) {
        const bool flat = is_flat(v);
        to += '[';
        for (size_t i = 0; i < list->size(); i++) {
            if (i > 0) to += flat ? ", " : ",";
            if (!flat) line(deep + 1);
            write_value(to, (*list)[i], deep + 1);
        }
        if (!flat && !list->empty()) line(deep);
        to += ']';
    } else if (const auto* object = v.as<Json::Object>()) {
        to += '{';
        for (size_t i = 0; i < object->size(); i++) {
            if (i > 0) to += ',';
            line(deep + 1);
            write_string(to, (*object)[i].first);
            to += ": ";
            write_value(to, (*object)[i].second, deep + 1);
        }
        if (!object->empty()) line(deep);
        to += '}';
    } else {
        to += "null";
    }
}

}  // namespace

const Json* Json::at(std::string_view name) const {
    const Object* object = as<Object>();
    if (!object) return nullptr;
    // From the end: of a name that is there twice, the last one counts.
    for (auto it = object->rbegin(); it != object->rend(); ++it)
        if (it->first == name) return &it->second;
    return nullptr;
}

Json parse_json(std::string_view text) { return Reader(text).all(); }

std::string write_json(const Json& value) {
    std::string out;
    write_value(out, value, 0);
    out += '\n';
    return out;
}

}  // namespace files

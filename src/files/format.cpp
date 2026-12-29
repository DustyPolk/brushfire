#include "files/format.hpp"

#include <zstd.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#include "files/images.hpp"

namespace files {

using namespace paint;

static_assert(std::endian::native == std::endian::little, "files hold numbers the way this machine does");

namespace {

constexpr char MAGIC[] = {'B', 'R', 'U', 'S', 'H', 'F', 'I', 'R'};
constexpr char OLD_MAGIC[] = {'B', 'L', 'O', 'O', 'D', 'R', 'A', 'W'};  // all that is different in an old file
static_assert(sizeof MAGIC == sizeof OLD_MAGIC);
constexpr uint32_t VERSION = 5;
constexpr size_t TILE_BYTES = size_t(AREA) * 4;
constexpr int EFFORT = 3;  // of zstd

template <class T> void put(Bytes& out, T x) {
    const size_t at = out.size();
    out.resize(at + sizeof x);
    std::memcpy(out.data() + at, &x, sizeof x);
}
void put(Bytes& out, std::span<const uint8_t> data) {
    put(out, uint32_t(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}
// Names of files may be any bytes, and an image is called like its file.
void put(Bytes& out, const std::string& text) {
    const std::string proper = as_utf8(std::span(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
    put(out, std::span(reinterpret_cast<const uint8_t*>(proper.data()), proper.size()));
}

[[noreturn]] void damaged() { throw BadFile("it is damaged"); }

class Reader {
public:
    explicit Reader(std::span<const uint8_t> data) : left_(data) {}
    std::span<const uint8_t> take(size_t n) {
        if (n > left_.size()) damaged();
        auto out = left_.first(n);
        left_ = left_.subspan(n);
        return out;
    }
    template <class T> T number() {
        T x;
        std::memcpy(&x, take(sizeof x).data(), sizeof x);
        return x;
    }
    uint32_t u32() { return number<uint32_t>(); }
    std::span<const uint8_t> counted() { return take(u32()); }
    std::string text() { return as_utf8(counted()); }
    // What is no number at all is not in there either.
    float opacity() {
        float o = number<float>();
        if (!(o >= 0 && o <= 1)) damaged();
        return o;
    }
    double finite() {
        double x = number<double>();
        if (!std::isfinite(x)) damaged();
        return x;
    }

    // A place on the canvas, or a size there.
    double place() { return std::clamp(finite(), -REACH, REACH); }
    // Pixels take far less room in a file than in memory.
    void make_room(uint64_t bytes) {
        if (bytes > room_) throw BadFile("it needs more memory than there is");
        room_ -= bytes;
    }
    size_t left() const { return left_.size(); }

private:
    std::span<const uint8_t> left_;
    uint64_t room_ = memory();
};

Sheet unpack_tiles(Reader& in, ZSTD_DCtx* zstd) {
    Sheet sheet;
    uint32_t n = in.u32();
    if (n > in.left() / 12) damaged();  // each has at least a key and a length
    in.make_room(n * uint64_t(TILE_BYTES));
    for (; n > 0; n--) {
        Key key;
        key.x = in.number<int32_t>();
        key.y = in.number<int32_t>();
        auto packed = in.counted();
        if (sheet.tile(0, key)) damaged();
        Pixels pixels(AREA);
        if (ZSTD_decompressDCtx(zstd, pixels.data(), TILE_BYTES, packed.data(), packed.size()) != TILE_BYTES) damaged();
        sheet.exchange(key, std::move(pixels));
    }
    return sheet;
}

Layer unpack_layer(Reader& in, uint32_t version, ZSTD_DCtx* zstd) {
    Layer l;
    const uint32_t flags = in.u32();
    l.shown = version < 4 ? flags != 0 : (flags & 1) != 0;
    l.locked = version >= 4 && (flags & 2) != 0;
    l.mix = version >= 4 && (flags & 4) != 0 ? Mix::Multiply : Mix::Normal;
    l.clipped = version >= 5 && (flags & 8) != 0;
    l.opacity = in.opacity();
    l.name = in.text();
    l.sheet = unpack_tiles(in, zstd);
    return l;
}

Reference unpack_reference(Reader& in) {
    Reference r;
    const uint32_t flags = in.u32();
    r.shown = (flags & 1) != 0;
    r.above = (flags & 2) != 0;
    r.opacity = in.opacity();
    r.pose.mid.x = in.place();
    r.pose.mid.y = in.place();
    r.pose.w = in.place();
    r.pose.h = in.place();
    r.pose.turn = in.finite();
    if (!(r.pose.w > 0 && r.pose.h > 0)) damaged();
    r.name = in.text();
    auto raw = in.counted();
    try {
        Image image = decode_image(raw).image;
        r.w = image.w;
        r.h = image.h;
        r.pixels = std::move(image.pixels);
        in.make_room(r.pixels.size());
    } catch (const BadFile&) { damaged(); }
    r.raw.assign(raw.begin(), raw.end());
    return r;
}

// How many bytes the letter at the front takes up, or 0 if it is none.
size_t letter(std::span<const uint8_t> s) {
    const uint8_t c = s[0];
    const size_t n = c < 0x80 ? 1 : c >= 0xc2 && c < 0xe0 ? 2 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c < 0xf5 ? 4 : 0;
    if (n == 0 || s.size() < n) return 0;
    for (size_t k = 1; k < n; k++)
        if ((s[k] & 0xc0) != 0x80) return 0;
    // Too long for what they say, halves of pairs, and beyond the last one.
    if ((c == 0xe0 && s[1] < 0xa0) || (c == 0xed && s[1] >= 0xa0) || (c == 0xf0 && s[1] < 0x90) || (c == 0xf4 && s[1] >= 0x90)) return 0;
    return n;
}

// The oldest version that can hold all of it, so that an older app can open whatever it understands.
uint32_t version_of(const Outline& o) {
    if (std::any_of(o.layers.begin(), o.layers.end(), [](const auto& l) { return l.clipped; })) return 5;
    for (const auto& l : o.layers)
        if (l.locked || l.mix == Mix::Multiply) return 4;
    return o.refs.empty() ? 2 : 3;
}

}  // namespace

bool is_utf8(std::span<const uint8_t> s) {
    while (!s.empty()) {
        const size_t n = letter(s);
        if (n == 0) return false;
        s = s.subspan(n);
    }
    return true;
}

std::string as_utf8(std::span<const uint8_t> s) {
    std::string out;
    while (!s.empty()) {
        const size_t n = letter(s);
        if (n == 0) out += "\ufffd";
        else out.append(s.begin(), s.begin() + std::ptrdiff_t(n));
        s = s.subspan(std::max<size_t>(n, 1));
    }
    return out;
}

struct Packer::Impl {
    std::unique_ptr<ZSTD_CCtx, size_t (*)(ZSTD_CCtx*)> zstd{ZSTD_createCCtx(), ZSTD_freeCCtx};
    Bytes room = Bytes(ZSTD_compressBound(TILE_BYTES));
};
Packer::Packer() : impl_(std::make_unique<Impl>()) {}
Packer::~Packer() = default;
Bytes Packer::pack(const Pixels& pixels) {
    size_t n = ZSTD_compressCCtx(impl_->zstd.get(), impl_->room.data(), impl_->room.size(), pixels.data(), TILE_BYTES, EFFORT);
    // With enough room for the result, only a lack of memory is left.
    if (ZSTD_isError(n)) throw std::bad_alloc();
    return {impl_->room.begin(), impl_->room.begin() + std::ptrdiff_t(n)};
}

Outline outline_of(const Drawing& d, const Camera& camera) {
    Outline o{camera, d.at(), {}, {}};
    for (const Layer& l : d.layers()) o.layers.push_back({l.id, l.name, l.opacity, l.shown, l.locked, l.clipped, l.mix, l.sheet.sorted_keys()});
    for (const Reference& r : d.references()) o.refs.push_back({r.id, r.name, r.pose, r.opacity, r.shown, r.above});
    return o;
}

Bytes filled(const Outline& o, const Store& store) {
    Bytes out(MAGIC, MAGIC + sizeof MAGIC);
    const uint32_t version = version_of(o);
    put(out, version);
    for (double x : {o.camera.x, o.camera.y, o.camera.zoom}) put(out, x);
    put(out, uint32_t(o.layers.size()));
    put(out, uint32_t(o.at));
    for (const auto& l : o.layers) {
        put(out, uint32_t(l.shown ? 1 : 0) | uint32_t(l.locked ? 2 : 0) | uint32_t(l.mix == Mix::Multiply ? 4 : 0) |
                     uint32_t(l.clipped ? 8 : 0));
        put(out, l.opacity);
        put(out, l.name);
        put(out, uint32_t(l.keys.size()));
        for (Key key : l.keys) {
            put(out, key.x);
            put(out, key.y);
            put(out, std::span<const uint8_t>(store.tiles.at({l.id, key}).data));
        }
    }
    if (version >= 3) {
        put(out, uint32_t(o.refs.size()));
        for (const auto& r : o.refs) {
            put(out, uint32_t(r.shown ? 1 : 0) | uint32_t(r.above ? 2 : 0));
            put(out, r.opacity);
            for (double x : {r.pose.mid.x, r.pose.mid.y, r.pose.w, r.pose.h, r.pose.turn}) put(out, x);
            put(out, r.name);
            put(out, std::span<const uint8_t>(store.images.at(r.id)));
        }
    }
    return out;
}

Bytes image_of(const Reference& r) { return r.raw.empty() ? encode_png(r.w, r.h, r.pixels) : r.raw; }

Bytes pack(const Drawing& d, const Camera& camera) {
    Store store;
    return pack(d, camera, store);
}

Bytes pack(const Drawing& d, const Camera& camera, Store& store) {
    Packer packer;
    for (const Layer& l : d.layers())
        for (Key key : l.sheet.keys()) {
            const Tile* t = l.sheet.tile(0, key);
            const auto packed = store.tiles.find({l.id, key});
            if (packed == store.tiles.end() || packed->second.rev != t->rev) store.tiles[{l.id, key}] = {t->rev, packer.pack(t->pixels)};
        }
    for (const Reference& r : d.references())
        if (!store.images.contains(r.id)) store.images[r.id] = image_of(r);
    return filled(outline_of(d, camera), store);
}

Opened unpack(std::span<const uint8_t> data) {
    const auto begins_with = [&](const char* magic) { return data.size() >= sizeof MAGIC && std::memcmp(data.data(), magic, sizeof MAGIC) == 0; };
    if (!begins_with(MAGIC) && !begins_with(OLD_MAGIC)) throw BadFile("it is not a Brushfire drawing");
    Reader in(data.subspan(sizeof MAGIC));
    std::unique_ptr<ZSTD_DCtx, size_t (*)(ZSTD_DCtx*)> zstd{ZSTD_createDCtx(), ZSTD_freeDCtx};
    if (!zstd) throw std::bad_alloc();
    const uint32_t version = in.u32();
    if (version > VERSION) throw BadFile("it is from a newer Brushfire");
    Camera camera;
    camera.x = in.number<double>();
    camera.y = in.number<double>();
    camera.zoom = in.number<double>();
    if (!(std::abs(camera.x) <= REACH && std::abs(camera.y) <= REACH && camera.zoom >= MIN_ZOOM && camera.zoom <= MAX_ZOOM)) camera = {};
    std::vector<Layer> layers;
    std::vector<Reference> refs;
    if (version < 2) {
        Layer l;
        l.name = "Layer 1";
        l.sheet = unpack_tiles(in, zstd.get());
        layers.push_back(std::move(l));
        return {Drawing(std::move(layers)), camera};
    }
    const uint32_t count = in.u32(), at = in.u32();
    if (count == 0) damaged();
    for (uint32_t i = 0; i < count; i++) layers.push_back(unpack_layer(in, version, zstd.get()));
    if (version >= 3)
        for (uint32_t n = in.u32(); n > 0; n--) refs.push_back(unpack_reference(in));
    return {Drawing(std::move(layers), at, std::move(refs)), camera};
}

void save(const Drawing& d, const Camera& camera, const std::string& path, Store& store) { write_file(path, pack(d, camera, store), true); }
void save(const Drawing& d, const Camera& camera, const std::string& path) {
    Store store;
    save(d, camera, path, store);
}

Opened open(const std::string& path) { return unpack(read_file(path)); }

std::string with_ending(const std::string& path, const std::string& ending) {
    const size_t slash = path.rfind('/'), from = slash == std::string::npos ? 0 : slash + 1;
    // The dot of a hidden file does not start an ending.
    return path.find('.', from + 1) != std::string::npos ? path : path + ending;
}

std::string without_ending(const std::string& path) {
    for (const std::string& ending : {ENDING, OLD_ENDING})
        if (path.ends_with(ending)) return path.substr(0, path.size() - ending.size());
    return path;
}

}  // namespace files

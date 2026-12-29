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

constexpr char MAGIC[] = {'B', 'L', 'O', 'O', 'D', 'R', 'A', 'W'};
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
void put(Bytes& out, const std::string& text) {
    put(out, std::span(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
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
    std::string text() {
        auto s = counted();
        if (!is_utf8(s)) damaged();
        return {s.begin(), s.end()};
    }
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

private:
    std::span<const uint8_t> left_;
};

Sheet unpack_tiles(Reader& in, ZSTD_DCtx* zstd) {
    Sheet sheet;
    for (uint32_t n = in.u32(); n > 0; n--) {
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
    r.pose.mid.x = in.finite();
    r.pose.mid.y = in.finite();
    r.pose.w = in.finite();
    r.pose.h = in.finite();
    r.pose.turn = in.finite();
    if (!(r.pose.w > 0 && r.pose.h > 0)) damaged();
    r.name = in.text();
    auto raw = in.counted();
    try {
        Image image = decode_image(raw).image;
        r.w = image.w;
        r.h = image.h;
        r.pixels = std::move(image.pixels);
    } catch (const BadFile&) { damaged(); }
    r.raw.assign(raw.begin(), raw.end());
    return r;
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
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = s[i];
        const int more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : -1;
        if (more < 0 || s.size() - i <= size_t(more)) return false;
        for (int k = 1; k <= more; k++)
            if ((s[i + size_t(k)] & 0xc0) != 0x80) return false;
        // Too long for what they say, halves of pairs, and beyond the last one.
        if (c == 0xe0 && s[i + 1] < 0xa0) return false;
        if (c == 0xed && s[i + 1] >= 0xa0) return false;
        if (c == 0xf0 && s[i + 1] < 0x90) return false;
        if (c == 0xf4 && s[i + 1] >= 0x90) return false;
        i += size_t(more) + 1;
    }
    return true;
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
    Packer packer;
    for (const Layer& l : d.layers())
        for (Key key : l.sheet.keys()) {
            const Tile* t = l.sheet.tile(0, key);
            store.tiles[{l.id, key}] = {t->rev, packer.pack(t->pixels)};
        }
    for (const Reference& r : d.references()) store.images[r.id] = image_of(r);
    return filled(outline_of(d, camera), store);
}

Opened unpack(std::span<const uint8_t> data) {
    if (data.size() < sizeof MAGIC || std::memcmp(data.data(), MAGIC, sizeof MAGIC) != 0) throw BadFile("it is not a Bloodraw drawing");
    Reader in(data.subspan(sizeof MAGIC));
    std::unique_ptr<ZSTD_DCtx, size_t (*)(ZSTD_DCtx*)> zstd{ZSTD_createDCtx(), ZSTD_freeDCtx};
    if (!zstd) throw std::bad_alloc();
    const uint32_t version = in.u32();
    if (version > VERSION) throw BadFile("it is from a newer Bloodraw");
    Camera camera;
    camera.x = in.number<double>();
    camera.y = in.number<double>();
    camera.zoom = in.number<double>();
    if (!(std::isfinite(camera.x) && std::isfinite(camera.y) && camera.zoom >= MIN_ZOOM && camera.zoom <= MAX_ZOOM)) camera = {};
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

void save(const Drawing& d, const Camera& camera, const std::string& path) { write_file(path, pack(d, camera), true); }

Opened open(const std::string& path) { return unpack(read_file(path)); }

std::string with_ending(const std::string& path, const std::string& ending) {
    const size_t slash = path.rfind('/'), from = slash == std::string::npos ? 0 : slash + 1;
    // The dot of a hidden file does not start an ending.
    return path.find('.', from + 1) != std::string::npos ? path : path + ending;
}

}  // namespace files

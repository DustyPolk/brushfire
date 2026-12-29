// The files that drawings are kept in. Section 14 of the specification says what is in them, byte by byte.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "files/disk.hpp"
#include "paint/camera.hpp"
#include "paint/drawing.hpp"

namespace files {

inline const std::string ENDING = ".brushfire";
inline const std::string OLD_ENDING = ".bloodraw";  // of the app that this one grew out of

struct Opened {
    paint::Drawing drawing;
    paint::Camera camera;
};

Bytes pack(const paint::Drawing& d, const paint::Camera& camera);
Opened unpack(std::span<const uint8_t> data);  // throws BadFile

Opened open(const std::string& path);

// A path with an ending, if its name has none yet.
std::string with_ending(const std::string& path, const std::string& ending);
std::string without_ending(const std::string& path);  // without that of a drawing, if it has it

bool is_utf8(std::span<const uint8_t> text);
std::string as_utf8(std::span<const uint8_t> text);  // with U+FFFD for each byte that is wrong

// The same in parts, for whoever cannot wait until all tiles are packed.

struct Place {  // a tile of one of the layers
    uint64_t layer;
    paint::Key key;
    bool operator==(const Place&) const = default;
    bool operator<(const Place& o) const { return std::tie(layer, key) < std::tie(o.layer, o.key); }
};
struct Packed {  // a tile's pixels the way a file holds them, and which state of the tile that was
    uint64_t rev;
    Bytes data;
};
struct Store {  // what is packed already
    std::map<Place, Packed> tiles;
    std::map<uint64_t, Bytes> images;  // of references, by their id
};
struct Outline {  // all that a file holds of a drawing besides pixels and images
    struct Head {
        uint64_t id;
        std::string name;
        float opacity;
        bool shown, locked, clipped;
        paint::Mix mix;
        std::vector<paint::Key> keys;
    };
    struct RefHead {
        uint64_t id;
        std::string name;
        paint::Pose pose;
        float opacity;
        bool shown, above;
    };
    paint::Camera camera;
    size_t at;
    std::vector<Head> layers;
    std::vector<RefHead> refs;
};
Outline outline_of(const paint::Drawing& d, const paint::Camera& camera);
// The whole file, once all tiles and images of the outline are in the store.
Bytes filled(const Outline& o, const Store& store);
// The same for a drawing. What is not in the store yet, or is there in another state, is packed and put there first.
Bytes pack(const paint::Drawing& d, const paint::Camera& camera, Store& store);
void save(const paint::Drawing& d, const paint::Camera& camera, const std::string& path, Store& store);
void save(const paint::Drawing& d, const paint::Camera& camera, const std::string& path);
// The bytes to store for a reference image.
Bytes image_of(const paint::Reference& r);

class Packer {  // packs tiles, one after the other
public:
    Packer();
    ~Packer();
    Bytes pack(const paint::Pixels& pixels);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace files

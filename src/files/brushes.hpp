// Files with brushes in them: our own, and those of other programs.
#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "files/disk.hpp"
#include "files/images.hpp"
#include "paint/recipe.hpp"

namespace files {

inline const std::string BRUSH_ENDING = ".firebrush";
// All files that brushes can be taken from, besides pictures.
inline const std::vector<std::string> BRUSH_ENDINGS{BRUSH_ENDING, ".brush", ".brushset", ".abr", ".gbr", ".gih"};

struct Kept {
    paint::Recipe recipe;
    std::optional<paint::Recipe> origin;  // what "Reset" leads back to, if that is another one
};
// What is in a file.
struct Box {
    std::string name;  // of the set. Empty for a file with a single brush
    std::vector<Kept> brushes;
    std::vector<std::string> left_out;  // what could not be taken over, for people to read. Each thing once
};

// Our own files. Section "Files" of docs/brush-suite.md says what is in them.
Bytes pack_brushes(const Box& box);
Box unpack_brushes(std::span<const uint8_t> data);  // throws BadFile

// Any file that brushes can be taken from, told by its bytes: .firebrush, .brush, .brushset, .abr, .gbr and .gih, or a
// picture, which becomes the tip of a new brush. `name` is what the file is called, without its ending. Throws BadFile.
Box open_brushes(std::span<const uint8_t> data, const std::string& name);
Box load_brushes(const std::string& path);

// The parts of that, each with a file of its own.
bool is_procreate(std::span<const uint8_t> data);
Box from_procreate(std::span<const uint8_t> data, const std::string& name);  // a brush or a set
bool is_photoshop(std::span<const uint8_t> data);
Box from_photoshop(std::span<const uint8_t> data, const std::string& name);
bool is_gimp(std::span<const uint8_t> data);
Box from_gimp(std::span<const uint8_t> data, const std::string& name);  // .gbr and .gih

// Pixels on the longer side of a tip from another program or from a picture. No stamp is wider than 500 px, so more of them would look the
// same and only take memory.
constexpr int BIGGEST_TIP = 1024;

// A picture as the tip of a brush, or as a grain. If it has an alpha, that says where it paints, and otherwise its dark
// parts do, unless there is more dark than bright around its edge. A tip is cut to where there is something. What is
// bigger than `BIGGEST_TIP`, or than `paint::Gray::MOST` for a grain, gets smaller.
paint::Picture tip_from(const Image& image, const std::string& name);
paint::Picture grain_from(const Image& image, const std::string& name);  // white paints, whatever is around

// A gray picture as it is, w * h numbers row by row where white paints, but made smaller if a side is longer than `most`.
paint::Picture picture_of(size_t w, size_t h, std::vector<uint8_t> gray, const std::string& name, int most = paint::Gray::MOST);

}  // namespace files

// A gray picture: the tip of a brush, or the grain that it paints with. White paints and black does not.
//
// Brushes are painted with at any size, so the engine reads smaller copies of a picture as well. They are made when they
// are first asked for, and kept as long as the picture is.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace paint {

// Points to something that is shared and never changes. Two of these are the same if what they point to is.
template <class T> struct Shared : std::shared_ptr<const T> {
    using std::shared_ptr<const T>::shared_ptr;
    Shared(std::shared_ptr<const T> p) : std::shared_ptr<const T>(std::move(p)) {}
    friend bool operator==(const Shared& a, const Shared& b) { return a.get() == b.get() || (a && b && *a == *b); }
    friend bool operator==(const Shared& a, std::nullptr_t) { return !a; }
};

// Copies of a picture, each half as big as the one before. Numbers go from 0 to 32767: with 255 levels, twenty stamps on
// one place would be 8 % off.
struct Copies {
    struct Level {
        int w = 0, h = 0;              // of the picture itself
        int stride = 0;                // from one row to the next
        std::vector<uint16_t> texels;  // with one more texel on every side: empty around a tip, the other side of a grain
        // Where the first texel of the picture is.
        const uint16_t* first() const { return texels.data() + stride + 1; }
    };
    std::vector<Level> levels;
};

class Gray {
public:
    static constexpr int MOST = 2048;  // pixels on a side. Whoever reads files makes bigger ones smaller first

    // `pixels` has w * h numbers, row by row. `name` is what the user knows the picture by.
    Gray(int w, int h, std::vector<uint8_t> pixels, std::string name = {});
    ~Gray();
    Gray(const Gray&) = delete;
    Gray& operator=(const Gray&) = delete;

    int w() const { return w_; }
    int h() const { return h_; }
    const std::vector<uint8_t>& pixels() const { return pixels_; }
    const std::string& name() const { return name_; }
    uint64_t print() const { return print_; }  // the same for pictures that look the same
    bool operator==(const Gray& o) const { return w_ == o.w_ && h_ == o.h_ && print_ == o.print_; }

    // For a tip: in the middle of a square, with nothing around it.
    const Copies& tip() const;
    // For a grain: it goes on and on without a seam, and each side is 2^n texels long.
    const Copies& grain() const;
    // How deep inside of the tip each place is: nothing where there is no paint, and full where that is farthest. The less
    // paint a place has, the nearer it is to none, so this goes evenly down to the end of a soft tip as well. For the edges
    // of wet and burnt strokes. It lies like `tip()`, but has fewer texels.
    const Copies& depth() const;
    // How far the picture reaches from its middle, as a part of half its longer side: 1 for a disc that touches the
    // sides. The ring around the pointer goes by this.
    float reach() const;

private:
    int w_, h_;
    std::vector<uint8_t> pixels_;
    std::string name_;
    uint64_t print_;
    mutable std::unique_ptr<Copies> tip_, grain_, depth_;
    mutable float reach_ = -1;
};
using Picture = Shared<Gray>;

}  // namespace paint

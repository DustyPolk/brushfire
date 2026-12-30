// Gray pictures for tips and grains.
#include <algorithm>
#include <cmath>

#include "files/brushes.hpp"

namespace files {

paint::Picture picture_of(size_t w, size_t h, std::vector<uint8_t> gray, const std::string& name) {
    if (w == 0 || h == 0 || gray.size() != w * h) throw BadFile("a picture in it is damaged");
    const size_t longer = std::max(w, h), most = size_t(paint::Gray::MOST);
    if (longer > most) {
        // Each new pixel is the mean of all that it covers. First along the rows, then along the columns.
        auto shrink = [&](size_t from, size_t lines, size_t step, size_t next) {
            const size_t to = std::max<size_t>(from * most / longer, 1);
            std::vector<uint8_t> out(to * lines);
            for (size_t l = 0; l < lines; l++) for (size_t i = 0; i < to; i++) {
                const double a = double(i) * double(from) / double(to), b = double(i + 1) * double(from) / double(to);
                double sum = 0;
                for (size_t k = size_t(a); k < from && double(k) < b; k++) sum += gray[l * next + k * step] * (std::min(double(k) + 1, b) - std::max(double(k), a));
                out[step == 1 ? l * to + i : i * lines + l] = uint8_t(std::lround(sum / (b - a)));
            }
            gray.swap(out);
            return to;
        };
        const size_t old = w;
        w = shrink(old, h, 1, old);
        h = shrink(h, w, w, 1);
    }
    return std::make_shared<const paint::Gray>(int(w), int(h), std::move(gray), name);
}

}  // namespace files

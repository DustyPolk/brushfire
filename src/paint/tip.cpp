#include "paint/tip.hpp"

#include <algorithm>

#include "paint/numbers.hpp"

namespace paint {

// Core and shoulder as parts of the radius, at hardness 0, 0.1, ... 1, as measured in Photoshop.
static constexpr float CORE[] = {0, 0.14f, 0.28f, 0.40f, 0.52f, 0.63f, 0.70f, 0.78f, 0.84f, 0.89f, 1};
static constexpr float SHOULDER[] = {0.664f, 0.58f, 0.50f, 0.44f, 0.36f, 0.29f, 0.24f, 0.19f, 0.15f, 0.11f, 0};

Tip tip_of(float radius, float hard) {
    const float h = clamp(hard, 0.0f, 1.0f) * 10, part = h - float(std::min(int(h), 9));
    const int i = std::min(int(h), 9);
    // Even a hard tip has a shoulder, 0.25 to 1.2 places wide by its radius.
    const float edge = std::max(std::min(1.2f, 0.3f * radius), 0.25f);
    Tip t;
    t.core = std::max(std::min((CORE[i] + (CORE[i + 1] - CORE[i]) * part) * radius, radius - edge), 0.0f);
    t.shoulder = std::max((SHOULDER[i] + (SHOULDER[i + 1] - SHOULDER[i]) * part) * radius, edge);
    t.crisp = t.shoulder <= edge;
    t.sharp = 1 / t.shoulder;
    t.extent = t.core + 2.6f * t.shoulder;
    t.half = t.core + 0.83f * t.shoulder;
    t.tiny = radius < 3;
    return t;
}

}  // namespace paint

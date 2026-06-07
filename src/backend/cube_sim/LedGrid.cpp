#include "backend/cube_sim/LedGrid.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace cube::detail {

std::vector<std::uint8_t> makeLedGridTexture(int cells, int cellPx, int lineWidthPx) noexcept {
    if (cells <= 0 || cellPx <= 0) {
        return {};
    }

    const int clampedLineWidth = std::clamp(lineWidthPx, 0, cellPx);
    const int edge = cells * cellPx;
    const auto e = static_cast<std::size_t>(edge);

    std::vector<std::uint8_t> img(e * e * 4U, std::uint8_t{0});

    for (int py = 0; py < edge; ++py) {
        for (int px = 0; px < edge; ++px) {
            const bool isLine = (px % cellPx) < clampedLineWidth || (py % cellPx) < clampedLineWidth;
            if (isLine) {
                const std::size_t i = (static_cast<std::size_t>(py) * e + static_cast<std::size_t>(px)) * 4U;
                img[i + 0U] = std::uint8_t{0};
                img[i + 1U] = std::uint8_t{0};
                img[i + 2U] = std::uint8_t{0};
                img[i + 3U] = std::uint8_t{255};
            }
        }
    }

    return img;
}

}  // namespace cube::detail

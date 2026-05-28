#include "Pack.h"

namespace cube::detail {

void packStripRGB565(const std::array<Screen, 6>& faces, std::span<std::uint16_t> out) noexcept {
    if (out.size() < kStripPixels) {
        return;
    }
    for (int y = 0; y < kStripHeight; ++y) {
        for (std::size_t f = 0; f < faces.size(); ++f) {
            const Color* src = faces[f].row(y);
            std::uint16_t* dst = out.data() + (static_cast<std::size_t>(y) * kStripWidth)
                                 + (f * static_cast<std::size_t>(Screen::kSize));
            for (int x = 0; x < Screen::kSize; ++x) {
                dst[x] = rgb565(src[x]);
            }
        }
    }
}

}  // namespace cube::detail

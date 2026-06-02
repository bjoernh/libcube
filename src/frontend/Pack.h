#pragma once

#include <cube/Color.h>
#include <cube/Screen.h>

#include <array>
#include <cstdint>
#include <span>

namespace cube::detail {

/// Output dimensions of the face-strip framebuffer (spec §4.4).
inline constexpr int kStripWidth = Screen::kSize * 6;   // 384
inline constexpr int kStripHeight = Screen::kSize;       // 64
inline constexpr std::size_t kStripPixels =
    static_cast<std::size_t>(kStripWidth) * static_cast<std::size_t>(kStripHeight);
inline constexpr std::size_t kStripBytes = kStripPixels * sizeof(std::uint16_t);  // 49152

/// Convert one RGB888 colour to RGB565 (5-6-5 little-endian word).
[[nodiscard]] constexpr std::uint16_t rgb565(Color c) noexcept {
    const auto r = static_cast<std::uint16_t>((c.r() >> 3) & 0x1FU);
    const auto g = static_cast<std::uint16_t>((c.g() >> 2) & 0x3FU);
    const auto b = static_cast<std::uint16_t>((c.b() >> 3) & 0x1FU);
    return static_cast<std::uint16_t>((r << 11U) | (g << 5U) | b);
}

/// Pack six 64×64 RGB888 face buffers into one 384×64 RGB565 strip.
/// Face order, left to right: left | front | right | back | top | bottom.
/// `out` must point to `kStripPixels` `uint16_t`s.
void packStripRGB565(const std::array<Screen, 6>& faces, std::span<std::uint16_t> out) noexcept;

}  // namespace cube::detail

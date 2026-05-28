#pragma once

#include <cube/Geometry.h>

#include <string_view>
#include <vector>

namespace cube {

/// 1-bit-per-pixel sprite: a list of on-pixel coordinates relative to a
/// top-left anchor.
using Bitmap1bpp = std::vector<Vec2i>;

class Font {
public:
    /// Layout sentinels usable in the `topLeft` argument of `drawText`.
    /// Negative so they cannot collide with valid 0..63 coordinates.
    static constexpr int centered = -1;
    static constexpr int right = -2;

    [[nodiscard]] static int fontWidth() noexcept;
    [[nodiscard]] static int fontHeight() noexcept;
    [[nodiscard]] static int getStringWidth(std::string_view s) noexcept;
    [[nodiscard]] static Bitmap1bpp getBitmapFromChar(char c);
};

}  // namespace cube

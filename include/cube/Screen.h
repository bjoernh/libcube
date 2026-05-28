#pragma once

#include <cube/Color.h>
#include <cube/Geometry.h>

#include <array>

namespace cube {

/// 64×64 RGB888 buffer. Out-of-range pixel coordinates are silently dropped
/// on writes and return `Color::black()` on reads — this matches the legacy
/// behaviour that the per-face 3D draw helpers depend on.
class Screen {
public:
    static constexpr int kSize = CUBE_SIZE;
    static constexpr std::size_t kPixels = static_cast<std::size_t>(kSize) * kSize;

    Screen() noexcept;

    void setPixel(int x, int y, Color c) noexcept;
    void setPixel(Vec2i p, Color c) noexcept;
    [[nodiscard]] Color getPixel(int x, int y) const noexcept;
    [[nodiscard]] Color getPixel(Vec2i p) const noexcept;

    void clear() noexcept;
    void fill(Color c) noexcept;
    void fade(float factor) noexcept;

    /// Pointer to the start of a row, for read-only access (used by the
    /// frame-pack step). Returns nullptr if `y` is out of range.
    [[nodiscard]] const Color* row(int y) const noexcept;
    /// Mutable variant.
    [[nodiscard]] Color* row(int y) noexcept;

    [[nodiscard]] static constexpr bool inBounds(int x, int y) noexcept {
        return x >= 0 && x < kSize && y >= 0 && y < kSize;
    }

private:
    std::array<Color, kPixels> pixels_{};
};

}  // namespace cube

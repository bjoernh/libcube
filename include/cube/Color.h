#pragma once

#include <cstdint>
#include <iosfwd>

namespace cube {

/// RGB888 colour. Saturating arithmetic on add/subtract, scalar multiply by
/// float clamps each channel into `[0, 255]`. Conversion to the on-wire RGB565
/// format is the backend's responsibility; user code never sees it.
class Color {
public:
    constexpr Color() noexcept = default;

    constexpr explicit Color(std::uint8_t brightness) noexcept
        : r_(brightness), g_(brightness), b_(brightness) {}

    constexpr Color(std::uint8_t red, std::uint8_t green, std::uint8_t blue) noexcept
        : r_(red), g_(green), b_(blue) {}

    [[nodiscard]] constexpr std::uint8_t r() const noexcept { return r_; }
    [[nodiscard]] constexpr std::uint8_t g() const noexcept { return g_; }
    [[nodiscard]] constexpr std::uint8_t b() const noexcept { return b_; }

    constexpr void r(std::uint8_t v) noexcept { r_ = v; }
    constexpr void g(std::uint8_t v) noexcept { g_ = v; }
    constexpr void b(std::uint8_t v) noexcept { b_ = v; }

    /// Build from HSV. `h` in `[0, 360)` degrees (values outside are reduced
    /// modulo 360), `s` and `v` in `[0, 1]`.
    [[nodiscard]] static Color fromHSV(float h, float s, float v) noexcept;

    Color& operator+=(const Color& rhs) noexcept;
    Color& operator-=(const Color& rhs) noexcept;
    Color& operator*=(float factor) noexcept;

    [[nodiscard]] static constexpr Color black() noexcept { return {0, 0, 0}; }
    [[nodiscard]] static constexpr Color white() noexcept { return {255, 255, 255}; }
    [[nodiscard]] static constexpr Color red() noexcept { return {255, 0, 0}; }
    [[nodiscard]] static constexpr Color green() noexcept { return {0, 255, 0}; }
    [[nodiscard]] static constexpr Color blue() noexcept { return {0, 0, 255}; }

    [[nodiscard]] static Color random() noexcept;
    [[nodiscard]] static Color randomRed() noexcept;
    [[nodiscard]] static Color randomGreen() noexcept;
    [[nodiscard]] static Color randomBlue() noexcept;

private:
    std::uint8_t r_{};
    std::uint8_t g_{};
    std::uint8_t b_{};
};

[[nodiscard]] inline Color operator+(Color lhs, const Color& rhs) noexcept {
    lhs += rhs;
    return lhs;
}
[[nodiscard]] inline Color operator-(Color lhs, const Color& rhs) noexcept {
    lhs -= rhs;
    return lhs;
}
[[nodiscard]] inline Color operator*(Color lhs, float factor) noexcept {
    lhs *= factor;
    return lhs;
}

[[nodiscard]] constexpr bool operator==(const Color& lhs, const Color& rhs) noexcept {
    return lhs.r() == rhs.r() && lhs.g() == rhs.g() && lhs.b() == rhs.b();
}
[[nodiscard]] constexpr bool operator!=(const Color& lhs, const Color& rhs) noexcept {
    return !(lhs == rhs);
}

std::ostream& operator<<(std::ostream& out, const Color& c);

}  // namespace cube

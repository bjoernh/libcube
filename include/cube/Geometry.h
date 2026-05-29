#pragma once

#include <cstddef>
#include <cstdint>

namespace cube {

// ── Compile-time constants (spec §3.4) ─────────────────────────────────────
inline constexpr int CUBE_SIZE = 64;
inline constexpr int CUBE_MAX_INDEX = 63;
inline constexpr int CUBE_CENTER = 32;

inline constexpr int VIRTUAL_CUBE_SIZE = 66;
inline constexpr int VIRTUAL_CUBE_MIN_INDEX = 0;
inline constexpr int VIRTUAL_CUBE_MAX_INDEX = 65;
inline constexpr int VIRTUAL_CUBE_CENTER = 33;
inline constexpr int VIRTUAL_SURFACE_LOW = 0;
inline constexpr int VIRTUAL_SURFACE_HIGH = 65;
inline constexpr int VIRTUAL_INTERIOR_MIN = 1;
inline constexpr int VIRTUAL_INTERIOR_MAX = 64;

inline constexpr int FACE_COUNT = 6;

// ── 2D vectors ──────────────────────────────────────────────────────────────
template <typename T>
struct Vec2 {
    T x{};
    T y{};

    [[nodiscard]] constexpr T& operator[](std::size_t i) noexcept { return (i == 0U) ? x : y; }
    [[nodiscard]] constexpr const T& operator[](std::size_t i) const noexcept {
        return (i == 0U) ? x : y;
    }

    constexpr Vec2& operator+=(const Vec2& o) noexcept {
        x += o.x;
        y += o.y;
        return *this;
    }
    constexpr Vec2& operator-=(const Vec2& o) noexcept {
        x -= o.x;
        y -= o.y;
        return *this;
    }
};

template <typename T>
[[nodiscard]] constexpr bool operator==(const Vec2<T>& a, const Vec2<T>& b) noexcept {
    return a.x == b.x && a.y == b.y;
}
template <typename T>
[[nodiscard]] constexpr bool operator!=(const Vec2<T>& a, const Vec2<T>& b) noexcept {
    return !(a == b);
}
template <typename T>
[[nodiscard]] constexpr Vec2<T> operator+(const Vec2<T>& a, const Vec2<T>& b) noexcept {
    return {a.x + b.x, a.y + b.y};
}
template <typename T>
[[nodiscard]] constexpr Vec2<T> operator-(const Vec2<T>& a, const Vec2<T>& b) noexcept {
    return {a.x - b.x, a.y - b.y};
}
template <typename T, typename U>
[[nodiscard]] constexpr Vec2<T> operator*(const Vec2<T>& a, U s) noexcept {
    return {static_cast<T>(a.x * s), static_cast<T>(a.y * s)};
}

using Vec2i = Vec2<int>;
using Vec2f = Vec2<float>;

// ── 3D vectors ──────────────────────────────────────────────────────────────
template <typename T>
struct Vec3 {
    T x{};
    T y{};
    T z{};

    [[nodiscard]] constexpr T& operator[](std::size_t i) noexcept {
        if (i == 0U) {
            return x;
        }
        if (i == 1U) {
            return y;
        }
        return z;
    }
    [[nodiscard]] constexpr const T& operator[](std::size_t i) const noexcept {
        if (i == 0U) {
            return x;
        }
        if (i == 1U) {
            return y;
        }
        return z;
    }

    constexpr Vec3& operator+=(const Vec3& o) noexcept {
        x += o.x;
        y += o.y;
        z += o.z;
        return *this;
    }
    constexpr Vec3& operator-=(const Vec3& o) noexcept {
        x -= o.x;
        y -= o.y;
        z -= o.z;
        return *this;
    }
};

template <typename T>
[[nodiscard]] constexpr bool operator==(const Vec3<T>& a, const Vec3<T>& b) noexcept {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
template <typename T>
[[nodiscard]] constexpr bool operator!=(const Vec3<T>& a, const Vec3<T>& b) noexcept {
    return !(a == b);
}
template <typename T>
[[nodiscard]] constexpr Vec3<T> operator+(const Vec3<T>& a, const Vec3<T>& b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
template <typename T>
[[nodiscard]] constexpr Vec3<T> operator-(const Vec3<T>& a, const Vec3<T>& b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
template <typename T, typename U>
[[nodiscard]] constexpr Vec3<T> operator*(const Vec3<T>& a, U s) noexcept {
    return {static_cast<T>(a.x * s), static_cast<T>(a.y * s), static_cast<T>(a.z * s)};
}

using Vec3i = Vec3<int>;
using Vec3f = Vec3<float>;

// ── Face / edge / corner enums (spec §3.4) ─────────────────────────────────
enum class ScreenNumber : std::uint8_t {
    front = 0,
    right = 1,
    back = 2,
    left = 3,
    top = 4,
    bottom = 5,
    anyScreen
};

enum class EdgeNumber : std::uint8_t {
    frontRight,
    rightBack,
    backLeft,
    leftFront,
    topFront,
    topRight,
    topBack,
    topLeft,
    bottomFront,
    bottomRight,
    bottomBack,
    bottomLeft,
    anyEdge
};

enum class CornerNumber : std::uint8_t {
    frontRightTop,
    rightBackTop,
    backLeftTop,
    leftFrontTop,
    frontRightBottom,
    rightBackBottom,
    backLeftBottom,
    leftFrontBottom,
    anyCorner
};

[[nodiscard]] constexpr int faceIndex(ScreenNumber face) noexcept {
    return static_cast<int>(face);
}

}  // namespace cube

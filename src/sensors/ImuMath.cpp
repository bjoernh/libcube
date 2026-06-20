#include "ImuMath.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cube::detail {

namespace {
constexpr float kCubeHalf = 33.0F;  // cube spans 0..66, centred at 33
}  // namespace

Vec3f orientAccel(Vec3f raw, double xzDegrees) noexcept {
    const double r = xzDegrees * std::numbers::pi / 180.0;
    const double c = std::cos(r);
    const double s = std::sin(r);
    // Rotate the sensor (x, z) pair by `xzDegrees`, route the sensor's y axis onto
    // the cube's vertical, then negate. The accelerometer at rest reports specific
    // force (≈ +1 g pointing *up*, away from the desk), but apps expect the gravity
    // direction (down). Negating the routed reading yields a cube-frame vector that
    // points the way gravity pulls, so with the cube lying flat on a desk — the
    // reference orientation — voxel sand/water fall *toward the desk*.
    return Vec3f{
        static_cast<float>(-(static_cast<double>(raw.x) * c - static_cast<double>(raw.z) * s)),
        static_cast<float>(-(static_cast<double>(raw.x) * s + static_cast<double>(raw.z) * c)),
        -raw.y,
    };
}

Vec3i cubeAccIntersect(Vec3f accel) noexcept {
    const float maxAbs =
        std::max({std::fabs(accel.x), std::fabs(accel.y), std::fabs(accel.z)});
    if (maxAbs <= 0.0F) {
        return Vec3i{static_cast<int>(kCubeHalf), static_cast<int>(kCubeHalf),
                     static_cast<int>(kCubeHalf)};
    }
    const float k = kCubeHalf / maxAbs;
    return Vec3i{
        static_cast<int>(accel.x * k) + static_cast<int>(kCubeHalf),
        static_cast<int>(accel.y * k) + static_cast<int>(kCubeHalf),
        static_cast<int>(accel.z * k) + static_cast<int>(kCubeHalf),
    };
}

}  // namespace cube::detail

#pragma once

#include <cube/Geometry.h>

namespace cube {

/// Lightweight handle. On macOS or when the runtime is not bound, always
/// reports `isAvailable() == false` and returns zero vectors.
class Imu {
public:
    Imu() noexcept = default;

    [[nodiscard]] bool isAvailable() const noexcept;
    [[nodiscard]] Vec3f acceleration() const noexcept;
    [[nodiscard]] Vec3f gyroscope() const noexcept;
    [[nodiscard]] Vec3i cubeAccIntersect() const noexcept;
};

}  // namespace cube

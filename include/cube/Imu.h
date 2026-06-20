#pragma once

#include <cube/Geometry.h>

namespace cube {

/// Lightweight handle. On macOS or when the runtime is not bound, always
/// reports `isAvailable() == false` and returns zero vectors.
class Imu {
public:
    Imu() noexcept = default;

    [[nodiscard]] bool isAvailable() const noexcept;
    /// Orientation-corrected acceleration in g-units, pointing along **gravity
    /// (down)**: with the cube flat on a desk (the reference orientation) it
    /// points toward the desk. Apps can use it directly as a "down" vector.
    [[nodiscard]] Vec3f acceleration() const noexcept;
    [[nodiscard]] Vec3f gyroscope() const noexcept;
    [[nodiscard]] Vec3i cubeAccIntersect() const noexcept;
};

}  // namespace cube

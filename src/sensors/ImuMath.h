#pragma once

#include <cube/Geometry.h>

namespace cube::detail {

// Pure IMU geometry, factored out of the IIO reader for testing. Mirrors the
// legacy matrixserver Mpu6050 behaviour (45° default).

/// Orientation correction: rotate the (x, z) accelerometer components by
/// `xzDegrees` and route the sensor's y axis to the cube's vertical (z). At 0°
/// this is the identity axis remap (x, y, z) → (x, z, y); the 45° default
/// matches Mpu6050.cpp.
[[nodiscard]] Vec3f orientAccel(Vec3f raw, double xzDegrees) noexcept;

/// Voxel the acceleration vector points at: normalise by the dominant
/// component, scale to ±33 and centre on (33, 33, 33) — a 0..66 cube. A zero
/// vector maps to the centre.
[[nodiscard]] Vec3i cubeAccIntersect(Vec3f accel) noexcept;

}  // namespace cube::detail

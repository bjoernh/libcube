#pragma once

#include <cube/Geometry.h>

namespace cube::detail {

// Pure IMU geometry, factored out of the IIO reader for testing. Builds on the
// legacy matrixserver Mpu6050 axis routing (45° default).

/// Orientation correction: rotate the (x, z) accelerometer components by
/// `xzDegrees`, route the sensor's y axis to the cube's vertical (z), and negate
/// so the result points along **gravity (down)** rather than the raw specific
/// force (which points *up* at rest). At 0° this is (x, y, z) → (−x, −z, −y); the
/// 45° default matches the Mpu6050.cpp routing. The negation makes the cube lying
/// flat on a desk the reference orientation: apps reading `cube::Imu::acceleration()`
/// (e.g. voxel sand/water) see "down" toward the desk.
[[nodiscard]] Vec3f orientAccel(Vec3f raw, double xzDegrees) noexcept;

/// Voxel the acceleration vector points at: normalise by the dominant
/// component, scale to ±33 and centre on (33, 33, 33) — a 0..66 cube. A zero
/// vector maps to the centre.
[[nodiscard]] Vec3i cubeAccIntersect(Vec3f accel) noexcept;

}  // namespace cube::detail

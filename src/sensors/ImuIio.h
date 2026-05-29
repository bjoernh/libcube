#pragma once

#include <cube/Geometry.h>

#include <optional>
#include <string>
#include <string_view>

namespace cube::detail {

// Linux industrial-I/O (IIO) accelerometer/gyro reader. Path-injectable so it
// can be tested against a fake /sys tree. Channel names are the standard Linux
// IIO ABI (in_accel_{x,y,z}_raw + in_accel_scale, in_anglvel_* likewise).

/// First "iio:device*" directory under `base` that exposes an accelerometer,
/// or nullopt if none. Never throws.
[[nodiscard]] std::optional<std::string> findIioAccelDevice(std::string_view base);

/// Read the accelerometer as g (raw·scale / 9.80665; falls back to the ±2g
/// MPU6050 divisor when no scale attribute is present). Missing channels read 0.
[[nodiscard]] Vec3f readIioAccelG(std::string_view deviceDir);

/// Read the gyroscope (raw·scale, rad/s; legacy 1/131 deg/s fallback).
[[nodiscard]] Vec3f readIioGyro(std::string_view deviceDir);

}  // namespace cube::detail

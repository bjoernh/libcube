// Linux IIO-backed Imu. On non-Linux platforms the stub in StubSensors.cpp is
// used instead (isAvailable() == false).

#include "ImuIio.h"
#include "ImuMath.h"

#include <cube/Imu.h>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace cube::detail {

namespace {

namespace fs = std::filesystem;

constexpr double kGravity = 9.80665;     // m/s² per g
constexpr double kMpuAccelDiv = 16384.0;  // ±2g raw LSB/g
constexpr double kMpuGyroDiv = 131.0;     // raw LSB per deg/s
constexpr double kDefaultXzDeg = 45.0;    // Mpu6050.cpp parity

[[nodiscard]] std::optional<double> readDouble(const fs::path& path) {
    std::ifstream file{path};
    double value{};
    if (file && (file >> value)) {
        return value;
    }
    return std::nullopt;
}

[[nodiscard]] double readXzDegrees() {
    const char* env = std::getenv("CUBE_IMU_XZ_DEG");
    if (env == nullptr || env[0] == '\0') {
        return kDefaultXzDeg;
    }
    char* end = nullptr;
    const double v = std::strtod(env, &end);
    return end == env ? kDefaultXzDeg : v;
}

}  // namespace

std::optional<std::string> findIioAccelDevice(std::string_view base) {
    std::error_code ec;
    const fs::directory_iterator end;
    for (fs::directory_iterator it{fs::path{base}, ec}; !ec && it != end; it.increment(ec)) {
        const fs::path& dir = it->path();
        if (dir.filename().string().starts_with("iio:device") &&
            fs::exists(dir / "in_accel_x_raw", ec)) {
            return dir.string();
        }
    }
    return std::nullopt;
}

Vec3f readIioAccelG(std::string_view deviceDir) {
    const fs::path dir{deviceDir};
    const std::optional<double> scale = readDouble(dir / "in_accel_scale");
    const auto toG = [&](const char* attr) -> float {
        const double raw = readDouble(dir / attr).value_or(0.0);
        return static_cast<float>(scale.has_value() ? raw * *scale / kGravity
                                                     : raw / kMpuAccelDiv);
    };
    return Vec3f{toG("in_accel_x_raw"), toG("in_accel_y_raw"), toG("in_accel_z_raw")};
}

Vec3f readIioGyro(std::string_view deviceDir) {
    const fs::path dir{deviceDir};
    const std::optional<double> scale = readDouble(dir / "in_anglvel_scale");
    const auto read = [&](const char* attr) -> float {
        const double raw = readDouble(dir / attr).value_or(0.0);
        return static_cast<float>(scale.has_value() ? raw * *scale : raw / kMpuGyroDiv);
    };
    return Vec3f{read("in_anglvel_x_raw"), read("in_anglvel_y_raw"), read("in_anglvel_z_raw")};
}

namespace {

// Process-global IMU: locates the device once and reads it on demand.
class ImuSource {
public:
    static ImuSource& instance() {
        static ImuSource src;
        return src;
    }

    [[nodiscard]] bool available() const { return device_.has_value(); }
    [[nodiscard]] Vec3f acceleration() const {
        if (!device_) {
            return {};
        }
        return orientAccel(readIioAccelG(*device_), xzDegrees_);
    }
    [[nodiscard]] Vec3f gyroscope() const {
        return device_ ? readIioGyro(*device_) : Vec3f{};
    }
    [[nodiscard]] Vec3i intersect() const { return cubeAccIntersect(acceleration()); }

private:
    ImuSource()
        : device_(findIioAccelDevice("/sys/bus/iio/devices")), xzDegrees_(readXzDegrees()) {}

    std::optional<std::string> device_;
    double xzDegrees_;
};

}  // namespace

}  // namespace cube::detail

namespace cube {

// These read the process-global ImuSource, not `this`, but are public instance
// API and cannot be static.
// NOLINTBEGIN(readability-convert-member-functions-to-static)
bool Imu::isAvailable() const noexcept { return detail::ImuSource::instance().available(); }
Vec3f Imu::acceleration() const noexcept { return detail::ImuSource::instance().acceleration(); }
Vec3f Imu::gyroscope() const noexcept { return detail::ImuSource::instance().gyroscope(); }
Vec3i Imu::cubeAccIntersect() const noexcept { return detail::ImuSource::instance().intersect(); }
// NOLINTEND(readability-convert-member-functions-to-static)

}  // namespace cube

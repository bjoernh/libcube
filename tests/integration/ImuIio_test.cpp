// Wave A — Linux IIO accelerometer reader, driven against a fake /sys tree.

#include "sensors/ImuIio.h"

#include <cube/Geometry.h>

#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

namespace fs = std::filesystem;

// RAII fake "/sys/bus/iio/devices" tree with one accelerometer device.
class FakeIioTree {
public:
    FakeIioTree() {
        std::array<char, 40> tmpl{};
        const std::string pattern = "/tmp/cube-iio-XXXXXX";
        std::memcpy(tmpl.data(), pattern.c_str(), pattern.size() + 1);
        base_ = ::mkdtemp(tmpl.data());
        dev_ = fs::path{base_} / "iio:device0";
        fs::create_directories(dev_);
    }
    FakeIioTree(const FakeIioTree&) = delete;
    FakeIioTree& operator=(const FakeIioTree&) = delete;
    FakeIioTree(FakeIioTree&&) = delete;
    FakeIioTree& operator=(FakeIioTree&&) = delete;
    ~FakeIioTree() {
        std::error_code ec;
        fs::remove_all(base_, ec);
    }

    void write(const std::string& attr, const std::string& value) const {
        std::ofstream f{dev_ / attr};
        f << value;
    }

    [[nodiscard]] const std::string& base() const { return base_; }
    [[nodiscard]] std::string dev() const { return dev_.string(); }

private:
    std::string base_;
    fs::path dev_;
};

TEST(ImuIio, findsAccelDevice) {
    const FakeIioTree tree;
    tree.write("in_accel_x_raw", "0");
    const auto found = cube::detail::findIioAccelDevice(tree.base());
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(*found, tree.dev());
}

TEST(ImuIio, noDeviceWhenNoAccel) {
    const FakeIioTree tree;  // device dir exists but has no in_accel_x_raw
    EXPECT_FALSE(cube::detail::findIioAccelDevice(tree.base()).has_value());
    EXPECT_FALSE(cube::detail::findIioAccelDevice("/nonexistent/path").has_value());
}

TEST(ImuIio, readsAccelInG) {
    const FakeIioTree tree;
    // scale == g, so raw values read back directly as g.
    tree.write("in_accel_scale", "9.80665");
    tree.write("in_accel_x_raw", "1");
    tree.write("in_accel_y_raw", "-2");
    tree.write("in_accel_z_raw", "0");
    const cube::Vec3f a = cube::detail::readIioAccelG(tree.dev());
    EXPECT_NEAR(a.x, 1.0F, 1e-4F);
    EXPECT_NEAR(a.y, -2.0F, 1e-4F);
    EXPECT_NEAR(a.z, 0.0F, 1e-4F);
}

TEST(ImuIio, missingScaleFallsBackToMpuDivisor) {
    const FakeIioTree tree;
    tree.write("in_accel_x_raw", "16384");  // == 1g on the ±2g MPU6050 scale
    const cube::Vec3f a = cube::detail::readIioAccelG(tree.dev());
    EXPECT_NEAR(a.x, 1.0F, 1e-3F);
}

}  // namespace

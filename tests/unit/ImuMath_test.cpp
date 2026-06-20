// Wave A — pure IMU geometry (orientation remap + cube intersection).

#include "sensors/ImuMath.h"

#include <cube/Geometry.h>

#include <gtest/gtest.h>

#include <cmath>

namespace {

using cube::Vec3f;
using cube::Vec3i;
using cube::detail::cubeAccIntersect;
using cube::detail::orientAccel;

TEST(ImuMath, zeroDegreesRemapsAxes) {
    // At 0° the routing is (x, y, z) -> (x, z, y), then negated so the result
    // points along gravity (down) rather than the raw specific force (up):
    // (x, y, z) -> (-x, -z, -y).
    const Vec3f out = orientAccel(Vec3f{1.0F, 2.0F, 3.0F}, 0.0);
    EXPECT_FLOAT_EQ(out.x, -1.0F);
    EXPECT_FLOAT_EQ(out.y, -3.0F);
    EXPECT_FLOAT_EQ(out.z, -2.0F);
}

TEST(ImuMath, fortyFiveDegreesRotatesXZ) {
    const Vec3f out = orientAccel(Vec3f{1.0F, 0.0F, 1.0F}, 45.0);
    EXPECT_NEAR(out.x, 0.0F, 1e-5F);          // -(1·cos45 − 1·sin45)
    EXPECT_NEAR(out.y, -1.41421356F, 1e-5F);  // -(1·sin45 + 1·cos45)
    EXPECT_NEAR(out.z, 0.0F, 1e-5F);          // -(sensor y = 0)
}

TEST(ImuMath, pointsAlongGravityNotSpecificForce) {
    // The orientation fix: at rest the accelerometer reports specific force
    // (≈ +1 g pointing *up*); orientAccel must return the gravity (down)
    // direction — the negation of the routed reading — so that apps reading it
    // as a "down" vector (e.g. voxel sand/water) fall toward the desk at the
    // reference orientation. Routed reading and corrected reading must oppose.
    const Vec3f raw{0.3F, 0.7F, -0.5F};
    for (const double deg : {0.0, 45.0, 90.0, -30.0}) {
        const double r = deg * 3.14159265358979323846 / 180.0;
        const float c = static_cast<float>(std::cos(r));
        const float s = static_cast<float>(std::sin(r));
        const Vec3f out = orientAccel(raw, deg);
        // Inverse of the (negated) routing recovers +raw: x and z from the xz
        // rotation, y from the vertical routing.
        const float routedX = raw.x * c - raw.z * s;
        const float routedZ = raw.x * s + raw.z * c;
        EXPECT_NEAR(out.x, -routedX, 1e-5F);
        EXPECT_NEAR(out.y, -routedZ, 1e-5F);
        EXPECT_NEAR(out.z, -raw.y, 1e-5F);
    }
}

TEST(ImuMath, intersectCentreForZero) {
    EXPECT_EQ(cubeAccIntersect(Vec3f{0.0F, 0.0F, 0.0F}), (Vec3i{33, 33, 33}));
}

TEST(ImuMath, intersectDominantAxisHitsFace) {
    EXPECT_EQ(cubeAccIntersect(Vec3f{1.0F, 0.0F, 0.0F}), (Vec3i{66, 33, 33}));
    EXPECT_EQ(cubeAccIntersect(Vec3f{0.0F, -1.0F, 0.0F}), (Vec3i{33, 0, 33}));
}

TEST(ImuMath, intersectScalesByDominantComponent) {
    // maxAbs = 1.0, so x scales 0.5·33 = 16 (truncated) + 33.
    EXPECT_EQ(cubeAccIntersect(Vec3f{0.5F, -1.0F, 0.0F}), (Vec3i{49, 0, 33}));
}

}  // namespace

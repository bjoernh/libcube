// Wave A — pure IMU geometry (orientation remap + cube intersection).

#include "sensors/ImuMath.h"

#include <cube/Geometry.h>

#include <gtest/gtest.h>

namespace {

using cube::Vec3f;
using cube::Vec3i;
using cube::detail::cubeAccIntersect;
using cube::detail::orientAccel;

TEST(ImuMath, zeroDegreesRemapsAxes) {
    // At 0° the legacy transform is the identity rotation but still routes the
    // sensor's y to the cube's vertical (z): (x, y, z) -> (x, z, y).
    const Vec3f out = orientAccel(Vec3f{1.0F, 2.0F, 3.0F}, 0.0);
    EXPECT_FLOAT_EQ(out.x, 1.0F);
    EXPECT_FLOAT_EQ(out.y, 3.0F);
    EXPECT_FLOAT_EQ(out.z, 2.0F);
}

TEST(ImuMath, fortyFiveDegreesRotatesXZ) {
    const Vec3f out = orientAccel(Vec3f{1.0F, 0.0F, 1.0F}, 45.0);
    EXPECT_NEAR(out.x, 0.0F, 1e-5F);       // 1·cos45 − 1·sin45
    EXPECT_NEAR(out.y, 1.41421356F, 1e-5F);  // 1·sin45 + 1·cos45
    EXPECT_NEAR(out.z, 0.0F, 1e-5F);       // sensor y = 0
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

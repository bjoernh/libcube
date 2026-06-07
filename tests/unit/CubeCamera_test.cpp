// Pure orbit-camera state for the SDL cube simulator (no GL/SDL needed).

#include "backend/cube_sim/CubeCamera.h"

#include <gtest/gtest.h>

namespace {

using cube::detail::CubeCamera;

constexpr float kTol = 1e-3F;

TEST(CubeCamera, defaultsOnConstruction) {
    const CubeCamera cam;
    EXPECT_FLOAT_EQ(cam.yaw(), CubeCamera::kDefaultYaw);
    EXPECT_FLOAT_EQ(cam.pitch(), CubeCamera::kDefaultPitch);
    EXPECT_FLOAT_EQ(cam.distance(), CubeCamera::kDefaultDistance);
}

TEST(CubeCamera, dragAccumulatesYawAndPitch) {
    CubeCamera cam;
    cam.drag(10.0F, 10.0F);  // +10 px each → +4° each at 0.4°/px
    EXPECT_NEAR(cam.yaw(), 34.0F, kTol);
    EXPECT_NEAR(cam.pitch(), 29.0F, kTol);

    cam.drag(5.0F, -5.0F);  // +2° yaw, −2° pitch
    EXPECT_NEAR(cam.yaw(), 36.0F, kTol);
    EXPECT_NEAR(cam.pitch(), 27.0F, kTol);
}

TEST(CubeCamera, pitchClampsToRange) {
    CubeCamera up;
    up.drag(0.0F, 100000.0F);
    EXPECT_FLOAT_EQ(up.pitch(), CubeCamera::kMaxPitch);

    CubeCamera down;
    down.drag(0.0F, -100000.0F);
    EXPECT_FLOAT_EQ(down.pitch(), CubeCamera::kMinPitch);
}

TEST(CubeCamera, yawWrapsIntoZeroTo360) {
    CubeCamera over;
    over.drag(850.0F, 0.0F);  // +340° → 370° → wraps to 10°
    EXPECT_NEAR(over.yaw(), 10.0F, kTol);
    EXPECT_GE(over.yaw(), 0.0F);
    EXPECT_LT(over.yaw(), 360.0F);

    CubeCamera under;
    under.drag(-100.0F, 0.0F);  // −40° → −10° → wraps to 350°
    EXPECT_NEAR(under.yaw(), 350.0F, kTol);
    EXPECT_GE(under.yaw(), 0.0F);
    EXPECT_LT(under.yaw(), 360.0F);
}

TEST(CubeCamera, zoomAdjustsAndClampsDistance) {
    CubeCamera cam;
    cam.zoom(1.0F);  // zoom in: 4.0 − 0.5
    EXPECT_NEAR(cam.distance(), 3.5F, kTol);
    cam.zoom(-1.0F);  // zoom out back to 4.0
    EXPECT_NEAR(cam.distance(), 4.0F, kTol);

    cam.zoom(100000.0F);
    EXPECT_FLOAT_EQ(cam.distance(), CubeCamera::kMinDistance);
    cam.zoom(-100000.0F);
    EXPECT_FLOAT_EQ(cam.distance(), CubeCamera::kMaxDistance);
}

TEST(CubeCamera, resetRestoresDefaults) {
    CubeCamera cam;
    cam.drag(123.0F, 45.0F);
    cam.zoom(3.0F);
    cam.reset();
    EXPECT_FLOAT_EQ(cam.yaw(), CubeCamera::kDefaultYaw);
    EXPECT_FLOAT_EQ(cam.pitch(), CubeCamera::kDefaultPitch);
    EXPECT_FLOAT_EQ(cam.distance(), CubeCamera::kDefaultDistance);
}

}  // namespace

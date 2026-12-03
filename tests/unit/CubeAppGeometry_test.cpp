#include <cube/CubeApp.h>

#include <gtest/gtest.h>

#include <optional>
#include <tuple>

namespace {

class TestApp : public cube::CubeApp {
public:
    TestApp() : cube::CubeApp("test", 40) {}
    bool loop() override { return true; }
    using cube::CubeApp::screen;
};

// Reference model of the classic matrixserver `CubeApplication::setPixel3D`
// face-priority rule that libcube stays API-compatible with. Each voxel that lands on a face
// returns (face_index, face_local_x, face_local_y). Voxels that match no rule
// return std::nullopt — those are interior voxels with no pixel.
[[nodiscard]] std::optional<std::tuple<int, int, int>> legacyMap(int x, int y, int z) {
    constexpr int kMax = cube::VIRTUAL_CUBE_MAX_INDEX;
    if (y == 0)    { return std::tuple{0, x - 1, z - 1}; }
    if (x == kMax) { return std::tuple{1, y - 1, z - 1}; }
    if (y == kMax) { return std::tuple{2, kMax - x - 1, z - 1}; }
    if (x == 0)    { return std::tuple{3, kMax - y - 1, z - 1}; }
    if (z == 0)    { return std::tuple{4, x - 1, kMax - y - 1}; }
    if (z == kMax) { return std::tuple{5, x - 1, y - 1}; }
    return std::nullopt;
}

constexpr cube::Color kProbe{42, 123, 200};

TEST(CubeAppFaceMap, exhaustiveLegacyEquivalence) {
    constexpr int kMax = cube::VIRTUAL_CUBE_MAX_INDEX;
    constexpr std::array<cube::ScreenNumber, 6> kFaces = {
        cube::ScreenNumber::front,
        cube::ScreenNumber::right,
        cube::ScreenNumber::back,
        cube::ScreenNumber::left,
        cube::ScreenNumber::top,
        cube::ScreenNumber::bottom,
    };

    // One app reused across iterations; clear() before each setPixel3D.
    TestApp app;
    int surface_hits = 0;
    int dropped_corner_rows = 0;

    for (int z = 0; z <= kMax; ++z) {
        for (int y = 0; y <= kMax; ++y) {
            for (int x = 0; x <= kMax; ++x) {
                const auto expected = legacyMap(x, y, z);
                if (!expected.has_value()) {
                    continue;  // interior voxel — covered by the dedicated test below
                }
                app.clear();
                app.setPixel3D(x, y, z, kProbe);

                const auto [face_idx, fx, fy] = *expected;
                const cube::ScreenNumber face = kFaces[static_cast<std::size_t>(face_idx)];
                if (!cube::Screen::inBounds(fx, fy)) {
                    ++dropped_corner_rows;
                    continue;  // legacy: Screen silently drops -1 rows on the corner edge
                }
                ++surface_hits;
                ASSERT_EQ(app.screen(face).getPixel(fx, fy), kProbe)
                    << "voxel (" << x << "," << y << "," << z << ") → face " << face_idx
                    << " local (" << fx << "," << fy << ")";
            }
        }
    }
    EXPECT_GT(surface_hits, 0);
    EXPECT_GT(dropped_corner_rows, 0);
}

TEST(CubeAppFaceMap, interiorVoxelsLightNothing) {
    constexpr std::array<cube::ScreenNumber, 6> kFaces = {
        cube::ScreenNumber::front,
        cube::ScreenNumber::right,
        cube::ScreenNumber::back,
        cube::ScreenNumber::left,
        cube::ScreenNumber::top,
        cube::ScreenNumber::bottom,
    };
    for (const int x : {1, 33, 64}) {
        for (const int y : {1, 33, 64}) {
            for (const int z : {1, 33, 64}) {
                TestApp app;
                app.setPixel3D(x, y, z, kProbe);
                for (auto face : kFaces) {
                    for (int fy = 0; fy < cube::Screen::kSize; ++fy) {
                        for (int fx = 0; fx < cube::Screen::kSize; ++fx) {
                            ASSERT_EQ(app.screen(face).getPixel(fx, fy), cube::Color::black())
                                << "interior voxel (" << x << "," << y << "," << z
                                << ") drew on face " << static_cast<int>(face);
                        }
                    }
                }
            }
        }
    }
}

TEST(CubeAppFaceMap, getPointOnScreenMatchesLegacy) {
    // Pick the centre of each face (face-local 32, 32) and verify the
    // corresponding virtual voxel matches the legacy `getPointOnScreen` formula.
    using SN = cube::ScreenNumber;
    constexpr int kMax = cube::VIRTUAL_CUBE_MAX_INDEX;
    EXPECT_EQ(cube::CubeApp::getPointOnScreen(SN::front,  cube::Vec2i{32, 32}), cube::Vec3i(33, 0, 33));
    EXPECT_EQ(cube::CubeApp::getPointOnScreen(SN::right,  cube::Vec2i{32, 32}),
              cube::Vec3i(kMax, 33, 33));
    EXPECT_EQ(cube::CubeApp::getPointOnScreen(SN::back,   cube::Vec2i{32, 32}),
              cube::Vec3i(kMax - 33, kMax, 33));
    EXPECT_EQ(cube::CubeApp::getPointOnScreen(SN::left,   cube::Vec2i{32, 32}),
              cube::Vec3i(0, kMax - 33, 33));
    EXPECT_EQ(cube::CubeApp::getPointOnScreen(SN::top,    cube::Vec2i{32, 32}),
              cube::Vec3i(33, kMax - 33, 0));
    EXPECT_EQ(cube::CubeApp::getPointOnScreen(SN::bottom, cube::Vec2i{32, 32}),
              cube::Vec3i(33, 33, kMax));
}

TEST(CubeAppFaceMap, getPointOnScreenAnyScreenReturnsOrigin) {
    EXPECT_EQ(cube::CubeApp::getPointOnScreen(cube::ScreenNumber::anyScreen, cube::Vec2i{0, 0}),
              cube::Vec3i{});
}

TEST(CubeAppGeometry, getScreenNumberPriority) {
    constexpr int kMax = cube::VIRTUAL_CUBE_MAX_INDEX;
    // Legacy priority: x==0 > x==kMax > y==0 > y==kMax > z==0 > z==kMax.
    EXPECT_EQ(cube::CubeApp::getScreenNumber({0, 0, 0}),       cube::ScreenNumber::left);
    EXPECT_EQ(cube::CubeApp::getScreenNumber({kMax, 0, 0}),    cube::ScreenNumber::right);
    EXPECT_EQ(cube::CubeApp::getScreenNumber({10, 0, 0}),      cube::ScreenNumber::front);
    EXPECT_EQ(cube::CubeApp::getScreenNumber({10, kMax, 10}),  cube::ScreenNumber::back);
    EXPECT_EQ(cube::CubeApp::getScreenNumber({10, 10, 0}),     cube::ScreenNumber::top);
    EXPECT_EQ(cube::CubeApp::getScreenNumber({10, 10, kMax}),  cube::ScreenNumber::bottom);
    EXPECT_EQ(cube::CubeApp::getScreenNumber({10, 10, 10}),    cube::ScreenNumber::anyScreen);
    EXPECT_FALSE(cube::CubeApp::isOnSurface({10, 10, 10}));
    EXPECT_TRUE(cube::CubeApp::isOnSurface({0, 10, 10}));
}

TEST(CubeAppGeometry, edgesAndCorners) {
    constexpr int kMax = cube::VIRTUAL_CUBE_MAX_INDEX;
    EXPECT_EQ(cube::CubeApp::getEdgeNumber({kMax, 0, 30}), cube::EdgeNumber::frontRight);
    EXPECT_EQ(cube::CubeApp::getEdgeNumber({kMax, kMax, 30}), cube::EdgeNumber::rightBack);
    EXPECT_EQ(cube::CubeApp::getEdgeNumber({30, 30, 30}), cube::EdgeNumber::anyEdge);
    EXPECT_TRUE(cube::CubeApp::isOnEdge({kMax, 0, 30}));
    EXPECT_FALSE(cube::CubeApp::isOnEdge({30, 30, 30}));

    EXPECT_EQ(cube::CubeApp::getCornerNumber({kMax, 0, 0}), cube::CornerNumber::frontRightTop);
    EXPECT_EQ(cube::CubeApp::getCornerNumber({0, 0, 0}), cube::CornerNumber::leftFrontTop);
    EXPECT_EQ(cube::CubeApp::getCornerNumber({0, 0, kMax}), cube::CornerNumber::leftFrontBottom);
    EXPECT_EQ(cube::CubeApp::getCornerNumber({30, 30, 30}), cube::CornerNumber::anyCorner);
    EXPECT_TRUE(cube::CubeApp::isOnCorner({kMax, 0, 0}));
    EXPECT_FALSE(cube::CubeApp::isOnCorner({30, 30, 30}));
}

TEST(CubeAppGeometry, randomPointOnSpecificFaceStaysOnFace) {
    using SN = cube::ScreenNumber;
    constexpr int kMax = cube::VIRTUAL_CUBE_MAX_INDEX;
    for (int i = 0; i < 32; ++i) {
        EXPECT_EQ(cube::CubeApp::getRandomPointOnScreen(SN::front).y, 0);
        EXPECT_EQ(cube::CubeApp::getRandomPointOnScreen(SN::back).y, kMax);
        EXPECT_EQ(cube::CubeApp::getRandomPointOnScreen(SN::left).x, 0);
        EXPECT_EQ(cube::CubeApp::getRandomPointOnScreen(SN::right).x, kMax);
        EXPECT_EQ(cube::CubeApp::getRandomPointOnScreen(SN::top).z, 0);
        EXPECT_EQ(cube::CubeApp::getRandomPointOnScreen(SN::bottom).z, kMax);
    }
}

}  // namespace

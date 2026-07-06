#include <cube/CubeApp.h>
#include <cube/Surface2D.h>

#include <gtest/gtest.h>

#include <cstdlib>
#include <set>
#include <vector>

namespace {

using cube::Color;
using cube::CubeApp;
using cube::FacePixel;
using cube::Screen;
using cube::ScreenNumber;
using cube::Surface2D;
using cube::SurfaceMapping;
using cube::Vec2i;

constexpr int kFace = cube::CUBE_SIZE;

struct ScreenSet {
    std::array<Screen, static_cast<std::size_t>(cube::FACE_COUNT)> store;
    Surface2D::Screens ptrs{};
    ScreenSet() {
        for (std::size_t i = 0; i < store.size(); i++) {
            ptrs[i] = &store[i];
        }
    }
};

int manhattan3D(const cube::Vec3i& a, const cube::Vec3i& b) {
    return std::abs(a.x - b.x) + std::abs(a.y - b.y) + std::abs(a.z - b.z);
}

TEST(Surface2D, canvasSizePerMapping) {
    EXPECT_EQ((Surface2D{SurfaceMapping::sixFaces}.size()), (Vec2i{384, 64}));
    EXPECT_EQ((Surface2D{SurfaceMapping::ringCaps}.size()), (Vec2i{256, 128}));
    EXPECT_EQ((Surface2D{SurfaceMapping::ringPolar}.size()), (Vec2i{256, 128}));
}

// The ring's whole point: walking canvas x crosses every face seam without a
// jump. Verified against the 3D geometry — horizontally adjacent canvas
// pixels must land on 3D-adjacent surface voxels, including at x 255→0.
TEST(Surface2D, ringRowsAreSeamless) {
    const Surface2D surface{SurfaceMapping::ringCaps};
    for (int y : {0, 31, 63}) {
        for (int x = 0; x < 256; x++) {
            const auto a = surface.resolve({x, y});
            const auto b = surface.resolve({(x + 1) % 256, y});
            ASSERT_TRUE(a && b);
            const auto pa = CubeApp::getPointOnScreen(a->face, a->pos);
            const auto pb = CubeApp::getPointOnScreen(b->face, b->pos);
            EXPECT_LE(manhattan3D(pa, pb), 2) << "seam jump at x=" << x << " y=" << y;
        }
    }
}

TEST(Surface2D, sixFacesIsBijective) {
    const Surface2D surface{SurfaceMapping::sixFaces};
    std::set<std::tuple<int, int, int>> seen;
    for (int y = 0; y < surface.size().y; y++) {
        for (int x = 0; x < surface.size().x; x++) {
            const auto fp = surface.resolve({x, y});
            ASSERT_TRUE(fp);
            seen.insert({cube::faceIndex(fp->face), fp->pos.x, fp->pos.y});
        }
    }
    EXPECT_EQ(seen.size(), 6U * kFace * kFace);
}

TEST(Surface2D, ringCapsCoversRingAndCapsOnce) {
    const Surface2D surface{SurfaceMapping::ringCaps};
    std::set<std::tuple<int, int, int>> seen;
    int resolved = 0;
    for (int y = 0; y < surface.size().y; y++) {
        for (int x = 0; x < surface.size().x; x++) {
            const auto fp = surface.resolve({x, y});
            if (!fp) {
                continue;
            }
            resolved++;
            seen.insert({cube::faceIndex(fp->face), fp->pos.x, fp->pos.y});
        }
    }
    EXPECT_EQ(resolved, 6 * kFace * kFace);          // every face pixel reached...
    EXPECT_EQ(seen.size(), 6U * kFace * kFace);      // ...exactly once
    // the spare area right of the caps is unused
    EXPECT_FALSE(surface.resolve({2 * kFace, kFace}));
    EXPECT_FALSE(surface.resolve({255, 127}));
}

TEST(Surface2D, resolveRejectsOutOfRange) {
    const Surface2D surface{SurfaceMapping::ringCaps};
    EXPECT_FALSE(surface.resolve({-1, 0}));
    EXPECT_FALSE(surface.resolve({0, -1}));
    EXPECT_FALSE(surface.resolve({256, 0}));
    EXPECT_FALSE(surface.resolve({0, 128}));
}

TEST(Surface2D, setPixelWritesTheResolvedScreen) {
    ScreenSet screens;
    const Surface2D surface{SurfaceMapping::ringCaps};
    const Color red{255, 0, 0};
    surface.setPixel(screens.ptrs, {70, 10}, red);            // right face (6,10)
    EXPECT_EQ(screens.store[1].getPixel(6, 10), red);
    surface.setPixel(screens.ptrs, {10, 70}, red);            // top face (10,6)
    EXPECT_EQ(screens.store[4].getPixel(10, 6), red);
    surface.setPixel(screens.ptrs, {200, 100}, red);          // unused area: no-op
}

TEST(Surface2D, blitFillsRingAndCaps) {
    ScreenSet screens;
    const Surface2D surface{SurfaceMapping::ringCaps};
    std::vector<std::uint32_t> canvas(std::size_t{256} * 128);
    for (std::size_t y = 0; y < 128; y++) {
        for (std::size_t x = 0; x < 256; x++) {
            canvas[(y * 256) + x] =
                (static_cast<std::uint32_t>(x) << 16) | static_cast<std::uint32_t>(y);
        }
    }
    surface.blit(screens.ptrs, canvas.data(), 256);
    // ring: back face pixel (5,7) sits at canvas (2*64+5, 7)
    EXPECT_EQ(screens.store[2].getPixel(5, 7), (Color{2 * 64 + 5, 0, 7}));
    // caps: bottom face pixel (3,9) sits at canvas (64+3, 64+9)
    EXPECT_EQ(screens.store[5].getPixel(3, 9), (Color{64 + 3, 0, 64 + 9}));  // NOLINT
}

// ringPolar: the cap region's y axis is the radius. Painting the region's
// innermost row blue and rim row red must land blue at the cap centre and
// red at the rim (edge midpoints), on both caps.
TEST(Surface2D, polarCapsMapRadiusOntoRegionRows) {
    ScreenSet screens;
    const Surface2D surface{SurfaceMapping::ringPolar};
    const Color red{255, 0, 0};
    const Color blue{0, 0, 255};
    std::vector<std::uint32_t> canvas(std::size_t{256} * 128, 0U);
    for (int x = 0; x < 128; x++) {
        // no face pixel sits exactly on the centre (64 is even), so the
        // innermost pixels land on region rows 64-65 — paint both
        canvas[(std::size_t{64} * 256) + static_cast<std::size_t>(x)] = 0x0000FFU;  // centre rows
        canvas[(std::size_t{65} * 256) + static_cast<std::size_t>(x)] = 0x0000FFU;
        canvas[(std::size_t{127} * 256) + static_cast<std::size_t>(x)] = 0xFF0000U;  // rim row
    }
    surface.blit(screens.ptrs, canvas.data(), 256);
    for (int cap : {4, 5}) {
        const Screen& s = screens.store[static_cast<std::size_t>(cap)];
        EXPECT_EQ(s.getPixel(31, 31), blue) << "cap " << cap;   // centre
        EXPECT_EQ(s.getPixel(63, 31), red) << "cap " << cap;    // right rim midpoint
        EXPECT_EQ(s.getPixel(31, 0), red) << "cap " << cap;     // rim midpoint
    }
}

// ringPolar: the cap region's x axis is the azimuth, angle 0 towards the
// front face. Painting region column 0 must colour the pixels between cap
// centre and the front-facing rim.
TEST(Surface2D, polarCapsMapAngleOntoRegionColumns) {
    ScreenSet screens;
    const Surface2D surface{SurfaceMapping::ringPolar};
    const Color green{0, 255, 0};
    std::vector<std::uint32_t> canvas(std::size_t{256} * 128, 0U);
    for (int y = 64; y < 128; y++) {
        canvas[static_cast<std::size_t>(y) * 256] = 0x00FF00U;         // top cap, angle 0
        canvas[(static_cast<std::size_t>(y) * 256) + 64] = 0x00FF00U;  // bottom cap, angle 0
    }
    surface.blit(screens.ptrs, canvas.data(), 256);
    // top face: front is +fy — a pixel just front of centre lies at angle ~0
    EXPECT_EQ(screens.store[4].getPixel(32, 60), green);
    // bottom face: front is -fy
    EXPECT_EQ(screens.store[5].getPixel(32, 3), green);
    // and the opposite direction (towards back) must stay black
    EXPECT_EQ(screens.store[4].getPixel(32, 3), (Color{0, 0, 0}));
}

}  // namespace

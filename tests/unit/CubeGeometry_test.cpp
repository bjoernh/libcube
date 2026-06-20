// Cube-simulator face geometry. Each face is a "decal": viewed straight-on from
// OUTSIDE the cube it must show its Screen buffer the same way the flat strip
// does — Screen(0,0) at top-left, x to the right, y downward, text upright (not
// mirrored). Formally, for screen-right R and screen-down D in world space,
// cross(R, D) == -outwardNormal (the texture's right×down points into the cube,
// which is exactly the readable-from-outside condition). The strip view is the
// ground truth this matches.

#include "backend/cube_sim/CubeGeometry.h"

#include <cube/Geometry.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

using cube::ScreenNumber;
using cube::Vec2f;
using cube::Vec3f;
using cube::detail::cubeFaceQuad;
using cube::detail::FaceQuad;

constexpr float kTol = 1e-5F;

constexpr std::array<ScreenNumber, 6> kFaces = {
    ScreenNumber::front, ScreenNumber::right, ScreenNumber::back,
    ScreenNumber::left,  ScreenNumber::top,   ScreenNumber::bottom,
};

// Ground-truth world position for face texel parameter (s,t) in [0,1], with the
// decal-readable orientation (Screen x→right, y→down as seen from outside) on a
// conventionally-oriented cube: front=+Z, back=-Z, right=+X, left=-X, top=+Y,
// bottom=-Y. So the default camera (which looks down -Z) sees the front face.
Vec3f oraclePos(ScreenNumber f, float s, float t) {
    switch (f) {
    case ScreenNumber::front:  return {-1.0F + 2.0F * s, 1.0F - 2.0F * t, 1.0F};
    case ScreenNumber::right:  return {1.0F, 1.0F - 2.0F * t, 1.0F - 2.0F * s};
    case ScreenNumber::back:   return {1.0F - 2.0F * s, 1.0F - 2.0F * t, -1.0F};
    case ScreenNumber::left:   return {-1.0F, 1.0F - 2.0F * t, -1.0F + 2.0F * s};
    case ScreenNumber::top:    return {-1.0F + 2.0F * s, 1.0F, -1.0F + 2.0F * t};
    case ScreenNumber::bottom: return {-1.0F + 2.0F * s, -1.0F, 1.0F - 2.0F * t};
    default:                   return {};
    }
}

constexpr std::array<Vec3f, 6> kOutwardNormals = {
    Vec3f{0.0F, 0.0F, 1.0F},   // front  (z = +1)
    Vec3f{1.0F, 0.0F, 0.0F},   // right  (x = +1)
    Vec3f{0.0F, 0.0F, -1.0F},  // back   (z = -1)
    Vec3f{-1.0F, 0.0F, 0.0F},  // left   (x = -1)
    Vec3f{0.0F, 1.0F, 0.0F},   // top    (y = +1)
    Vec3f{0.0F, -1.0F, 0.0F},  // bottom (y = -1)
};

Vec3f cross(const Vec3f& a, const Vec3f& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

void expectVec3Near(const Vec3f& got, const Vec3f& want) {
    EXPECT_NEAR(got.x, want.x, kTol);
    EXPECT_NEAR(got.y, want.y, kTol);
    EXPECT_NEAR(got.z, want.z, kTol);
}

TEST(CubeGeometry, uvCornersInFixedOrder) {
    for (const ScreenNumber f : kFaces) {
        const FaceQuad q = cubeFaceQuad(f);
        EXPECT_EQ(q.uv[0], (Vec2f{0.0F, 0.0F}));
        EXPECT_EQ(q.uv[1], (Vec2f{1.0F, 0.0F}));
        EXPECT_EQ(q.uv[2], (Vec2f{1.0F, 1.0F}));
        EXPECT_EQ(q.uv[3], (Vec2f{0.0F, 1.0F}));
    }
}

TEST(CubeGeometry, positionsMatchDecalMapping) {
    for (const ScreenNumber f : kFaces) {
        const FaceQuad q = cubeFaceQuad(f);
        for (std::size_t i = 0; i < 4; ++i) {
            expectVec3Near(q.pos[i], oraclePos(f, q.uv[i].x, q.uv[i].y));
        }
    }
}

TEST(CubeGeometry, verticesLieOnUnitCube) {
    for (const ScreenNumber f : kFaces) {
        const FaceQuad q = cubeFaceQuad(f);
        for (const Vec3f& p : q.pos) {
            EXPECT_NEAR(std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}), 1.0F, kTol);
        }
    }
}

// Readable from outside: with screen-right R = (uv0→uv1)/2 and screen-down
// D = (uv0→uv3)/2, cross(R, D) must point INTO the cube, i.e. equal the inward
// normal (-outward). A mirrored face would give +outward here.
TEST(CubeGeometry, facesAreReadableFromOutside) {
    for (std::size_t fi = 0; fi < kFaces.size(); ++fi) {
        const FaceQuad q = cubeFaceQuad(kFaces[fi]);
        const Vec3f r = (q.pos[1] - q.pos[0]) * 0.5F;
        const Vec3f d = (q.pos[3] - q.pos[0]) * 0.5F;
        const Vec3f inward = {-kOutwardNormals[fi].x, -kOutwardNormals[fi].y, -kOutwardNormals[fi].z};
        expectVec3Near(cross(r, d), inward);
    }
}

}  // namespace

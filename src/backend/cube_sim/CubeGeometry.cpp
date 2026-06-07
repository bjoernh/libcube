#include "backend/cube_sim/CubeGeometry.h"

namespace cube::detail {

namespace {

// World position for face texel parameter (s,t) in {0,1}, in the decal-readable
// orientation (Screen x→right, y→down viewed from outside) on a conventionally
// oriented cube: front=+Z, back=-Z, right=+X, left=-X, top=+Y, bottom=-Y.
Vec3f facePos(ScreenNumber face, float s, float t) noexcept {
    switch (face) {
    case ScreenNumber::front:
        return Vec3f{-1.0F + 2.0F * s, 1.0F - 2.0F * t, 1.0F};
    case ScreenNumber::right:
        return Vec3f{1.0F, 1.0F - 2.0F * t, 1.0F - 2.0F * s};
    case ScreenNumber::back:
        return Vec3f{1.0F - 2.0F * s, 1.0F - 2.0F * t, -1.0F};
    case ScreenNumber::left:
        return Vec3f{-1.0F, 1.0F - 2.0F * t, -1.0F + 2.0F * s};
    case ScreenNumber::top:
        return Vec3f{-1.0F + 2.0F * s, 1.0F, -1.0F + 2.0F * t};
    case ScreenNumber::bottom:
        return Vec3f{-1.0F + 2.0F * s, -1.0F, 1.0F - 2.0F * t};
    default:
        return Vec3f{};
    }
}

}  // namespace

FaceQuad cubeFaceQuad(ScreenNumber face) noexcept {
    switch (face) {
    case ScreenNumber::front:
    case ScreenNumber::right:
    case ScreenNumber::back:
    case ScreenNumber::left:
    case ScreenNumber::top:
    case ScreenNumber::bottom:
        return FaceQuad{
            .pos = {facePos(face, 0.0F, 0.0F), facePos(face, 1.0F, 0.0F),
                    facePos(face, 1.0F, 1.0F), facePos(face, 0.0F, 1.0F)},
            .uv = {Vec2f{0.0F, 0.0F}, Vec2f{1.0F, 0.0F}, Vec2f{1.0F, 1.0F}, Vec2f{0.0F, 1.0F}},
        };
    default:
        return FaceQuad{};
    }
}

}  // namespace cube::detail

#pragma once

#include <cube/Geometry.h>

#include <array>

namespace cube::detail {

/// One textured face of the simulated cube.
///
/// Positions are on a unit cube centered at the origin (each component is ±1).
/// The 4 vertices are emitted in UV order (0,0), (1,0), (1,1), (0,1), where UV
/// (s,t) addresses face texel (fx,fy) = (s·63, t·63) — UV(0,0) is Screen(0,0).
///
/// Each face is a "decal": viewed straight-on from OUTSIDE the cube it shows its
/// Screen buffer exactly like the flat strip — Screen(0,0) at top-left, x to the
/// right, y downward, text upright (not mirrored). Equivalently, for screen-right
/// R and screen-down D, `cross(R, D)` is the inward normal. (This means the quad
/// is wound clockwise as seen from outside, which is fine: the simulator does not
/// cull faces.)
///
/// The cube is conventionally oriented — front=+Z, back=-Z, right=+X, left=-X,
/// top=+Y, bottom=-Y — so the default camera (looking down -Z) faces the front.
struct FaceQuad {
    std::array<Vec3f, 4> pos;
    std::array<Vec2f, 4> uv;
};

/// Build the textured quad for one cube face. `ScreenNumber::anyScreen` (or any
/// out-of-range value) yields a default-constructed quad.
[[nodiscard]] FaceQuad cubeFaceQuad(ScreenNumber face) noexcept;

}  // namespace cube::detail

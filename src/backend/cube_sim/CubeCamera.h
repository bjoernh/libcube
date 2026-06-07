#pragma once

namespace cube::detail {

/// Pure orbit-camera state for the SDL cube simulator. Holds no GL/SDL state so
/// it can be unit-tested headlessly; the presenter feeds it mouse deltas and
/// reads the resulting angles to build the GL modelview each frame.
///
/// Angles are in degrees. `yaw` wraps into `[0, 360)`, `pitch` clamps into
/// `[kMinPitch, kMaxPitch]`, and `distance` clamps into
/// `[kMinDistance, kMaxDistance]`.
class CubeCamera {
public:
    static constexpr float kDefaultYaw = 30.0F;
    static constexpr float kDefaultPitch = 25.0F;
    static constexpr float kDefaultDistance = 4.0F;

    static constexpr float kMinPitch = -89.0F;
    static constexpr float kMaxPitch = 89.0F;
    static constexpr float kMinDistance = 2.0F;
    static constexpr float kMaxDistance = 12.0F;

    /// Degrees of orbit per pixel of mouse drag.
    static constexpr float kDragSensitivity = 0.4F;
    /// Change in camera distance per wheel notch.
    static constexpr float kZoomSensitivity = 0.5F;

    CubeCamera() noexcept = default;

    [[nodiscard]] float yaw() const noexcept { return yaw_; }
    [[nodiscard]] float pitch() const noexcept { return pitch_; }
    [[nodiscard]] float distance() const noexcept { return distance_; }

    /// Apply a mouse drag in pixels: `dx` orbits yaw, `dy` orbits pitch.
    void drag(float dx, float dy) noexcept;

    /// Apply a mouse-wheel notch: positive zooms in (decreases distance).
    void zoom(float wheelDelta) noexcept;

    /// Restore yaw/pitch/distance to their defaults.
    void reset() noexcept;

private:
    float yaw_{kDefaultYaw};
    float pitch_{kDefaultPitch};
    float distance_{kDefaultDistance};
};

}  // namespace cube::detail

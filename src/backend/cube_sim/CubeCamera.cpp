#include "backend/cube_sim/CubeCamera.h"

#include <algorithm>
#include <cmath>

namespace cube::detail {

void CubeCamera::drag(float dx, float dy) noexcept {
    yaw_ += dx * kDragSensitivity;
    yaw_ = std::fmod(yaw_, 360.0F);
    if (yaw_ < 0.0F) {
        yaw_ += 360.0F;
    }

    pitch_ += dy * kDragSensitivity;
    pitch_ = std::clamp(pitch_, kMinPitch, kMaxPitch);
}

void CubeCamera::zoom(float wheelDelta) noexcept {
    distance_ -= wheelDelta * kZoomSensitivity;
    distance_ = std::clamp(distance_, kMinDistance, kMaxDistance);
}

void CubeCamera::reset() noexcept {
    yaw_ = kDefaultYaw;
    pitch_ = kDefaultPitch;
    distance_ = kDefaultDistance;
}

}  // namespace cube::detail

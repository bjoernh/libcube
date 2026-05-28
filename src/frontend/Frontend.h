#pragma once

#include "../ParamStore.h"

#include <cube/Color.h>
#include <cube/Geometry.h>
#include <cube/Params.h>
#include <cube/Screen.h>

#include <array>
#include <memory>

namespace cube::detail {

/// Owns the six 64×64 RGB888 face buffers. Public-surface drawing helpers on
/// `CubeApp` delegate here.
class Frontend {
public:
    Frontend();

    [[nodiscard]] Screen&       screen(ScreenNumber face) noexcept;
    [[nodiscard]] const Screen& screen(ScreenNumber face) const noexcept;

    void setPixel3D(int x, int y, int z, Color c, float intensity, bool add) noexcept;
    [[nodiscard]] Color getPixel3D(int x, int y, int z) const noexcept;

    [[nodiscard]] const cube::Params& params() const noexcept { return params_; }
    [[nodiscard]] std::shared_ptr<ParamStore> paramStore() const noexcept { return paramStore_; }

    /// Take a fresh snapshot of the live store and make it the current
    /// per-frame view. Called by the backend at the top of each frame.
    void publishSnapshot();

private:
    std::array<Screen, FACE_COUNT> screens_{};
    std::shared_ptr<ParamStore> paramStore_;
    cube::Params params_;
};

}  // namespace cube::detail

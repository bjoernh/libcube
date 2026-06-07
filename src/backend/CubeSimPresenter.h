#pragma once

#include "backend/SdlPresenter.h"
#include "backend/cube_sim/CubeCamera.h"

#include <SDL.h>

#include <array>

namespace cube::detail {

/// 3D cube-simulator presenter: renders the six faces as textures on a unit
/// cube in an OpenGL window that the user can orbit (left-drag), zoom (wheel)
/// and reset (`R`). Uses legacy fixed-function GL so it needs no function
/// loader and works on Linux and macOS dev hosts. The constructor throws
/// `ConfigError` if the GL context cannot be created, so the backend can fall
/// back to `StripPresenter`.
class CubeSimPresenter final : public SdlPresenter {
public:
    CubeSimPresenter();
    ~CubeSimPresenter() override;

    void onEvent(const SDL_Event& ev) override;
    void present(const std::array<Screen, 6>& faces) override;

private:
    void uploadFaces(const std::array<Screen, 6>& faces) noexcept;
    void drawScene() noexcept;

    SDL_Window* window_{nullptr};
    SDL_GLContext glContext_{nullptr};
    std::array<unsigned int, 6> faceTex_{};
    unsigned int gridTex_{0};
    int width_{0};
    int height_{0};
    bool dragging_{false};
    CubeCamera camera_{};
};

}  // namespace cube::detail

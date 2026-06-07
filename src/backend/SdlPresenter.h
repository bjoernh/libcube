#pragma once

#include <cube/Screen.h>

#include <SDL.h>

#include <array>

namespace cube::detail {

/// A way to display the six cube faces in an SDL window. Two implementations:
/// `StripPresenter` (the legacy flat 384×64 strip) and `CubeSimPresenter` (the
/// 3D textured-cube simulator). The backend owns the SDL session and the main
/// event/render loop; it forwards every SDL event to `onEvent` (so a presenter
/// can react to mouse/keyboard/resize) and hands the six faces to `present`.
///
/// `present` receives the faces indexed by `static_cast<std::size_t>(face)`,
/// i.e. `[front, right, back, left, top, bottom]`.
class SdlPresenter {
public:
    SdlPresenter() = default;
    virtual ~SdlPresenter() = default;
    SdlPresenter(const SdlPresenter&) = delete;
    SdlPresenter& operator=(const SdlPresenter&) = delete;
    SdlPresenter(SdlPresenter&&) = delete;
    SdlPresenter& operator=(SdlPresenter&&) = delete;

    virtual void onEvent(const SDL_Event& ev) = 0;
    virtual void present(const std::array<Screen, 6>& faces) = 0;
};

}  // namespace cube::detail

#pragma once

#include "backend/SdlPresenter.h"
#include "frontend/Pack.h"

#include <SDL.h>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace cube::detail {

/// Legacy SDL presenter: packs the six faces into one 384×64 RGB565 strip and
/// blits it to a 2D `SDL_Renderer`, scaled by `CUBE_SDL_SCALE` (default 4).
/// Mouse/keyboard events are ignored. This is the historical dev view and the
/// fallback when the cube simulator's OpenGL context cannot be created.
class StripPresenter final : public SdlPresenter {
public:
    StripPresenter();
    ~StripPresenter() override;

    void onEvent(const SDL_Event& ev) override;
    void present(const std::array<Screen, 6>& faces) override;

private:
    void blit(std::span<const std::uint16_t> strip) noexcept;

    SDL_Window* window_{nullptr};
    SDL_Renderer* renderer_{nullptr};
    SDL_Texture* texture_{nullptr};
    std::vector<std::uint16_t> strip_;
};

}  // namespace cube::detail

#include "backend/StripPresenter.h"

#include "frontend/Pack.h"

#include <cube/Errors.h>
#include <cube/Geometry.h>

#include <cstdlib>
#include <string>

namespace cube::detail {

namespace {

constexpr int kDefaultScale = 4;

int readScale() noexcept {
    const char* env = std::getenv("CUBE_SDL_SCALE");
    if (env == nullptr) {
        return kDefaultScale;
    }
    char* end = nullptr;
    const long v = std::strtol(env, &end, 10);
    if (end == env || v <= 0 || v > 16) {
        return kDefaultScale;
    }
    return static_cast<int>(v);
}

}  // namespace

StripPresenter::StripPresenter() : strip_(kStripPixels) {
    const int scale = readScale();
    window_ = SDL_CreateWindow("cube", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                               kStripWidth * scale, kStripHeight * scale, SDL_WINDOW_SHOWN);
    if (window_ == nullptr) {
        throw ConfigError{std::string{"SDL_CreateWindow failed: "} + SDL_GetError()};
    }
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    if (renderer_ == nullptr) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer_ == nullptr) {
        SDL_DestroyWindow(window_);
        throw ConfigError{std::string{"SDL_CreateRenderer failed: "} + SDL_GetError()};
    }
    SDL_RenderSetLogicalSize(renderer_, kStripWidth, kStripHeight);
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                                 kStripWidth, kStripHeight);
    if (texture_ == nullptr) {
        SDL_DestroyRenderer(renderer_);
        SDL_DestroyWindow(window_);
        throw ConfigError{std::string{"SDL_CreateTexture failed: "} + SDL_GetError()};
    }
}

StripPresenter::~StripPresenter() {
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
    }
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(window_);
    }
}

void StripPresenter::onEvent(const SDL_Event& /*ev*/) {}

void StripPresenter::blit(std::span<const std::uint16_t> strip) noexcept {
    SDL_UpdateTexture(texture_, nullptr, strip.data(),
                      static_cast<int>(kStripWidth * sizeof(std::uint16_t)));
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    SDL_RenderPresent(renderer_);
}

void StripPresenter::present(const std::array<Screen, 6>& faces) {
    // `faces` is indexed by ScreenNumber; the strip packer wants the physical
    // left-to-right order left | front | right | back | top | bottom.
    const std::array<Screen, 6> stripOrder = {
        faces[static_cast<std::size_t>(ScreenNumber::left)],
        faces[static_cast<std::size_t>(ScreenNumber::front)],
        faces[static_cast<std::size_t>(ScreenNumber::right)],
        faces[static_cast<std::size_t>(ScreenNumber::back)],
        faces[static_cast<std::size_t>(ScreenNumber::top)],
        faces[static_cast<std::size_t>(ScreenNumber::bottom)],
    };
    packStripRGB565(stripOrder, strip_);
    blit(strip_);
}

}  // namespace cube::detail

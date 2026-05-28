#include "SdlBackend.h"

#include "frontend/Frontend.h"
#include "frontend/Pack.h"

#include <cube/CubeApp.h>
#include <cube/Errors.h>

#include <SDL.h>

#include <array>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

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

class SdlSession {
public:
    SdlSession() {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            throw ConfigError{std::string{"SDL_Init failed: "} + SDL_GetError()};
        }
    }
    SdlSession(const SdlSession&) = delete;
    SdlSession& operator=(const SdlSession&) = delete;
    SdlSession(SdlSession&&) = delete;
    SdlSession& operator=(SdlSession&&) = delete;
    ~SdlSession() { SDL_Quit(); }
};

class SdlWindowSet {
public:
    SdlWindowSet() {
        const int scale = readScale();
        window_ =
            SDL_CreateWindow("cube", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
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
        texture_ =
            SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                              kStripWidth, kStripHeight);
        if (texture_ == nullptr) {
            SDL_DestroyRenderer(renderer_);
            SDL_DestroyWindow(window_);
            throw ConfigError{std::string{"SDL_CreateTexture failed: "} + SDL_GetError()};
        }
    }
    SdlWindowSet(const SdlWindowSet&) = delete;
    SdlWindowSet& operator=(const SdlWindowSet&) = delete;
    SdlWindowSet(SdlWindowSet&&) = delete;
    SdlWindowSet& operator=(SdlWindowSet&&) = delete;
    ~SdlWindowSet() {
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

    void present(std::span<const std::uint16_t> strip) noexcept {
        SDL_UpdateTexture(texture_, nullptr, strip.data(),
                          static_cast<int>(kStripWidth * sizeof(std::uint16_t)));
        SDL_RenderClear(renderer_);
        SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
        SDL_RenderPresent(renderer_);
    }

private:
    SDL_Window* window_{nullptr};
    SDL_Renderer* renderer_{nullptr};
    SDL_Texture* texture_{nullptr};
};

}  // namespace

int SdlBackend::run(CubeApp& app) {
    const SdlSession session;
    SdlWindowSet windows;

    try {
        app.onStart();
    } catch (...) {
        throw;  // setup-phase: propagate
    }

    std::vector<std::uint16_t> strip(kStripPixels);
    bool running = true;
    int exit_code = 0;

    while (running) {
        const auto frame_start = std::chrono::steady_clock::now();

        SDL_Event ev;
        while (SDL_PollEvent(&ev) != 0) {
            if (ev.type == SDL_QUIT) {
                running = false;
            }
        }
        if (!running) {
            break;
        }

        app.frontendInternal().publishSnapshot();
        try {
            if (!app.loop()) {
                running = false;
            }
        } catch (const std::exception&) {
            exit_code = 3;  // app-code exception
            running = false;
            break;
        }

        if (running) {
            const std::array<Screen, 6> snapshot = {
                app.screen(ScreenNumber::front), app.screen(ScreenNumber::right),
                app.screen(ScreenNumber::back),  app.screen(ScreenNumber::left),
                app.screen(ScreenNumber::top),   app.screen(ScreenNumber::bottom),
            };
            packStripRGB565(snapshot, strip);
            windows.present(strip);
        }

        const int fps = app.getFps();
        const auto period = std::chrono::milliseconds{1000 / std::max(1, fps)};
        const auto elapsed = std::chrono::steady_clock::now() - frame_start;
        if (elapsed < period) {
            std::this_thread::sleep_for(period - elapsed);
        }
    }

    try {
        app.onStop();
    } catch (...) {  // NOLINT(bugprone-empty-catch)
        // onStop() is best-effort.
    }
    return exit_code;
}

}  // namespace cube::detail

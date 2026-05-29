#include "SdlBackend.h"

#include "frontend/Frontend.h"
#include "frontend/Pack.h"
#include "schema/SchemaLoader.h"
#include "sensors/InputState.h"

#include <cube/CubeApp.h>
#include <cube/Errors.h>

#include <SDL.h>

#include <array>
#include <chrono>
#include <cstdlib>
#include <optional>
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
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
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

constexpr float kAxisNorm = 32767.0F;
constexpr float kTriggerOnThreshold = 0.5F;

[[nodiscard]] std::optional<Btn> mapSdlButton(std::uint8_t button) noexcept {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return Btn::A;
    case SDL_CONTROLLER_BUTTON_B: return Btn::B;
    case SDL_CONTROLLER_BUTTON_X: return Btn::X;
    case SDL_CONTROLLER_BUTTON_Y: return Btn::Y;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Btn::ShoulderLeft;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Btn::ShoulderRight;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return Btn::StickLeft;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return Btn::StickRight;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return Btn::DPadUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Btn::DPadDown;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Btn::DPadLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Btn::DPadRight;
    default: return std::nullopt;  // back / guide / start are system buttons
    }
}

// SDL exposes triggers as 0..32767 axes; synthesize a digital TriggerLeft /
// TriggerRight press alongside the analog value.
void feedSdlAxis(std::uint8_t axis, std::int16_t raw) noexcept {
    InputState& in = globalInput();
    const float v = static_cast<float>(raw) / kAxisNorm;
    switch (axis) {
    case SDL_CONTROLLER_AXIS_LEFTX: in.feedAxis(Axis::LeftX, v); break;
    case SDL_CONTROLLER_AXIS_LEFTY: in.feedAxis(Axis::LeftY, v); break;
    case SDL_CONTROLLER_AXIS_RIGHTX: in.feedAxis(Axis::RightX, v); break;
    case SDL_CONTROLLER_AXIS_RIGHTY: in.feedAxis(Axis::RightY, v); break;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT:
        in.feedAxis(Axis::TriggerLeftAnalog, v);
        in.feedButton(Btn::TriggerLeft, v > kTriggerOnThreshold);
        break;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT:
        in.feedAxis(Axis::TriggerRightAnalog, v);
        in.feedButton(Btn::TriggerRight, v > kTriggerOnThreshold);
        break;
    default: break;
    }
}

}  // namespace

int SdlBackend::run(CubeApp& app) {
    const SdlSession session;
    SdlWindowSet windows;

    // No cubed on the SDL dev path, so seed params from the local schema.toml
    // (SchemaParseError on a malformed file propagates as a setup error).
    seedFromSchemaFile(*app.frontendInternal().paramStore());

    try {
        app.onStart();
    } catch (...) {
        throw;  // setup-phase: propagate
    }

    std::vector<std::uint16_t> strip(kStripPixels);
    bool running = true;
    int exit_code = 0;
    SDL_GameController* pad = nullptr;

    while (running) {
        const auto frame_start = std::chrono::steady_clock::now();

        SDL_Event ev;
        while (SDL_PollEvent(&ev) != 0) {
            switch (ev.type) {
            case SDL_QUIT:
                running = false;
                break;
            case SDL_CONTROLLERDEVICEADDED:
                if (pad == nullptr) {
                    pad = SDL_GameControllerOpen(ev.cdevice.which);
                    globalInput().setConnected(pad != nullptr);
                }
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                if (pad != nullptr &&
                    ev.cdevice.which ==
                        SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                    SDL_GameControllerClose(pad);
                    pad = nullptr;
                    globalInput().setConnected(false);
                }
                break;
            case SDL_CONTROLLERBUTTONDOWN:
            case SDL_CONTROLLERBUTTONUP:
                if (const auto b = mapSdlButton(ev.cbutton.button)) {
                    globalInput().feedButton(*b, ev.type == SDL_CONTROLLERBUTTONDOWN);
                }
                break;
            case SDL_CONTROLLERAXISMOTION:
                feedSdlAxis(ev.caxis.axis, ev.caxis.value);
                break;
            default:
                break;
            }
        }
        if (!running) {
            break;
        }

        globalInput().latch();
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

    if (pad != nullptr) {
        SDL_GameControllerClose(pad);
        globalInput().setConnected(false);
    }

    try {
        app.onStop();
    } catch (...) {  // NOLINT(bugprone-empty-catch)
        // onStop() is best-effort.
    }
    return exit_code;
}

}  // namespace cube::detail

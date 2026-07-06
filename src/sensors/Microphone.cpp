#include "AudioAnalysis.h"

#include <cube/Audio.h>

#include <SDL.h>

#include <cstdint>
#include <mutex>
#include <vector>

namespace cube {

namespace {

// Process-global SDL audio capture, independent of the display backend so the
// microphone works on both SdlBackend and LocalBackend (the Pi). The capture
// callback runs on an SDL-owned thread; the latest window is mutex-guarded and
// analysed lazily on read (once per frame), so band count stays per-handle.
class MicSource {
public:
    static MicSource& instance() {
        static MicSource src;
        return src;
    }

    void ensureStarted(int sampleRate) {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (started_) {
            return;
        }
        started_ = true;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            return;
        }
        SDL_AudioSpec want{};
        want.freq = sampleRate;
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = kWindowSamples;
        want.callback = &MicSource::audioCallback;
        want.userdata = this;
        SDL_AudioSpec have{};
        dev_ = SDL_OpenAudioDevice(nullptr, /*iscapture=*/1, &want, &have,
                                   SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
        if (dev_ != 0) {
            sampleRate_ = have.freq;
            SDL_PauseAudioDevice(dev_, 0);  // start capturing
        }
    }

    [[nodiscard]] bool available() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return dev_ != 0;
    }
    [[nodiscard]] std::uint8_t volume() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return detail::rmsVolume(window_);
    }
    [[nodiscard]] std::vector<std::uint8_t> bands(int n) const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return detail::frequencyBands(window_, n, sampleRate_);
    }
    [[nodiscard]] std::vector<std::int16_t> window() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return window_;
    }

private:
    static constexpr std::uint16_t kWindowSamples = 1024;

    MicSource() = default;

    // Signature is fixed by SDL_AudioCallback, so `stream` cannot be const.
    // NOLINTNEXTLINE(readability-non-const-parameter)
    static void audioCallback(void* userdata, std::uint8_t* stream, int len) {
        auto* self = static_cast<MicSource*>(userdata);
        const auto* samples = reinterpret_cast<const std::int16_t*>(stream);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        const std::size_t count = static_cast<std::size_t>(len) / sizeof(std::int16_t);
        const std::lock_guard<std::mutex> lock(self->mutex_);
        self->window_.assign(samples, samples + count);
    }

    mutable std::mutex mutex_;
    SDL_AudioDeviceID dev_{0};
    int sampleRate_{44100};
    std::vector<std::int16_t> window_;
    bool started_{false};
};

}  // namespace

Microphone::Microphone(int sampleRate, int bands) noexcept : bands_(bands) {
    MicSource::instance().ensureStarted(sampleRate);
}

// isAvailable/volume read the global MicSource, not `this`, but are public
// instance API and cannot be static.
// NOLINTBEGIN(readability-convert-member-functions-to-static)
bool Microphone::isAvailable() const noexcept { return MicSource::instance().available(); }
std::uint8_t Microphone::volume() const noexcept { return MicSource::instance().volume(); }
// NOLINTEND(readability-convert-member-functions-to-static)
std::vector<std::uint8_t> Microphone::frequencies() const {
    return MicSource::instance().bands(bands_);
}
// Reads the global MicSource, not `this`, but is public instance API.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
std::vector<std::int16_t> Microphone::samples() const { return MicSource::instance().window(); }
void Microphone::setBandCount(int bands) noexcept { bands_ = bands; }

}  // namespace cube

#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace cube {

class Microphone {
public:
    explicit Microphone(int sampleRate = 44100, int bands = 8) noexcept;

    [[nodiscard]] bool isAvailable() const noexcept;
    [[nodiscard]] std::uint8_t volume() const noexcept;
    [[nodiscard]] std::vector<std::uint8_t> frequencies() const;
    void setBandCount(int bands) noexcept;

    /// The most recently captured mono S16 window (empty if the device is
    /// unavailable or no audio has arrived yet). Feed this straight into
    /// `cube::AudioAnalysis::update()` for WLED-style GEQ/beat analysis.
    [[nodiscard]] std::vector<std::int16_t> samples() const;

private:
    int bands_;
};

class Speaker {
public:
    Speaker() noexcept = default;

    void play(std::span<const std::int16_t> pcm, int sampleRate);
    void playFile(const std::filesystem::path& wav);
    void stop() noexcept;
};

}  // namespace cube

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace cube::detail {

// Pure audio-analysis helpers shared by the Microphone backend. Kept free of
// SDL so they are unit-testable against synthetic waveforms.

/// RMS loudness of a mono S16 window, scaled to 0..255 (full-scale ≈ 255).
[[nodiscard]] std::uint8_t rmsVolume(std::span<const std::int16_t> samples) noexcept;

/// `bands` magnitude bins (each 0..255) spread linearly from ~0 Hz to Nyquist,
/// computed with a Goertzel filter per band. Empty input → all zero.
[[nodiscard]] std::vector<std::uint8_t> frequencyBands(std::span<const std::int16_t> samples,
                                                       int bands, int sampleRate) noexcept;

}  // namespace cube::detail

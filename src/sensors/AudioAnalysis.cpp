#include "AudioAnalysis.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace cube::detail {

namespace {

constexpr double kFullScale = 32768.0;
constexpr double kU8Max = 255.0;

[[nodiscard]] std::uint8_t clampToU8(double v) noexcept {
    return static_cast<std::uint8_t>(std::clamp(v, 0.0, kU8Max));
}

}  // namespace

std::uint8_t rmsVolume(std::span<const std::int16_t> samples) noexcept {
    if (samples.empty()) {
        return 0;
    }
    double sumSq = 0.0;
    for (const std::int16_t s : samples) {
        const auto x = static_cast<double>(s);
        sumSq += x * x;
    }
    const double rms = std::sqrt(sumSq / static_cast<double>(samples.size()));
    return clampToU8(rms / kFullScale * kU8Max);
}

std::vector<std::uint8_t> frequencyBands(std::span<const std::int16_t> samples, int bands,
                                         int sampleRate) noexcept {
    if (bands <= 0) {
        return {};
    }
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bands), 0);
    if (samples.empty() || sampleRate <= 0) {
        return out;
    }

    const auto n = static_cast<double>(samples.size());
    const double nyquist = static_cast<double>(sampleRate) / 2.0;
    const double bandWidth = nyquist / static_cast<double>(bands);

    // One Goertzel evaluation per band, at the band centre frequency.
    for (int b = 0; b < bands; ++b) {
        const double freq = (static_cast<double>(b) + 0.5) * bandWidth;
        const double omega = 2.0 * std::numbers::pi * freq / static_cast<double>(sampleRate);
        const double coeff = 2.0 * std::cos(omega);
        double sPrev = 0.0;
        double sPrev2 = 0.0;
        for (const std::int16_t sample : samples) {
            const double s = static_cast<double>(sample) + coeff * sPrev - sPrev2;
            sPrev2 = sPrev;
            sPrev = s;
        }
        const double mag =
            std::sqrt(sPrev * sPrev + sPrev2 * sPrev2 - coeff * sPrev * sPrev2);
        // Normalise: a full-scale tone in one band yields ~(N/2 * fullScale).
        const double norm = mag / (n / 2.0 * kFullScale) * kU8Max;
        out[static_cast<std::size_t>(b)] = clampToU8(norm);
    }
    return out;
}

}  // namespace cube::detail

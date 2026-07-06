#include "AudioAnalysis.h"

#include <cube/AudioAnalysis.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>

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

// ── Public cube::AudioAnalysis ───────────────────────────────────────────────
// WLED-compatible feature extraction: a Hann-windowed radix-2 FFT feeds a
// 16-band log-spaced graphic-EQ plus volume / dominant-peak / beat, with a
// simple auto-gain. Pure DSP, no SDL — unit-tested against synthetic waveforms.

namespace cube {
namespace {

constexpr double kFullScale = 32768.0;

[[nodiscard]] std::uint8_t clampU8(double v) noexcept {
    return static_cast<std::uint8_t>(std::clamp(v, 0.0, 255.0));
}
[[nodiscard]] float clampF(double v) noexcept {
    return static_cast<float>(std::clamp(v, 0.0, 255.0));
}

}  // namespace

AudioAnalysis::AudioAnalysis() : AudioAnalysis(Config{}) {}

AudioAnalysis::AudioAnalysis(Config cfg) : cfg_(cfg) {
    // Round the FFT size down to a power of two (min 64) for the radix-2 kernel.
    int n = cfg_.fftSize < 64 ? 64 : cfg_.fftSize;
    int p = 1;
    while (p * 2 <= n) {
        p *= 2;
    }
    fftSize_ = p;

    const auto nn = static_cast<std::size_t>(fftSize_);
    re_.assign(nn, 0.0);
    im_.assign(nn, 0.0);
    mag_.assign(nn / 2 + 1, 0.0);

    // Hann window over the full transform length.
    window_.assign(nn, 0.0);
    for (int i = 0; i < fftSize_; ++i) {
        const double phase =
            2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(fftSize_ - 1);
        window_[static_cast<std::size_t>(i)] = 0.5 - 0.5 * std::cos(phase);
    }

    // Channel c spans FFT bins [edges_[c], edges_[c+1]); log-spaced from the
    // lowest usable bin (~sampleRate/fftSize ≈ 43 Hz at 1024/44.1k) to 10 kHz,
    // forced strictly increasing so every channel owns at least one bin.
    const double sr = static_cast<double>(cfg_.sampleRate);
    const int maxBin = fftSize_ / 2;
    const double fLow = std::max(1.0, sr / static_cast<double>(fftSize_));
    const double fHigh = std::min(10000.0, sr / 2.0);
    int prev = 0;
    for (int c = 0; c <= kGeqChannels; ++c) {
        const double frac = static_cast<double>(c) / static_cast<double>(kGeqChannels);
        const double f = fLow * std::pow(fHigh / fLow, frac);
        int bin = static_cast<int>(std::lround(f * static_cast<double>(fftSize_) / sr));
        bin = std::clamp(bin, 1, maxBin);
        if (c > 0 && bin <= prev) {
            bin = prev + 1;
        }
        bin = std::min(bin, maxBin);
        edges_[static_cast<std::size_t>(c)] = bin;
        prev = bin;
    }
}

void AudioAnalysis::fft() noexcept {
    const int n = fftSize_;
    double* re = re_.data();
    double* im = im_.data();

    // Decimation-in-time bit-reversal permutation.
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }

    for (int len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const double wr = std::cos(ang);
        const double wi = std::sin(ang);
        const int half = len >> 1;
        for (int i = 0; i < n; i += len) {
            double cwr = 1.0;
            double cwi = 0.0;
            for (int k = 0; k < half; ++k) {
                const double ur = re[i + k];
                const double ui = im[i + k];
                const double vr = re[i + k + half] * cwr - im[i + k + half] * cwi;
                const double vi = re[i + k + half] * cwi + im[i + k + half] * cwr;
                re[i + k] = ur + vr;
                im[i + k] = ui + vi;
                re[i + k + half] = ur - vr;
                im[i + k + half] = ui - vi;
                const double ncwr = cwr * wr - cwi * wi;
                cwi = cwr * wi + cwi * wr;
                cwr = ncwr;
            }
        }
    }
}

void AudioAnalysis::update(std::span<const std::int16_t> samples) noexcept {
    const int n = fftSize_;
    const int have = static_cast<int>(samples.size());
    const int count = have > n ? n : have;      // samples actually used
    const int offset = have - count;            // take the most recent window
    const int pad = n - count;                  // leading zero-pad

    double* re = re_.data();
    double* im = im_.data();
    for (int i = 0; i < pad; ++i) {
        re[i] = 0.0;
        im[i] = 0.0;
    }
    for (int i = 0; i < count; ++i) {
        const auto s = static_cast<double>(samples[static_cast<std::size_t>(offset + i)]);
        re[pad + i] = s * window_[static_cast<std::size_t>(pad + i)];
        im[pad + i] = 0.0;
    }

    // RMS loudness over the un-windowed samples we actually have (0 if empty).
    volumeRaw_ = count > 0
                     ? static_cast<float>(detail::rmsVolume(samples.subspan(
                           static_cast<std::size_t>(offset), static_cast<std::size_t>(count))))
                     : 0.0F;

    fft();

    // Single-sided magnitude spectrum, then per-channel peak + global dominant.
    const int half = n / 2;
    // A full-scale sine through a Hann window peaks at ≈ fullScale * N / 4.
    const double ref = kFullScale * static_cast<double>(n) / 4.0;
    double* mag = mag_.data();
    double globalMax = 0.0;
    int peakBin = 1;
    for (int k = 1; k <= half; ++k) {
        const double m = std::sqrt(re[k] * re[k] + im[k] * im[k]);
        mag[k] = m;
        if (m > globalMax) {
            globalMax = m;
            peakBin = k;
        }
    }

    // AGC: track a slowly-decaying peak of the raw volume and lift toward a
    // target. Bounded so silence never explodes and loud material is tamed.
    agcPeak_ = std::max(volumeRaw_, agcPeak_ * 0.995F);
    float gain = 1.0F;
    if (cfg_.agc) {
        gain = std::clamp(200.0F / std::max(agcPeak_, 8.0F), 0.5F, 12.0F);
    }

    for (int c = 0; c < kGeqChannels; ++c) {
        int a = edges_[static_cast<std::size_t>(c)];
        int b = edges_[static_cast<std::size_t>(c + 1)];
        if (b <= a) {
            b = a + 1;
        }
        double m = 0.0;
        for (int k = a; k < b && k <= half; ++k) {
            m = std::max(m, mag[k]);
        }
        bins_[static_cast<std::size_t>(c)] = clampU8(m / ref * 255.0 * static_cast<double>(gain));
    }

    // Dominant frequency + its magnitude.
    majorPeak_ = static_cast<float>(static_cast<double>(peakBin) * static_cast<double>(cfg_.sampleRate) /
                                    static_cast<double>(n));
    magnitude_ = clampF(globalMax / ref * 255.0 * static_cast<double>(gain));

    // Smoothed, AGC-scaled volume.
    volSmthState_ += (volumeRaw_ - volSmthState_) * 0.3F;
    volumeSmth_ = clampF(static_cast<double>(volSmthState_) * static_cast<double>(gain));

    // Beat: onset when the raw volume jumps above a slow envelope, with a short
    // refractory period (~100 ms at 40 FPS) so one hit fires once.
    if (beatCooldown_ > 0) {
        --beatCooldown_;
    }
    const float thresh = beatEnv_ * 1.5F + 6.0F;
    beat_ = false;
    if (volumeRaw_ > thresh && volumeRaw_ > 12.0F && beatCooldown_ == 0) {
        beat_ = true;
        beatCooldown_ = 4;
    }
    beatEnv_ += (volumeRaw_ - beatEnv_) * 0.15F;
}

}  // namespace cube

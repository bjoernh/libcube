#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace cube {

/// Real-time audio feature extractor with WLED-compatible outputs, driven by a
/// window of mono S16 PCM. Call `update()` once per frame; it recomputes a
/// 16-channel log-spaced graphic-EQ, raw/smoothed volume, the dominant
/// frequency and its magnitude, a beat flag, and — when enabled — applies a
/// simple auto-gain so quiet material still fills the range.
///
/// The analysis is pure DSP (a Hann-windowed radix-2 FFT), SDL-free and
/// deterministic, so it unit-tests against synthetic waveforms. Feed it samples
/// from `cube::Microphone` or any other source. The output field names mirror
/// WLED's audioreactive usermod (`fftResult`, `volumeRaw`/`volumeSmth`,
/// `FFT_MajorPeak`, `my_magnitude`, `samplePeak`) so an app can bridge them
/// straight into WLED's `um_data`.
class AudioAnalysis {
public:
    /// WLED's NUM_GEQ_CHANNELS — effects index a fixed 16-band equaliser.
    static constexpr int kGeqChannels = 16;

    struct Config {
        int  sampleRate = 44100;  ///< PCM sample rate of the fed windows (Hz).
        int  fftSize    = 1024;   ///< transform length; rounded down to a power
                                  ///< of two (min 64). Also the nominal window.
        bool agc        = true;   ///< apply simple auto-gain to volume + GEQ.
    };

    AudioAnalysis();  // default Config
    explicit AudioAnalysis(Config cfg);

    /// Analyse one window of mono S16 samples. Windows shorter than the FFT size
    /// are zero-padded at the front; longer windows use their most recent
    /// `fftSize` samples. Empty input decays the outputs toward silence.
    void update(std::span<const std::int16_t> samples) noexcept;

    /// 16 log-spaced GEQ channels (~43 Hz–10 kHz), each 0..255, AGC-adjusted
    /// when enabled. Maps to WLED's `fftResult[16]`.
    [[nodiscard]] std::span<const std::uint8_t> geq() const noexcept { return bins_; }

    /// Instantaneous loudness (RMS of the window), 0..255, pre-AGC → `volumeRaw`.
    [[nodiscard]] float volumeRaw() const noexcept { return volumeRaw_; }
    /// Smoothed loudness, AGC-adjusted when enabled, 0..255 → `volumeSmth`.
    [[nodiscard]] float volumeSmth() const noexcept { return volumeSmth_; }
    /// Dominant frequency in Hz, clamped to the analysed band → `FFT_MajorPeak`.
    [[nodiscard]] float majorPeak() const noexcept { return majorPeak_; }
    /// Magnitude of the dominant frequency, 0..255 → `my_magnitude`.
    [[nodiscard]] float magnitude() const noexcept { return magnitude_; }
    /// True on a detected beat/onset this frame → `samplePeak`.
    [[nodiscard]] bool beat() const noexcept { return beat_; }

    [[nodiscard]] const Config& config() const noexcept { return cfg_; }
    [[nodiscard]] int fftSize() const noexcept { return fftSize_; }

private:
    void fft() noexcept;  // in-place radix-2 DIT on re_/im_

    Config cfg_;
    int fftSize_ = 1024;

    // Precomputed at construction.
    std::vector<double> window_;                     // Hann coefficients
    std::array<int, kGeqChannels + 1> edges_{};      // channel c → FFT bins [c, c+1)

    // Per-update scratch (reused to avoid per-frame allocation).
    std::vector<double> re_;
    std::vector<double> im_;
    std::vector<double> mag_;                        // magnitude spectrum, size fftSize_/2+1

    // Smoothing / AGC / beat state carried across frames.
    float volSmthState_ = 0.0F;
    float agcPeak_ = 0.0F;
    float beatEnv_ = 0.0F;
    int beatCooldown_ = 0;

    // Outputs.
    std::array<std::uint8_t, kGeqChannels> bins_{};
    float volumeRaw_ = 0.0F;
    float volumeSmth_ = 0.0F;
    float majorPeak_ = 0.0F;
    float magnitude_ = 0.0F;
    bool beat_ = false;
};

}  // namespace cube

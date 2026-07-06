// Wave A — pure audio analysis (RMS volume + Goertzel frequency bands) driven
// by synthetic waveforms; no SDL involved.

#include "sensors/AudioAnalysis.h"

#include <cube/AudioAnalysis.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <span>
#include <vector>

namespace {

constexpr int kSampleRate = 44100;
constexpr int kWindow = 1024;

std::vector<std::int16_t> sine(double freq, int samples, double amplitude = 1.0) {
    std::vector<std::int16_t> out(static_cast<std::size_t>(samples));
    for (int n = 0; n < samples; ++n) {
        const double t = static_cast<double>(n) / kSampleRate;
        const double v = amplitude * std::sin(2.0 * std::numbers::pi * freq * t);
        out[static_cast<std::size_t>(n)] = static_cast<std::int16_t>(v * 32767.0);
    }
    return out;
}

TEST(AudioAnalysis, silenceIsZeroVolume) {
    const std::vector<std::int16_t> quiet(kWindow, 0);
    EXPECT_EQ(cube::detail::rmsVolume(quiet), 0);
}

TEST(AudioAnalysis, fullScaleSineIsLoud) {
    const auto loud = sine(1000.0, kWindow, 1.0);
    EXPECT_GT(cube::detail::rmsVolume(loud), 100);  // RMS of a full-scale sine
}

TEST(AudioAnalysis, quieterSineIsLowerVolume) {
    EXPECT_LT(cube::detail::rmsVolume(sine(1000.0, kWindow, 0.2)),
              cube::detail::rmsVolume(sine(1000.0, kWindow, 0.9)));
}

TEST(AudioAnalysis, emptyInputIsSafe) {
    EXPECT_EQ(cube::detail::rmsVolume({}), 0);
    EXPECT_TRUE(cube::detail::frequencyBands({}, 8, kSampleRate).empty() ||
                cube::detail::frequencyBands({}, 8, kSampleRate) ==
                    std::vector<std::uint8_t>(8, 0));
}

TEST(AudioAnalysis, bandCountIsHonoured) {
    EXPECT_EQ(cube::detail::frequencyBands(sine(1000.0, kWindow), 8, kSampleRate).size(), 8U);
    EXPECT_EQ(cube::detail::frequencyBands(sine(1000.0, kWindow), 4, kSampleRate).size(), 4U);
}

TEST(AudioAnalysis, toneEnergyLandsInTheMatchingBand) {
    // Bands are linear 0..Nyquist. Put a tone in the centre of band 1 (of 8)
    // and assert that band dominates. Nyquist = 22050; band width = 2756 Hz;
    // band 1 centre ≈ 1.5 * 2756 ≈ 4134 Hz.
    constexpr int kBands = 8;
    const double nyquist = kSampleRate / 2.0;
    const double bandWidth = nyquist / kBands;
    const double targetFreq = 1.5 * bandWidth;  // centre of band index 1

    const auto bands = cube::detail::frequencyBands(sine(targetFreq, kWindow), kBands, kSampleRate);
    ASSERT_EQ(bands.size(), 8U);
    const auto maxIt = std::max_element(bands.begin(), bands.end());
    const auto maxBand = static_cast<int>(std::distance(bands.begin(), maxIt));
    EXPECT_EQ(maxBand, 1) << "tone at " << targetFreq << " Hz should peak in band 1";
}

TEST(AudioAnalysis, silenceHasNoSpectralEnergy) {
    const std::vector<std::int16_t> quiet(kWindow, 0);
    const auto bands = cube::detail::frequencyBands(quiet, 8, kSampleRate);
    for (const auto b : bands) {
        EXPECT_EQ(b, 0);
    }
}

// ── cube::AudioAnalysis (WLED-compatible feature extractor) ──────────────────

int dominantGeqChannel(const cube::AudioAnalysis& a) {
    const auto g = a.geq();
    return static_cast<int>(std::distance(g.begin(), std::max_element(g.begin(), g.end())));
}

TEST(AudioAnalysisClass, powerOfTwoFftAndGeqWidth) {
    const cube::AudioAnalysis a(cube::AudioAnalysis::Config{.sampleRate = 44100, .fftSize = 1000});
    EXPECT_EQ(a.fftSize(), 512);  // rounded down to a power of two
    EXPECT_EQ(a.geq().size(), 16U);
    EXPECT_EQ(cube::AudioAnalysis::kGeqChannels, 16);
}

TEST(AudioAnalysisClass, silenceIsQuiet) {
    cube::AudioAnalysis a{};
    a.update(std::vector<std::int16_t>(kWindow, 0));
    EXPECT_FLOAT_EQ(a.volumeRaw(), 0.0F);
    EXPECT_FALSE(a.beat());
    for (const auto v : a.geq()) {
        EXPECT_EQ(v, 0);
    }
}

TEST(AudioAnalysisClass, emptyInputIsSafe) {
    cube::AudioAnalysis a{};
    a.update({});  // must not crash; outputs stay silent
    EXPECT_FLOAT_EQ(a.volumeRaw(), 0.0F);
    EXPECT_FALSE(a.beat());
}

TEST(AudioAnalysisClass, fullScaleToneIsLoud) {
    cube::AudioAnalysis a(cube::AudioAnalysis::Config{.agc = false});
    a.update(sine(1000.0, kWindow, 1.0));
    EXPECT_GT(a.volumeRaw(), 100.0F);
}

TEST(AudioAnalysisClass, louderToneRaisesVolume) {
    cube::AudioAnalysis quiet(cube::AudioAnalysis::Config{.agc = false});
    cube::AudioAnalysis loud(cube::AudioAnalysis::Config{.agc = false});
    quiet.update(sine(1000.0, kWindow, 0.2));
    loud.update(sine(1000.0, kWindow, 0.9));
    EXPECT_LT(quiet.volumeRaw(), loud.volumeRaw());
}

TEST(AudioAnalysisClass, majorPeakTracksTone) {
    cube::AudioAnalysis a(cube::AudioAnalysis::Config{.agc = false});
    a.update(sine(1000.0, kWindow, 0.8));
    EXPECT_NEAR(a.majorPeak(), 1000.0F, 60.0F);  // within ~1 FFT bin (43 Hz)
    a.update(sine(3000.0, kWindow, 0.8));
    EXPECT_NEAR(a.majorPeak(), 3000.0F, 60.0F);
}

TEST(AudioAnalysisClass, dominantChannelRisesWithFrequency) {
    // Log-spaced channels → a higher tone must dominate a higher-indexed band.
    cube::AudioAnalysis a(cube::AudioAnalysis::Config{.agc = false});
    a.update(sine(150.0, kWindow, 0.8));
    const int lowCh = dominantGeqChannel(a);
    a.update(sine(1500.0, kWindow, 0.8));
    const int midCh = dominantGeqChannel(a);
    a.update(sine(6000.0, kWindow, 0.8));
    const int highCh = dominantGeqChannel(a);
    EXPECT_LT(lowCh, midCh);
    EXPECT_LT(midCh, highCh);
}

TEST(AudioAnalysisClass, agcLiftsQuietMaterial) {
    cube::AudioAnalysis a(cube::AudioAnalysis::Config{.agc = true});
    const auto tone = sine(1000.0, kWindow, 0.05);  // ~ -26 dBFS
    for (int i = 0; i < 60; ++i) {
        a.update(tone);
    }
    EXPECT_GT(a.volumeRaw(), 0.0F);
    // Auto-gain should push the smoothed volume well above the raw level.
    EXPECT_GT(a.volumeSmth(), a.volumeRaw() * 2.0F);
}

TEST(AudioAnalysisClass, beatIsRefractory) {
    // Ten consecutive loud frames must not fire ten beats — the cooldown gates.
    cube::AudioAnalysis a{};
    const auto loud = sine(80.0, kWindow, 1.0);
    int beats = 0;
    for (int i = 0; i < 10; ++i) {
        a.update(loud);
        if (a.beat()) {
            ++beats;
        }
    }
    EXPECT_GE(beats, 1);
    EXPECT_LE(beats, 3);
}

}  // namespace

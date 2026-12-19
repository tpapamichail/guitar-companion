// Port of GuitarRigTests.swift (GuitarRigTests except insertsAnAudioUnitPlugin,
// which is WP9's; RigSettingsTests are WP1's) against the device-independent
// RigChain, plus the insert slot WP9 hosts plug-ins in.
#include <catch2/catch_test_macros.hpp>

#include "gc/studio/PitchDetector.h"
#include "gc/studio/RigChain.h"

#include <cmath>
#include <algorithm>
#include <functional>
#include <vector>

using gc::RigSettings;
using gc::studio::PitchDetector;
using gc::studio::RigChain;
using gc::studio::RigInsert;

namespace
{
constexpr double pi = 3.14159265358979323846;

/** Mono test signal pulled by the rig's offline input. */
struct Signal
{
    double sampleRate = 48000;
    std::function<float (int)> generator;
    int position = 0;

    void next (float* destination, int count)
    {
        for (int i = 0; i < count; ++i)
            destination[i] = generator (position + i);
        position += count;
    }

    static Signal sine (double frequency, float amplitude = 0.5f, double sampleRate = 48000)
    {
        return { sampleRate, [=] (int i)
                 { return amplitude * static_cast<float> (std::sin (2 * pi * frequency * i / sampleRate)); } };
    }
};

float peak (const juce::AudioBuffer<float>& b, int start = 0, int end = -1)
{
    end = end < 0 ? b.getNumSamples() : end;
    return b.getMagnitude (0, start, end - start);
}

/** Magnitude of `frequency` in channel 0 (Goertzel, over the second half to skip start-up). */
double magnitude (const juce::AudioBuffer<float>& b, double frequency, double sampleRate = 48000)
{
    const auto* x = b.getReadPointer (0);
    const int n = b.getNumSamples(), start = n / 2;
    const auto w = 2 * pi * frequency / sampleRate;
    double s1 = 0, s2 = 0;
    for (int i = start; i < n; ++i)
    {
        const auto s = x[i] + 2 * std::cos (w) * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return std::sqrt (s1 * s1 + s2 * s2 - 2 * std::cos (w) * s1 * s2) / (n - start);
}

/** Power outside the fundamental relative to the fundamental (THD+N), second half. */
double distortion (const juce::AudioBuffer<float>& b, double fundamental)
{
    const auto* x = b.getReadPointer (0);
    const int n = b.getNumSamples();
    double total = 0;
    for (int i = n / 2; i < n; ++i)
        total += static_cast<double> (x[i]) * x[i];
    total /= n - n / 2;
    const auto amplitude = 2 * magnitude (b, fundamental);
    const auto fundamentalPower = amplitude * amplitude / 2;
    return std::sqrt (std::max (0.0, total - fundamentalPower) / fundamentalPower);
}

RigChain::OfflineRender render (const RigSettings& settings, Signal signal, double seconds = 1,
                                const std::function<void (RigChain&)>& configure = {})
{
    RigChain rig;
    rig.prepare (signal.sampleRate, 1024);
    rig.setSettings (settings);
    if (configure)
        configure (rig);
    return rig.renderOffline ([&signal] (float* d, int n) { signal.next (d, n); }, seconds);
}

RigSettings flat()
{
    RigSettings s;
    s.outputVolume = 1;
    return s;
}

Signal burst()
{
    // A 20 ms burst at 0.1 s.
    return { 48000, [] (int i)
             { return i >= 4800 && i < 5760 ? 0.5f * static_cast<float> (std::sin (2 * pi * 440 * i / 48000.0)) : 0.0f; } };
}

/** Halves the signal and reports some latency, like a plug-in would. */
struct HalfGain final : RigInsert
{
    void prepare (double sampleRate, int maxBlockFrames) override
    {
        preparedRate = sampleRate;
        preparedBlock = maxBlockFrames;
    }
    void process (float* left, float* right, int frames) noexcept override
    {
        for (int i = 0; i < frames; ++i)
        {
            left[i] *= 0.5f;
            right[i] *= 0.5f;
        }
    }
    int latencySamples() const override { return 64; }

    double preparedRate = 0;
    int preparedBlock = 0;
};
} // namespace

TEST_CASE ("RigChain: flat settings pass the signal at unity gain", "[studio][rig]")
{
    const auto out = render (flat(), Signal::sine (220));
    REQUIRE (out.monitor.getNumSamples() == 48000);
    REQUIRE (out.monitor.getNumChannels() == 2);
    CHECK (std::abs (peak (out.monitor, 24000) - 0.5f) < 0.03f);
    CHECK (std::abs (out.monitor.getMagnitude (1, 24000, 24000) - 0.5f) < 0.03f);
}

TEST_CASE ("RigChain: input gain scales the signal", "[studio][rig]")
{
    auto s = flat();
    s.inputGainDB = 6;
    const auto out = render (s, Signal::sine (220, 0.25f));
    CHECK (std::abs (peak (out.monitor, 24000) - 0.25f * 1.995f) < 0.03f);
}

TEST_CASE ("RigChain: output volume scales what is heard, not what is captured", "[studio][rig]")
{
    auto s = flat();
    s.outputVolume = 0.5f;
    const auto out = render (s, Signal::sine (220));
    CHECK (std::abs (peak (out.monitor, 24000) - 0.25f) < 0.02f);
    CHECK (std::abs (peak (out.capture, 24000) - 0.5f) < 0.03f);
}

TEST_CASE ("RigChain: monitoring off silences output but still captures", "[studio][rig]")
{
    auto s = flat();
    s.monitoring = false;
    const auto out = render (s, Signal::sine (220));
    CHECK (peak (out.monitor) < 1e-4f);
    CHECK (out.capture.getNumSamples() >= 40000);
    CHECK (peak (out.capture) > 0.4f);
}

TEST_CASE ("RigChain: dry input feeds the tuner regardless of effects", "[studio][rig]")
{
    auto s = flat();
    s.drive = 1;
    s.reverbMix = 1;
    const auto out = render (s, Signal::sine (110));
    REQUIRE (out.dry.size() >= 40000);
    const auto pitch = PitchDetector::detect (out.dry.data() + out.dry.size() - 4096, 4096, 48000);
    REQUIRE (pitch.has_value());
    CHECK (std::abs (pitch->frequency - 110) < 0.5);
}

TEST_CASE ("RigChain: drive adds harmonics", "[studio][rig]")
{
    const auto clean = render (flat(), Signal::sine (220));
    auto s = flat();
    s.drive = 0.8f;
    const auto driven = render (s, Signal::sine (220));
    CHECK (distortion (clean.monitor, 220) < 0.01);
    CHECK (distortion (driven.monitor, 220) > 0.1);
}

TEST_CASE ("RigChain: treble cut attenuates highs only", "[studio][rig]")
{
    auto s = flat();
    s.treble = -12;
    const auto highFlat = magnitude (render (flat(), Signal::sine (6000, 0.2f)).monitor, 6000);
    const auto highCut = magnitude (render (s, Signal::sine (6000, 0.2f)).monitor, 6000);
    const auto lowFlat = magnitude (render (flat(), Signal::sine (150, 0.2f)).monitor, 150);
    const auto lowCut = magnitude (render (s, Signal::sine (150, 0.2f)).monitor, 150);
    CHECK (20 * std::log10 (highCut / highFlat) < -8);
    CHECK (std::abs (20 * std::log10 (lowCut / lowFlat)) < 1);
}

TEST_CASE ("RigChain: bass and mid controls act on their bands", "[studio][rig]")
{
    auto s = flat();
    s.bass = 12;
    s.mid = -12;
    const auto lowFlat = magnitude (render (flat(), Signal::sine (60, 0.1f)).monitor, 60);
    const auto lowBoost = magnitude (render (s, Signal::sine (60, 0.1f)).monitor, 60);
    const auto midFlat = magnitude (render (flat(), Signal::sine (800, 0.1f)).monitor, 800);
    const auto midCut = magnitude (render (s, Signal::sine (800, 0.1f)).monitor, 800);
    CHECK (20 * std::log10 (lowBoost / lowFlat) > 8);
    CHECK (20 * std::log10 (midCut / midFlat) < -10);
}

TEST_CASE ("RigChain: delay repeats the input", "[studio][rig]")
{
    // With a 250 ms delay an echo of the 0.1 s burst appears near 0.35 s.
    auto s = flat();
    s.delayMix = 0.5f;
    s.delayTime = 0.25;
    s.delayFeedback = 0;
    const auto out = render (s, burst(), 0.6);
    CHECK (peak (out.monitor, 16800, 17800) > 0.1f);
    const auto dry = render (flat(), burst(), 0.6);
    CHECK (peak (dry.monitor, 16800, 17800) < 0.01f);
}

TEST_CASE ("RigChain: reverb adds a tail after the input stops", "[studio][rig]")
{
    auto s = flat();
    s.reverbMix = 0.5f;
    const auto wet = render (s, burst(), 0.6);
    const auto dry = render (flat(), burst(), 0.6);
    CHECK (peak (wet.monitor, 9600, 14400) > 0.005f); // 100–200 ms after the burst ended
    CHECK (peak (dry.monitor, 9600, 14400) < 1e-6f);
}

TEST_CASE ("RigChain: settings changed while running reach the audio", "[studio][rig]")
{
    RigChain rig;
    rig.prepare (48000, 1024);
    rig.setSettings (flat());
    auto signal = Signal::sine (220);
    const auto pull = [&signal] (float* d, int n) { signal.next (d, n); };
    const auto before = rig.renderOffline (pull, 0.5);
    auto s = flat();
    s.inputGainDB = -6;
    rig.setSettings (s);
    CHECK (rig.settings().inputGainDB == -6);
    const auto after = rig.renderOffline (pull, 0.5);
    CHECK (std::abs (peak (before.monitor, 12000) - 0.5f) < 0.03f);
    CHECK (std::abs (peak (after.monitor, 12000) - 0.5f * 0.501f) < 0.03f);
}

TEST_CASE ("RigChain: settings are clamped", "[studio][rig]")
{
    RigChain rig;
    auto s = flat();
    s.drive = 3;
    s.inputGainDB = 100;
    rig.setSettings (s);
    CHECK (rig.settings() == s.clamped());
}

TEST_CASE ("RigChain: an insert processes the captured signal and adds its latency", "[studio][rig]")
{
    HalfGain half;
    const auto out = render (flat(), Signal::sine (220), 1, [&half] (RigChain& rig) { rig.setInsert (&half); });
    CHECK (half.preparedRate == 48000);
    CHECK (half.preparedBlock == 1024);
    CHECK (std::abs (peak (out.capture, 24000) - 0.25f) < 0.02f);
    CHECK (std::abs (peak (out.monitor, 24000) - 0.25f) < 0.02f);
    // The tuner still hears the guitar before the effects.
    CHECK (std::abs (*std::max_element (out.dry.begin() + 24000, out.dry.end()) - 0.5f) < 0.03f);

    RigChain rig;
    rig.setInsert (&half);
    CHECK (rig.latencySamples() == 64);
    rig.setInsert (nullptr);
    CHECK (rig.latencySamples() == 0);
}

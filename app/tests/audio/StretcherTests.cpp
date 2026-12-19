// New in the JUCE port: the Signalsmith Stretch wrapper that replaces
// AVAudioUnitTimePitch. Numeric checks mirror ExportOptionsTests.swift
// (duration ratio, pitch by zero crossings) plus latency alignment.
#include <catch2/catch_test_macros.hpp>

#include "gc/audio/Stretcher.h"
#include "support/AudioTestSupport.h"

#include <cmath>
#include <vector>

using gc::audio::Stretcher;
using gc::audio::WriterSpec;
using gc::test::readAll;
using gc::test::TempDirectory;
using gc::test::zeroCrossingFrequency;

namespace
{
constexpr double sampleRate = 44100.0;

float tone440 (juce::int64 n, double sr)
{
    return 0.4f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * static_cast<double> (n) / sr));
}

/** Silence with a 2 ms Hann-windowed 2 kHz burst centred at `centre` seconds. */
gc::test::SampleFunction burstAt (double centre)
{
    return [centre] (juce::int64 n, double sr) -> float
    {
        const auto t = static_cast<double> (n) / sr - centre;
        constexpr double halfWidth = 0.001;
        if (std::abs (t) >= halfWidth)
            return 0.0f;
        const auto window = 0.5 * (1.0 + std::cos (juce::MathConstants<double>::pi * t / halfWidth));
        return static_cast<float> (0.9 * window * std::cos (2.0 * juce::MathConstants<double>::pi * 2000.0 * t));
    };
}

/** Time (s) of the loudest sample of channel 0. */
double peakTime (const gc::test::LoadedAudio& audio)
{
    const auto* x = audio.buffer.getReadPointer (0);
    int best = 0;
    for (int i = 1; i < audio.buffer.getNumSamples(); ++i)
        if (std::abs (x[i]) > std::abs (x[best]))
            best = i;
    return best / audio.sampleRate;
}

double measuredFrequency (const gc::test::LoadedAudio& audio)
{
    const auto frames = audio.buffer.getNumSamples();
    return zeroCrossingFrequency (audio.buffer, audio.sampleRate, 22050, frames - 22050);
}
} // namespace

TEST_CASE ("Stretcher: a slowed file is longer but keeps the pitch", "[audio][stretcher]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "in.wav", 2.0, sampleRate, 2, tone440);
    Stretcher::processFile (dir / "in.wav", dir / "slow.wav", 0.5, 0.0, WriterSpec::scratch());

    const auto out = readAll (dir / "slow.wav");
    CHECK (out.buffer.getNumSamples() == 176400); // round(88200 / 0.5)
    CHECK (out.buffer.getNumChannels() == 2);
    CHECK (out.sampleRate == sampleRate);
    CHECK (std::abs (out.buffer.getNumSamples() / out.sampleRate - 4.0) < 0.05);
    CHECK (std::abs (measuredFrequency (out) - 440.0) < 5.0);
}

TEST_CASE ("Stretcher: transposing by an octave keeps the length", "[audio][stretcher]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "in.wav", 2.0, sampleRate, 2, tone440);
    Stretcher::processFile (dir / "in.wav", dir / "up.wav", 1.0, 12.0, WriterSpec::scratch());

    const auto out = readAll (dir / "up.wav");
    CHECK (out.buffer.getNumSamples() == 88200);
    CHECK (std::abs (out.buffer.getNumSamples() / out.sampleRate - 2.0) < 0.05);
    CHECK (std::abs (measuredFrequency (out) - 880.0) < 10.0);
}

TEST_CASE ("Stretcher: rate and pitch combine", "[audio][stretcher]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "in.wav", 3.0, sampleRate, 1, tone440);
    Stretcher::processFile (dir / "in.wav", dir / "fast-down.wav", 1.5, -12.0, WriterSpec::scratch());

    const auto out = readAll (dir / "fast-down.wav");
    CHECK (out.buffer.getNumChannels() == 1);
    CHECK (out.buffer.getNumSamples() == 88200); // round(132300 / 1.5)
    CHECK (std::abs (measuredFrequency (out) - 220.0) < 5.0);
}

TEST_CASE ("Stretcher: offline rate and pitch are clamped to the offline limits", "[audio][stretcher]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "in.wav", 1.0, sampleRate, 1, tone440);
    Stretcher::processFile (dir / "in.wav", dir / "fast.wav", 10.0, 0.0, WriterSpec::scratch());
    CHECK (readAll (dir / "fast.wav").buffer.getNumSamples() == 11025); // rate clamped to 4
    Stretcher::processFile (dir / "in.wav", dir / "slow.wav", 0.01, 0.0, WriterSpec::scratch());
    CHECK (readAll (dir / "slow.wav").buffer.getNumSamples() == 176400); // rate clamped to 0.25
}

TEST_CASE ("Stretcher: returns the output peak and honours the writer spec", "[audio][stretcher]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "in.wav", 2.0, sampleRate, 2, tone440);
    const auto peak = Stretcher::processFile (dir / "in.wav", dir / "out.wav", 0.75, 3.0,
                                              { gc::audio::FileType::wav, gc::audio::SampleFormat::int24 });
    const auto out = readAll (dir / "out.wav");
    CHECK (out.bitsPerSample == 24);
    CHECK_FALSE (out.usesFloatingPointData);
    CHECK (peak > 0.3f);
    CHECK (peak < 0.6f);
    CHECK (std::abs (gc::test::audioPeak (out.buffer) - peak) < 1.0e-4f);
}

TEST_CASE ("Stretcher: latency compensation aligns a transient", "[audio][stretcher]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "click.wav", 2.0, sampleRate, 1, burstAt (0.5));

    for (const auto [rate, semitones, expected] : { std::tuple { 1.0, 0.0, 0.5 }, { 1.0, 7.0, 0.5 }, { 0.5, 0.0, 1.0 } })
    {
        INFO ("rate " << rate << ", semitones " << semitones);
        Stretcher::processFile (dir / "click.wav", dir / "out.wav", rate, semitones, WriterSpec::scratch());
        CHECK (std::abs (peakTime (readAll (dir / "out.wav")) - expected) < 0.002);
    }
}

TEST_CASE ("Stretcher: offline output is deterministic", "[audio][stretcher]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "in.wav", 1.0, sampleRate, 2, tone440);
    Stretcher::processFile (dir / "in.wav", dir / "a.wav", 0.8, 2.0, WriterSpec::scratch());
    Stretcher::processFile (dir / "in.wav", dir / "b.wav", 0.8, 2.0, WriterSpec::scratch());
    CHECK ((dir / "a.wav").hasIdenticalContentTo (dir / "b.wav"));
}

TEST_CASE ("Stretcher: a missing source throws and writes nothing", "[audio][stretcher]")
{
    TempDirectory dir;
    CHECK_THROWS_AS (Stretcher::processFile (dir / "missing.wav", dir / "out.wav", 1.0, 0.0, WriterSpec::scratch()),
                     std::runtime_error);
    CHECK_FALSE ((dir / "out.wav").exists());
}

TEST_CASE ("Stretcher: streaming keeps the pitch at a faster rate and transposes", "[audio][stretcher]")
{
    for (const auto [rate, semitones, frequency] : { std::tuple { 1.25, 0.0, 440.0 }, { 0.8, 12.0, 880.0 } })
    {
        INFO ("rate " << rate << ", semitones " << semitones);
        constexpr int channels = 2, block = 512, inputFrames = 4 * 44100;
        std::vector<float> source (inputFrames);
        for (int n = 0; n < inputFrames; ++n)
            source[static_cast<size_t> (n)] = tone440 (n, sampleRate);

        Stretcher stretcher;
        stretcher.prepare (channels, sampleRate, block);
        stretcher.setTransposeSemitones (static_cast<float> (semitones));
        stretcher.reset();

        // Pre-roll, then blocks whose input length follows the rate.
        int consumed = stretcher.outputSeekLength (rate);
        {
            const float* in[] = { source.data(), source.data() };
            stretcher.outputSeek (in, consumed);
        }
        juce::AudioBuffer<float> output (channels, 0);
        std::vector<float> left (block), right (block);
        double wanted = consumed;
        while (true)
        {
            wanted += block * rate;
            const auto next = static_cast<int> (std::llround (wanted));
            if (next > inputFrames)
                break;
            const float* in[] = { source.data() + consumed, source.data() + consumed };
            float* out[] = { left.data(), right.data() };
            stretcher.process (in, next - consumed, out, block);
            consumed = next;
            const auto start = output.getNumSamples();
            output.setSize (channels, start + block, true);
            output.copyFrom (0, start, left.data(), block);
            output.copyFrom (1, start, right.data(), block);
        }

        // Output length follows the rate; the pitch follows only the transposition.
        CHECK (std::abs (output.getNumSamples() * rate - inputFrames) < block * rate * 4 + 8192);
        CHECK (std::abs (zeroCrossingFrequency (output, sampleRate, 22050, output.getNumSamples() - 4096) - frequency)
               < frequency / 80.0);
        // Both channels carry the same signal (up to Signalsmith's per-channel
        // phase prediction, about 1e-5 here).
        CHECK (std::abs (output.getMagnitude (0, 22050, 4096) - output.getMagnitude (1, 22050, 4096)) < 1.0e-3f);
    }
}

TEST_CASE ("Stretcher: latencies are reported once prepared", "[audio][stretcher]")
{
    Stretcher stretcher;
    stretcher.prepare (2, 48000.0, 256);
    CHECK (stretcher.inputLatency() > 0);
    CHECK (stretcher.outputLatency() > 0);
    CHECK (stretcher.outputSeekLength (1.0) == stretcher.inputLatency() + stretcher.outputLatency());
    CHECK (stretcher.numChannels() == 2);
}

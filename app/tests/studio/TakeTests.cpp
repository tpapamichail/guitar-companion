// Port of TakeTests.swift: TakeRendererTests and TakeRecorderTests (SongTakesTests
// is WP1's, TakePlaybackTests WP5b's), plus the synthetic-capture alignment check
// from ROADMAP Phase 4 (a burst recorded at 75 % speed and −2 semitones).
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "gc/studio/TakeAlignment.h"
#include "gc/studio/TakeRecorder.h"
#include "gc/studio/TakeRenderer.h"
#include "support/AudioTestSupport.h"

#include <chrono>
#include <cmath>
#include <optional>
#include <string>
#include <thread>
#include <vector>

using gc::studio::RawTake;
using gc::studio::TakeAlignment;
using gc::studio::TakeRenderer;
using gc::studio::TakeError;
using gc::studio::TakeRecorder;
using gc::test::readAll;
using gc::test::TempDirectory;

namespace
{
constexpr double pi = 3.14159265358979323846;

/** First time (s) the 2 ms RMS of channel 0 exceeds `threshold`. */
std::optional<double> firstOnset (const juce::AudioBuffer<float>& b, double sr, float threshold = 0.05f)
{
    const auto* x = b.getReadPointer (0);
    const auto win = static_cast<int> (0.002 * sr);
    for (int i = 0; i + win < b.getNumSamples(); i += win)
    {
        float sum = 0;
        for (int j = i; j < i + win; ++j)
            sum += x[j] * x[j];
        if (std::sqrt (sum / static_cast<float> (win)) > threshold)
            return i / sr;
    }
    return std::nullopt;
}

/** First sample index whose magnitude exceeds `threshold`. */
std::optional<int> firstSampleAbove (const juce::AudioBuffer<float>& b, float threshold)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
        if (std::abs (b.getSample (0, i)) > threshold)
            return i;
    return std::nullopt;
}

/** Mono raw capture (float WAV) with a 30 ms burst of `frequency` at `burstAt` seconds. */
void writeRaw (const juce::File& file, double seconds, double burstAt, double sampleRate = 48000,
               double frequency = 440)
{
    const auto start = static_cast<juce::int64> (burstAt * sampleRate);
    const auto end = start + static_cast<juce::int64> (0.03 * sampleRate);
    gc::test::writeTone (file, seconds, sampleRate, 1,
                         [=] (juce::int64 i, double sr)
                         {
                             return i >= start && i < end
                                        ? 0.6f * static_cast<float> (std::sin (2 * pi * frequency * static_cast<double> (i - start) / sr))
                                        : 0.0f;
                         });
}

template <typename Function>
std::optional<TakeError::Kind> takeErrorOf (Function&& function)
{
    try
    {
        function();
    }
    catch (const TakeError& error)
    {
        return error.kind();
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("TakeRecorder: writes mono and remembers the first timestamp", "[studio][takes]")
{
    TempDirectory dir;
    const auto file = dir / "raw.wav";
    TakeRecorder recorder (file, 48000);
    std::vector<float> left (1024, 0.2f), right (1024, 0.4f);
    const float* channels[] = { left.data(), right.data() };
    for (int n = 0; n < 3; ++n)
        recorder.append (channels, 2, 1024, 1000000 + n * 1024);
    const auto raw = recorder.finish();
    CHECK (raw.firstCaptureSample == 1000000);
    CHECK (raw.frames == 3 * 1024);
    CHECK (raw.sampleRate == 48000);
    CHECK (raw.file == file);
    const auto audio = readAll (file);
    CHECK (audio.buffer.getNumChannels() == 1);
    CHECK (audio.buffer.getNumSamples() == 3 * 1024);
    CHECK (std::abs (audio.buffer.getSample (0, 100) - 0.3f) < 1e-4f);
}

TEST_CASE ("TakeRecorder: empty recording throws", "[studio][takes]")
{
    TempDirectory dir;
    TakeRecorder recorder (dir / "raw.wav", 48000);
    CHECK (takeErrorOf ([&] { recorder.finish(); }) == TakeError::Kind::empty);
}

TEST_CASE ("TakeRecorder: an audio thread's blocks reach the file in order", "[studio][takes]")
{
    TempDirectory dir;
    const auto file = dir / "raw.wav";
    TakeRecorder recorder (file, 48000, 48000 * 4);
    constexpr int block = 256, blocks = 500; // 128000 frames, more than the FIFO holds at once
    std::thread audioThread ([&]
                             {
                                 std::vector<float> mono (block);
                                 const float* channels[] = { mono.data() };
                                 for (int b = 0; b < blocks; ++b)
                                 {
                                     for (int i = 0; i < block; ++i)
                                         mono[static_cast<size_t> (i)] = static_cast<float> ((b * block + i) % 1000) / 1000.0f;
                                     recorder.append (channels, 1, block, 5000 + b * block);
                                     if (b % 50 == 0)
                                         std::this_thread::sleep_for (std::chrono::milliseconds (2));
                                 }
                             });
    audioThread.join();
    const auto raw = recorder.finish();
    CHECK (raw.droppedFrames == 0);
    CHECK (raw.frames == block * blocks);
    CHECK (raw.firstCaptureSample == 5000);
    const auto audio = readAll (file);
    REQUIRE (audio.buffer.getNumSamples() == block * blocks);
    int mismatches = 0;
    for (int i = 0; i < block * blocks; ++i)
        if (std::abs (audio.buffer.getSample (0, i) - static_cast<float> (i % 1000) / 1000.0f) > 1e-6f)
            ++mismatches;
    CHECK (mismatches == 0);
}

TEST_CASE ("TakeRecorder: appends after finish are ignored", "[studio][takes]")
{
    TempDirectory dir;
    TakeRecorder recorder (dir / "raw.wav", 44100);
    std::vector<float> mono (64, 0.5f);
    const float* channels[] = { mono.data() };
    recorder.append (channels, 1, 64, 0);
    const auto raw = recorder.finish();
    recorder.append (channels, 1, 64, 64);
    CHECK (raw.frames == 64);
    CHECK (readAll (raw.file).buffer.getNumSamples() == 64);
}

TEST_CASE ("TakeError: messages match the Swift app", "[studio][takes]")
{
    CHECK (std::string (TakeError (TakeError::Kind::empty).what()) == "Nothing was recorded.");
    CHECK (std::string (TakeError (TakeError::Kind::outsideSong).what()) == "The recording does not overlap the song.");
    CHECK (std::string (TakeError (TakeError::Kind::conversionFailed).what()) == "The recording could not be converted.");
}

TEST_CASE ("TakeRenderer: places the take on the song timeline", "[studio][takes]")
{
    // (song start of the first raw sample, practice rate, burst in raw time, expected song time)
    const auto [start, rate, burst, expected] = GENERATE (table<double, double, double, double> ({
        { 2.0, 1.0, 0.5, 2.5 },
        { -0.3, 1.0, 0.5, 0.2 },
        { 2.0, 0.5, 1.0, 2.5 },
        { 1.0, 1.25, 0.8, 2.0 },
    }));
    CAPTURE (start, rate, burst, expected);
    TempDirectory dir;
    const auto raw = dir / "raw.wav", out = dir / "take.wav";
    writeRaw (raw, 2, burst);
    const auto placed = TakeRenderer::render (raw, start, rate, 0, 5 * 44100, 44100, out);
    const auto audio = readAll (out);
    CHECK (audio.buffer.getNumSamples() == 5 * 44100);
    CHECK (audio.sampleRate == 44100);
    CHECK (audio.buffer.getNumChannels() == 1);
    const auto onset = firstOnset (audio.buffer, audio.sampleRate);
    REQUIRE (onset.has_value());
    CAPTURE (*onset);
    CHECK (std::abs (*onset - expected) < 0.02);
    CHECK (std::abs (placed.start - std::max (0.0, start)) < 0.01);
    CHECK (std::abs (placed.end - std::min (5.0, start + 2 * rate)) < 0.02);
}

TEST_CASE ("TakeRenderer: take entirely outside the song is rejected", "[studio][takes]")
{
    TempDirectory dir;
    const auto raw = dir / "raw.wav";
    writeRaw (raw, 1, 0.5);
    CHECK (takeErrorOf ([&] { TakeRenderer::render (raw, 6, 1, 0, 5 * 44100, 44100, dir / "t.wav"); })
           == TakeError::Kind::outsideSong);
    CHECK (takeErrorOf ([&] { TakeRenderer::render (raw, -1.5, 1, 0, 5 * 44100, 44100, dir / "t.wav"); })
           == TakeError::Kind::outsideSong);
    CHECK_FALSE ((dir / "t.wav").exists());
}

TEST_CASE ("TakeRenderer: writes 24-bit mono, replaces the destination and leaves no partial file", "[studio][takes]")
{
    TempDirectory dir;
    const auto raw = dir / "raw.wav", out = dir / "take.wav";
    writeRaw (raw, 1, 0.2);
    gc::test::writeTone (out, 0.1); // an older file at the destination
    TakeRenderer::render (raw, 0.5, 1, 0, 3 * 44100, 44100, out);
    const auto audio = readAll (out);
    CHECK (audio.bitsPerSample == 24);
    CHECK_FALSE (audio.usesFloatingPointData);
    CHECK (audio.buffer.getNumChannels() == 1);
    CHECK (audio.buffer.getNumSamples() == 3 * 44100);
    CHECK_FALSE ((dir / ".take.wav.partial").exists());
    CHECK (dir.file().findChildFiles (juce::File::findFiles, false, "*", juce::File::FollowSymlinks::no).size() == 2);
}

TEST_CASE ("TakeRenderer: resampling to the stems' rate keeps sample accuracy", "[studio][takes]")
{
    TempDirectory dir;
    const auto raw = dir / "raw.wav", out = dir / "take.wav";
    writeRaw (raw, 1, 0.5, 48000, 1000); // starts at phase 0: first |x| > 0.3 within 0.1 ms
    TakeRenderer::render (raw, 0.25, 1, 0, 2 * 44100, 44100, out);
    const auto audio = readAll (out);
    const auto first = firstSampleAbove (audio.buffer, 0.3f);
    REQUIRE (first.has_value());
    const auto expected = (0.25 + 0.5) * 44100;
    CHECK (std::abs (*first - expected) < 0.00025 * 44100 + 3); // ±0.25 ms plus the sine's rise
}

TEST_CASE ("TakeRenderer: a synthetic capture at 75 % speed and -2 semitones lands on its song position", "[studio][takes]")
{
    // The guitarist plays a burst exactly when song time 2.5 s sounds. Recording
    // runs at 75 % speed, transposed down 2 semitones, captured at 48 kHz with
    // device latencies and a user correction; the stems are 44.1 kHz.
    constexpr double captureRate = 48000, songRate = 44100, rate = 0.75, pitch = -2, burstSongTime = 2.5;
    TakeAlignment alignment;
    alignment.sampleRate = captureRate;
    alignment.startSample = 100000;
    alignment.songTimeAtStart = 1.0;
    alignment.rate = rate;
    alignment.inputLatencySamples = 256;
    alignment.outputLatencySamples = 512;
    alignment.userCorrectionSeconds = 0.003;
    const std::int64_t firstCaptureSample = alignment.startSample + 300;

    // When song time X is heard, then the capture clock reads
    // start + (X − songTimeAtStart) / rate · sr + output latency; the played note
    // arrives input latency (and the unmeasured part the user corrects) later.
    const auto arrival = static_cast<double> (alignment.startSample)
                         + (burstSongTime - alignment.songTimeAtStart) / rate * captureRate
                         + alignment.outputLatencySamples + alignment.inputLatencySamples
                         + alignment.userCorrectionSeconds * captureRate;
    const auto burstInRaw = (arrival - static_cast<double> (firstCaptureSample)) / captureRate;

    TempDirectory dir;
    const auto raw = dir / "raw.wav", out = dir / "take.wav";
    writeRaw (raw, 4, burstInRaw, captureRate, 440 * std::pow (2.0, pitch / 12));
    const auto songStart = alignment.songStart (firstCaptureSample);
    const auto placed = TakeRenderer::render (raw, songStart, rate, pitch, 6 * 44100, songRate, out);

    const auto audio = readAll (out);
    REQUIRE (audio.buffer.getNumSamples() == 6 * 44100);
    // Onset at half the burst's RMS (0.6 / √2 / 2): Signalsmith Stretch smears a
    // faint pre-echo ~15 ms ahead of a transient, which the Swift test's 0.05
    // threshold would pick up (AVAudioUnitTimePitch smeared less). ROADMAP: 3 ms.
    const auto onset = firstOnset (audio.buffer, songRate, 0.2f);
    REQUIRE (onset.has_value());
    CAPTURE (*onset, songStart);
    CHECK (std::abs (*onset - burstSongTime) < 0.003);
    CHECK (std::abs (placed.start - songStart) < 0.001);
    CHECK (std::abs (placed.end - (songStart + 4 * rate)) < 0.002);
    // The transposition was undone: the burst is back at 440 Hz.
    const auto from = static_cast<int> ((burstSongTime + 0.005) * songRate);
    const auto measured = gc::test::zeroCrossingFrequency (audio.buffer, songRate, from, from + static_cast<int> (0.025 * songRate));
    CHECK (std::abs (measured - 440) < 45);
}

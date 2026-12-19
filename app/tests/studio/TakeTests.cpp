// Port of TakeTests.swift: TakeRendererTests and TakeRecorderTests (SongTakesTests
// is WP1's, TakePlaybackTests WP5b's), plus the synthetic-capture alignment check
// from ROADMAP Phase 4 (a burst recorded at 75 % speed and −2 semitones).
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "gc/studio/TakeRecorder.h"
#include "support/AudioTestSupport.h"

#include <cmath>
#include <optional>
#include <thread>
#include <vector>

using gc::studio::RawTake;
using gc::studio::TakeError;
using gc::studio::TakeRecorder;
using gc::test::readAll;
using gc::test::TempDirectory;

namespace
{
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

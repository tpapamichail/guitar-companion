// RealtimeClockTests.swift re-expressed for the JUCE engine (ARCHITECTURE
// decision 16, re-evaluated in the port plan §3): the position advances only
// through rendered frames, so a device restart (audioDeviceStopped →
// audioDeviceAboutToStart) resumes from the same frame. No audio device is
// needed: the device callbacks are driven directly. New: the render callback is
// independent of the block size, coalesces message-thread requests, and never
// allocates (counted with a replaced global operator new on the render thread).
// WP5b adds the same checks with the stretcher, the click and take lanes and a
// count-in, a device restart at another sample rate during a count-in, and the
// block-size independence of the playhead while stretching.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/CountIn.h"
#include "gc/audio/ClickTrack.h"
#include "gc/audio/PlaybackEngine.h"
#include "support/AudioTestSupport.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <new>
#include <thread>

using gc::LoopRegion;
using gc::MixerState;
using gc::StemKind;
using gc::audio::PlaybackEngine;
using gc::test::TempDirectory;
using gc::test::writeTone;

// MARK: - Allocation counting (this test binary only)

namespace
{
thread_local bool countingAllocations = false;
std::atomic<int> allocationCount { 0 };

struct AllocationCounter
{
    AllocationCounter()
    {
        allocationCount = 0;
        countingAllocations = true;
    }
    ~AllocationCounter() { countingAllocations = false; }
    int count() const { return allocationCount.load(); }
};
} // namespace

void* operator new (std::size_t size)
{
    if (countingAllocations)
        ++allocationCount;
    if (auto* p = std::malloc (size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

void operator delete (void* p) noexcept
{
    if (countingAllocations && p != nullptr)
        ++allocationCount;
    std::free (p);
}

void operator delete (void* p, std::size_t) noexcept
{
    if (countingAllocations && p != nullptr)
        ++allocationCount;
    std::free (p);
}

namespace
{
constexpr double rate = 44100.0;
constexpr float twoPi = 2.0f * juce::MathConstants<float>::pi;

float rms (const juce::AudioBuffer<float>& b)
{
    double sum = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            sum += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
    return b.getNumSamples() == 0 ? 0.0f : static_cast<float> (std::sqrt (sum / (b.getNumSamples() * b.getNumChannels())));
}

float envelopeTone (juce::int64 i, double sr)
{
    const auto t = static_cast<float> (i) / static_cast<float> (sr);
    return 0.3f * std::sin (twoPi * 220 * t) * (0.5f + 0.5f * std::sin (twoPi * 1.3f * t));
}

std::map<StemKind, juce::File> cancellingStems (const TempDirectory& dir, double seconds = 5)
{
    const auto a = dir / "vocals.wav", b = dir / "instrumental.wav";
    writeTone (a, seconds, rate, 2, envelopeTone);
    writeTone (b, seconds, rate, 2, [] (juce::int64 i, double sr) { return -envelopeTone (i, sr); });
    return { { StemKind::vocals, a }, { StemKind::instrumental, b } };
}

/** Drives render() like a device callback for `frames` frames in blocks of `block`. */
juce::AudioBuffer<float> runDevice (PlaybackEngine& engine, int frames, int block)
{
    juce::AudioBuffer<float> out (2, frames);
    for (int start = 0; start < frames; start += block)
        engine.render (out, start, std::min (block, frames - start));
    return out;
}
} // namespace

TEST_CASE ("a device restart resumes from the same position", "[audio][clock]")
{
    TempDirectory dir;
    PlaybackEngine engine;
    engine.load (cancellingStems (dir));
    engine.prepareToPlay (rate, 512);
    engine.play();
    (void) runDevice (engine, 30870, 512); // 0.7 s
    const auto before = engine.currentTime();
    CHECK (before > 0.4);
    // The device stops (e.g. the output device changed) and starts again with another block size.
    engine.releaseResources();
    CHECK (engine.isPlaying());
    CHECK (engine.currentTime() == before);
    engine.prepareToPlay (rate, 256);
    CHECK (engine.isPlaying());
    CHECK (engine.currentTime() == before);
    const auto out = runDevice (engine, 13230, 256); // 0.3 s
    CHECK (engine.currentTime() >= before);
    CHECK (std::abs (engine.currentTime() - before - 0.3) < 0.001);
    CHECK (rms (out) < 1e-5f);
    engine.stop();
}

TEST_CASE ("requests made while the device is stopped apply when it starts", "[audio][clock]")
{
    TempDirectory dir;
    PlaybackEngine engine;
    engine.load (cancellingStems (dir));
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer[StemKind::instrumental].isMuted = true;
    engine.apply (mixer);
    engine.seek (1.0);
    engine.setLoop (LoopRegion::make (1.0, 1.5));
    engine.play();
    CHECK (engine.isPlaying());
    CHECK (engine.currentTime() == 1.0);
    engine.prepareToPlay (rate, 1024);
    (void) runDevice (engine, 33075, 1024); // 0.75 s: 1.0 → 1.5 → 1.25
    CHECK (std::abs (engine.currentTime() - 1.25) < 0.001);
    CHECK (engine.isLooping());
}

TEST_CASE ("requests between two blocks coalesce to the last one", "[audio][clock]")
{
    TempDirectory dir;
    PlaybackEngine engine;
    engine.load (cancellingStems (dir));
    engine.prepareToPlay (rate, 512);
    engine.play();
    (void) runDevice (engine, 4410, 512);
    engine.seek (2.0);
    engine.pause();
    engine.play(); // continues from 2.0, not from where the device was
    CHECK (engine.currentTime() == 2.0);
    engine.seek (3.0);
    engine.seek (1.0);
    CHECK (engine.currentTime() == 1.0);
    const auto out = runDevice (engine, 4410, 512);
    CHECK (std::abs (engine.currentTime() - 1.1) < 0.001);
    CHECK (rms (out) < 1e-5f);
}

TEST_CASE ("rendering does not depend on the block size", "[audio][clock]")
{
    TempDirectory dir;
    const auto stems = cancellingStems (dir);
    const auto render = [&stems] (int block)
    {
        PlaybackEngine engine;
        engine.load (stems);
        MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
        mixer[StemKind::instrumental].volume = 0.4f;
        mixer[StemKind::vocals].pan = -0.3f;
        engine.apply (mixer);
        engine.setLoop (LoopRegion::make (0.5, 0.9));
        engine.prepareToPlay (rate, block);
        engine.play();
        auto first = runDevice (engine, 44100, block); // fixed frame counts, independent of the block
        engine.setLoop (std::nullopt);
        engine.seek (3.0);
        auto second = runDevice (engine, 22050, block);
        return std::pair { std::move (first), std::move (second) };
    };
    const auto reference = render (4096);
    for (const int block : { 64, 333, 1024 })
    {
        const auto other = render (block);
        INFO ("block " << block);
        for (int c = 0; c < 2; ++c)
        {
            for (int i = 0; i < reference.first.getNumSamples(); ++i)
                REQUIRE (other.first.getSample (c, i) == reference.first.getSample (c, i));
            for (int i = 0; i < reference.second.getNumSamples(); ++i)
                REQUIRE (other.second.getSample (c, i) == reference.second.getSample (c, i));
        }
    }
    CHECK (rms (reference.first) > 0.01f); // the stems no longer cancel: something to compare
}

TEST_CASE ("the render callback does not allocate", "[audio][clock]")
{
    {
        AllocationCounter counter; // the counter itself works
        auto* probe = new int (1);
        delete probe;
        CHECK (counter.count() == 2);
    }
    TempDirectory dir;
    const auto stems = cancellingStems (dir);
    PlaybackEngine engine;
    engine.load (stems);
    engine.prepareToPlay (rate, 512);
    juce::AudioBuffer<float> out (2, 512);
    engine.play();
    {
        AllocationCounter counter;
        for (int i = 0; i < 40; ++i)
            engine.render (out, 0, 512);
        CHECK (counter.count() == 0);
    }
    // Adopting new requests (seek, loop with crossfade tails, replaced stems,
    // mixer changes, pause) inside the callback does not allocate either.
    engine.setLoop (LoopRegion::make (1.0, 1.4));
    engine.seek (1.2);
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer[StemKind::vocals].volume = 0.3f;
    engine.apply (mixer);
    {
        AllocationCounter counter;
        for (int i = 0; i < 200; ++i) // several loop passes
            engine.render (out, 0, 512);
        CHECK (counter.count() == 0);
    }
    engine.replaceStems (stems);
    engine.pause();
    {
        AllocationCounter counter;
        for (int i = 0; i < 4; ++i)
            engine.render (out, 0, 512);
        CHECK (counter.count() == 0);
    }
    // Retired graphs are freed on the message thread.
    engine.dispatchNotifications();
    CHECK_FALSE (engine.isPlaying());
}

TEST_CASE ("stems stay aligned while the message thread changes everything during rendering", "[audio][clock]")
{
    TempDirectory dir;
    const auto stems = cancellingStems (dir, 3);
    PlaybackEngine engine;
    engine.load (stems);
    engine.prepareToPlay (rate, 256);
    engine.play();

    std::atomic<bool> running { true };
    std::atomic<int> blocks { 0 };
    float worst = 0;
    std::thread device (
        [&]
        {
            juce::AudioBuffer<float> out (2, 256);
            while (running.load())
            {
                engine.render (out, 0, 256);
                worst = std::max ({ worst, out.getMagnitude (0, 0, 256), out.getMagnitude (1, 0, 256) });
                ++blocks;
            }
        });

    juce::Random random (42);
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    for (int i = 0; i < 400; ++i)
    {
        switch (random.nextInt (8))
        {
            case 0: engine.seek (random.nextDouble() * 3); break;
            case 1: engine.setLoop (LoopRegion::make (random.nextDouble() * 2, 2.3 + random.nextDouble() * 0.7)); break;
            case 2: engine.setLoop (std::nullopt); break;
            case 3: engine.replaceStems (stems); break;
            case 4: engine.pause(); break;
            case 5: engine.play(); break;
            case 6:
                mixer.masterVolume = random.nextFloat();
                engine.apply (mixer);
                break;
            default: engine.dispatchNotifications(); break;
        }
        (void) engine.currentTime();
        (void) engine.isLooping();
        if (i % 16 == 0)
            std::this_thread::sleep_for (std::chrono::microseconds (200));
    }
    const auto target = blocks.load() + 8;
    while (blocks.load() < target)
        std::this_thread::yield();
    running = false;
    device.join();
    engine.dispatchNotifications();

    // Every block of every request rendered the two stems from one shared frame.
    CHECK (worst < 1e-5f);
    CHECK (blocks.load() > 8);
}

// MARK: - WP5b: stretcher, click, takes and count-in

namespace
{
/** Cancelling stems plus a click lane and a silent take, both song-length. */
std::map<gc::Uuid, juce::File> addClickAndTake (PlaybackEngine& engine, const TempDirectory& dir, double seconds)
{
    const auto click = dir / "click.wav";
    std::vector<double> beats;
    for (double t = 0.25; t < seconds; t += 0.5)
        beats.push_back (t);
    gc::audio::ClickTrack::write (click, beats, { 0 }, {}, static_cast<juce::int64> (std::llround (seconds * rate)), rate);
    engine.setClickTrack (click);
    const auto take = dir / "take.wav";
    writeTone (take, seconds, rate, 1, [] (juce::int64, double) { return 0.0f; });
    std::map<gc::Uuid, juce::File> takes { { gc::Uuid::random(), take } };
    engine.setTakes (takes);
    return takes;
}
} // namespace

TEST_CASE ("the render callback does not allocate while stretching, counting in or with click and take lanes",
           "[audio][clock][rate]")
{
    TempDirectory dir;
    const auto stems = cancellingStems (dir);
    PlaybackEngine engine;
    engine.load (stems);
    const auto takes = addClickAndTake (engine, dir, 5);
    engine.setMetronomeEnabled (true);
    engine.setCountIn (gc::CountIn (2, 120));
    engine.prepareToPlay (48000, 512); // a device rate other than the song's: always stretching
    juce::AudioBuffer<float> out (2, 512);
    engine.play();
    {
        AllocationCounter counter; // count-in, output seek, stretching, click lane
        for (int i = 0; i < 200; ++i)
            engine.render (out, 0, 512);
        CHECK (counter.count() == 0);
    }
    CHECK (engine.currentTime() > 0.5); // past the 1 s count-in
    engine.setRate (0.6f);
    engine.setPitchSemitones (-5);
    engine.setLoop (LoopRegion::make (1.0, 1.4));
    engine.seek (1.2);
    engine.setTakeVolumes ({ { takes.begin()->first, 0.5f } });
    engine.setClickVolume (0.3f);
    {
        AllocationCounter counter; // re-anchoring, slewed lead, loop passes, new output seek
        for (int i = 0; i < 300; ++i)
        {
            if (i == 100)
                engine.setRate (1.4f); // mid-block speed changes are message-thread atomics
            engine.render (out, 0, 512);
        }
        CHECK (counter.count() == 0);
    }
    engine.setTakes (takes);
    engine.setClickTrack (std::nullopt);
    engine.pause();
    {
        AllocationCounter counter;
        for (int i = 0; i < 4; ++i)
            engine.render (out, 0, 512);
        CHECK (counter.count() == 0);
    }
    engine.dispatchNotifications();
    CHECK_FALSE (engine.isPlaying());
}

TEST_CASE ("a device restart at another rate during a count-in keeps the count-in", "[audio][clock][rate]")
{
    TempDirectory dir;
    PlaybackEngine engine;
    engine.load (cancellingStems (dir));
    engine.setCountIn (gc::CountIn (4, 120)); // 2 s
    engine.seek (1.0);
    engine.prepareToPlay (rate, 512);
    engine.play();
    (void) runDevice (engine, 22050, 512); // 0.5 s of count-in
    const auto before = engine.songTime (engine.renderClock());
    REQUIRE (before.has_value());
    CHECK (std::abs (*before - -0.5) < 0.001);
    engine.releaseResources();
    engine.prepareToPlay (48000, 256);
    CHECK (engine.currentTime() == 1.0);
    (void) runDevice (engine, 48000, 256); // 1 s more: still counting in
    CHECK (engine.currentTime() == 1.0);
    (void) runDevice (engine, 48000, 256); // 1 s more: 0.5 s into the song
    CHECK (std::abs (engine.currentTime() - 1.5) < 0.002);
}

TEST_CASE ("the playhead does not depend on the block size while stretching", "[audio][clock][rate]")
{
    TempDirectory dir;
    const auto stems = cancellingStems (dir);
    const auto playhead = [&stems] (int block)
    {
        PlaybackEngine engine;
        engine.load (stems);
        engine.setRate (0.8f);
        engine.setLoop (LoopRegion::make (0.5, 1.7));
        engine.prepareToPlay (rate, block);
        engine.play();
        (void) runDevice (engine, 30000, block);
        engine.setRate (1.3f);
        (void) runDevice (engine, 50000, block);
        return std::pair { engine.currentFrame(), *engine.songTime (engine.renderClock()) };
    };
    const auto reference = playhead (4096);
    for (const int block : { 64, 333, 1024 })
    {
        INFO ("block " << block);
        const auto other = playhead (block);
        CHECK (other.first == reference.first);
        CHECK (std::abs (other.second - reference.second) < 1e-9);
    }
}

TEST_CASE ("stems stay aligned while speed, pitch, click and takes change during rendering", "[audio][clock][rate]")
{
    TempDirectory dir;
    const auto stems = cancellingStems (dir, 3);
    PlaybackEngine engine;
    engine.load (stems);
    engine.prepareToPlay (rate, 256);
    engine.setRate (0.7f);
    engine.setClickVolume (0); // silent count-in
    engine.play();

    std::atomic<bool> running { true };
    std::atomic<int> blocks { 0 };
    float worst = 0;
    std::thread device (
        [&]
        {
            juce::AudioBuffer<float> out (2, 256);
            while (running.load())
            {
                engine.render (out, 0, 256);
                worst = std::max ({ worst, out.getMagnitude (0, 0, 256), out.getMagnitude (1, 0, 256) });
                ++blocks;
            }
        });

    juce::Random random (7);
    for (int i = 0; i < 300; ++i)
    {
        switch (random.nextInt (8))
        {
            case 0: engine.seek (random.nextDouble() * 3); break;
            case 1: engine.setRate (0.5f + random.nextFloat()); break;
            case 2: engine.setPitchSemitones (random.nextFloat() * 24 - 12); break;
            case 3: engine.setLoop (LoopRegion::make (random.nextDouble() * 2, 2.3 + random.nextDouble() * 0.7)); break;
            case 4: engine.setCountIn (gc::CountIn (2, 240)); break;
            case 5: engine.pause(); break;
            case 6: engine.play(); break;
            default: engine.dispatchNotifications(); break;
        }
        (void) engine.currentTime();
        (void) engine.songTime (engine.renderClock());
        if (i % 16 == 0)
            std::this_thread::sleep_for (std::chrono::microseconds (200));
    }
    const auto target = blocks.load() + 8;
    while (blocks.load() < target)
        std::this_thread::yield();
    running = false;
    device.join();
    engine.dispatchNotifications();

    // The stems cancel in the submix before the stretcher: silent through every change.
    CHECK (worst < 1e-4f);
    CHECK (blocks.load() > 8);
}

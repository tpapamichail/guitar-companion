#pragma once

#include "gc/domain/StemKind.h"
#include "gc/support/Uuid.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <memory>

namespace gc::audio
{
/** Identifies a song-aligned lane: a stem, the metronome click (WP5b) or a take (WP5b).
    Ordering is the render order: stems in display order, then the click, then takes
    by id. */
struct LaneId
{
    enum class Type
    {
        stem,
        click,
        take
    };

    Type type = Type::stem;
    StemKind stem = StemKind::vocals; ///< only for Type::stem
    Uuid take; ///< only for Type::take

    static LaneId forStem (StemKind kind) { return { Type::stem, kind, {} }; }
    static LaneId click() { return { Type::click, StemKind::vocals, {} }; }
    static LaneId forTake (const Uuid& id) { return { Type::take, StemKind::vocals, id }; }

    friend bool operator== (const LaneId&, const LaneId&) = default;
    friend auto operator<=> (const LaneId&, const LaneId&) = default;
};

/** Read-only audio of one lane file.

    WAV and AIFF files are memory-mapped (no disk I/O call or lock on the render
    thread; the OS pages the file in). Other formats are decoded into memory once.
    read() is safe to call from several threads at once: it keeps no state. */
class LaneSource
{
public:
    /** @throws PlayerError (unreadable) when the file cannot be opened. */
    static std::shared_ptr<const LaneSource> open (const juce::File& file);
    ~LaneSource();

    const juce::File& file() const noexcept { return path; }
    juce::int64 length() const noexcept { return frames; }
    double sampleRate() const noexcept { return rate; }
    /** Channels the lane renders: 1 (mono) or 2 (the first two of a wider file). */
    int numChannels() const noexcept { return channels; }

    /** Writes `numFrames` frames from `start` into numChannels() channels of `destination`
        (at `destinationOffset`). Frames outside 0…length() are silence. Realtime-safe. */
    void read (juce::int64 start, int numFrames, float* const* destination, int destinationOffset) const noexcept;

private:
    LaneSource() = default;

    juce::File path;
    juce::int64 frames = 0;
    double rate = 0;
    int channels = 0;
    std::unique_ptr<juce::MemoryMappedAudioFormatReader> mapped;
    juce::AudioBuffer<float> decoded;
};

/** Left/right gains of a lane for a pan position, as AVAudioMixerNode applies them
    (measured, see MultitrackPlayerTests): a mono lane uses the equal-power law
    (−3 dB per side at centre), a stereo lane uses a linear balance (unity at centre).
    `pan` is clamped to −1…1. */
struct PanGains
{
    float left = 1, right = 1;

    static PanGains forPan (float pan, int numChannels) noexcept;
};

/** Gain and pan of one lane, written by the message thread, read by the render
    thread (lock-free; changes are smoothed by the engine). */
struct LaneMix
{
    std::atomic<float> gain { 1.0f };
    std::atomic<float> pan { 0.0f };
};
} // namespace gc::audio

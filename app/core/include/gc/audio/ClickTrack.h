#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <set>
#include <vector>

namespace gc::audio
{
/** Metronome audio (port of the Swift `ClickTrack`): short decaying sine clicks,
    1.6 kHz on a downbeat, 1.3 kHz on the start of a secondary group, 1 kHz
    otherwise. The click file is played as a lane like a stem (ARCHITECTURE
    decision 20); its name comes from `SongAnalysis::clickTrackFileName()`. */
struct ClickTrack
{
    /** Stereo buffer of `frames` frames with a click at each beat time (seconds);
        indices in `downbeats`/`groups` refer to positions in `beats`. Each onset is
        rounded to its nearest sample. */
    static juce::AudioBuffer<float> buffer (const std::vector<double>& beats, const std::set<int>& downbeats,
                                            const std::set<int>& groups, juce::int64 frames, double sampleRate);

    /** Writes the same clicks as a 32-bit float stereo WAV of exactly `frames` frames,
        in chunks so that long songs need little memory. Replaces `file`.
        @throws std::runtime_error when the file cannot be written. */
    static void write (const juce::File& file, const std::vector<double>& beats, const std::set<int>& downbeats,
                       const std::set<int>& groups, juce::int64 frames, double sampleRate);
};
} // namespace gc::audio

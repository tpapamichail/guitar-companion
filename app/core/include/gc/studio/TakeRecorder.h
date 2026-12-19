#pragma once

#include "gc/studio/TakeError.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>
#include <memory>

namespace gc::studio
{
/** A finished capture before alignment. */
struct RawTake
{
    juce::File file;
    /** Capture-clock sample of the first captured frame (before latency compensation). */
    std::int64_t firstCaptureSample = 0;
    /** Frames written to `file`. */
    std::int64_t frames = 0;
    double sampleRate = 0;
    /** Frames lost because the FIFO was full (the writer fell behind). */
    std::int64_t droppedFrames = 0;
};

/** Writes the rig's processed output to a mono 32-bit float WAV.

    append() runs on the audio thread: it mixes the block down to mono into a
    lock-free FIFO and never locks, allocates or touches the file. A writer
    thread drains the FIFO to disk. finish() runs on any other thread. */
class TakeRecorder
{
public:
    /** Creates (replaces) `file` and starts the writer thread.
        @param fifoFrames FIFO capacity; 0 = four seconds at `sampleRate`.
        @throws std::runtime_error when the file cannot be created. */
    TakeRecorder (const juce::File& file, double sampleRate, int fifoFrames = 0);
    ~TakeRecorder();
    TakeRecorder (const TakeRecorder&) = delete;
    TakeRecorder& operator= (const TakeRecorder&) = delete;

    /** Audio thread. `captureSample` is the capture-clock sample of the block's first frame. */
    void append (const float* const* channels, int numChannels, int frames, std::int64_t captureSample) noexcept;

    /** Stops the writer, writes what is left and closes the file. Later appends are ignored.
        @throws TakeError (empty) when nothing was recorded. */
    RawTake finish();

private:
    struct Writer;
    std::unique_ptr<Writer> writer;
};
} // namespace gc::studio

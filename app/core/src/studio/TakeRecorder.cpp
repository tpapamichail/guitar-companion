#include "gc/studio/TakeRecorder.h"

#include "gc/audio/AudioFileIO.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <algorithm>
#include <thread>
#include <vector>

namespace gc::studio
{
struct TakeRecorder::Writer
{
    Writer (const juce::File& f, double sr, int capacity)
        : file (f), sampleRate (sr), fifo (capacity), storage (static_cast<size_t> (capacity), 0.0f),
          output (audio::AudioFileIO::createWriter (f, audio::WriterSpec::scratch(), sr, 1))
    {
        thread = std::thread ([this] { run(); });
    }

    ~Writer() { stop(); }

    void push (const float* const* channels, int numChannels, int frames, std::int64_t captureSample) noexcept
    {
        if (! accepting.load (std::memory_order_acquire) || frames <= 0 || numChannels <= 0 || channels == nullptr)
            return;
        if (firstSample.load (std::memory_order_relaxed) < 0)
            firstSample.store (captureSample, std::memory_order_relaxed);
        const auto scope = fifo.write (std::min (frames, fifo.getFreeSpace()));
        const auto scale = 1.0f / static_cast<float> (numChannels);
        auto mixInto = [&] (int start, int count, int sourceOffset)
        {
            for (int i = 0; i < count; ++i)
            {
                float sum = 0;
                for (int c = 0; c < numChannels; ++c)
                    sum += channels[c][sourceOffset + i];
                storage[static_cast<size_t> (start + i)] = sum * scale;
            }
        };
        mixInto (scope.startIndex1, scope.blockSize1, 0);
        mixInto (scope.startIndex2, scope.blockSize2, scope.blockSize1);
        const auto pushed = scope.blockSize1 + scope.blockSize2;
        if (pushed < frames)
            dropped.fetch_add (frames - pushed, std::memory_order_relaxed);
    }

    /** Writer thread (and finish(), after the thread has stopped). */
    void drain()
    {
        while (fifo.getNumReady() > 0)
        {
            const auto scope = fifo.read (fifo.getNumReady());
            write (scope.startIndex1, scope.blockSize1);
            write (scope.startIndex2, scope.blockSize2);
        }
    }

    void write (int start, int count)
    {
        if (count <= 0 || output == nullptr)
            return;
        const float* channel[] = { storage.data() + start };
        if (output->writeFromFloatArrays (channel, 1, count))
            written += count;
        else
            output.reset(); // stop on a write error; finish() reports what was kept
    }

    void run()
    {
        while (! stopping.load (std::memory_order_acquire))
        {
            drain();
            wake.wait (10);
        }
    }

    void stop()
    {
        accepting.store (false, std::memory_order_release);
        stopping.store (true, std::memory_order_release);
        wake.signal();
        if (thread.joinable())
            thread.join();
        drain();
        output.reset(); // flushes and closes the file
    }

    juce::File file;
    double sampleRate;
    juce::AbstractFifo fifo;
    std::vector<float> storage;
    std::unique_ptr<juce::AudioFormatWriter> output;
    std::thread thread;
    juce::WaitableEvent wake;
    std::atomic<bool> accepting { true };
    std::atomic<bool> stopping { false };
    std::atomic<std::int64_t> firstSample { -1 };
    std::atomic<std::int64_t> dropped { 0 };
    std::int64_t written = 0;
};

TakeRecorder::TakeRecorder (const juce::File& file, double sampleRate, int fifoFrames)
    : writer (std::make_unique<Writer> (file, sampleRate,
                                        fifoFrames > 0 ? fifoFrames : static_cast<int> (std::ceil (sampleRate * 4))))
{
}

TakeRecorder::~TakeRecorder() = default;

void TakeRecorder::append (const float* const* channels, int numChannels, int frames, std::int64_t captureSample) noexcept
{
    writer->push (channels, numChannels, frames, captureSample);
}

RawTake TakeRecorder::finish()
{
    writer->stop();
    const auto first = writer->firstSample.load();
    if (writer->written <= 0 || first < 0)
        throw TakeError (TakeError::Kind::empty);
    return { writer->file, first, writer->written, writer->sampleRate, writer->dropped.load() };
}
} // namespace gc::studio

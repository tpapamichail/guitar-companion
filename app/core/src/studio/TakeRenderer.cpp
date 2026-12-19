#include "gc/studio/TakeRenderer.h"

#include "gc/audio/AudioFileIO.h"
#include "gc/audio/Stretcher.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace gc::studio
{
namespace
{
    /** A scratch directory deleted on scope exit. */
    struct WorkDirectory
    {
        WorkDirectory()
            : directory (juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getNonexistentChildFile ("take-" + juce::Uuid().toString(), "", false))
        {
            if (! directory.createDirectory())
                throw std::runtime_error ("cannot create " + directory.getFullPathName().toStdString());
        }
        ~WorkDirectory() { directory.deleteRecursively(); }
        WorkDirectory (const WorkDirectory&) = delete;
        WorkDirectory& operator= (const WorkDirectory&) = delete;

        juce::File directory;
    };

    struct MonoAudio
    {
        std::vector<float> samples;
        double sampleRate = 0;
    };

    MonoAudio readMono (const juce::File& file)
    {
        const auto reader = audio::AudioFileIO::openReader (file);
        if (reader == nullptr)
            throw std::runtime_error ("cannot read audio from " + file.getFullPathName().toStdString());
        const auto length = reader->lengthInSamples;
        const auto channels = static_cast<int> (reader->numChannels);
        if (length <= 0 || channels <= 0 || reader->sampleRate <= 0)
            throw TakeError (TakeError::Kind::empty);
        if (length > std::numeric_limits<int>::max())
            throw TakeError (TakeError::Kind::conversionFailed);
        juce::AudioBuffer<float> all (channels, static_cast<int> (length));
        if (! reader->read (&all, 0, static_cast<int> (length), 0, true, true))
            throw std::runtime_error ("cannot read audio from " + file.getFullPathName().toStdString());
        MonoAudio mono { std::vector<float> (static_cast<size_t> (length), 0.0f), reader->sampleRate };
        const auto scale = 1.0f / static_cast<float> (channels);
        for (int c = 0; c < channels; ++c)
        {
            const auto* x = all.getReadPointer (c);
            for (size_t i = 0; i < mono.samples.size(); ++i)
                mono.samples[i] += x[i] * scale;
        }
        return mono;
    }

    /** Windowed-sinc resampling with the interpolator's latency removed, so
        input time t stays at output time t. */
    MonoAudio resample (const MonoAudio& source, double targetRate)
    {
        const auto ratio = source.sampleRate / targetRate; // input samples per output sample
        const auto outputLength = static_cast<int> (std::llround (static_cast<double> (source.samples.size()) / ratio));
        const auto latency = static_cast<int> (std::lround (juce::WindowedSincInterpolator::getBaseLatency() / ratio));
        if (outputLength <= 0)
            throw TakeError (TakeError::Kind::conversionFailed);
        std::vector<float> output (static_cast<size_t> (outputLength + latency), 0.0f);
        juce::WindowedSincInterpolator interpolator;
        interpolator.process (ratio, source.samples.data(), output.data(), static_cast<int> (output.size()),
                              static_cast<int> (source.samples.size()), 0);
        output.erase (output.begin(), output.begin() + latency);
        return { std::move (output), targetRate };
    }

    void writeSilence (juce::AudioFormatWriter& writer, std::int64_t frames)
    {
        static const std::vector<float> zeros (65536, 0.0f);
        const float* channel[] = { zeros.data() };
        while (frames > 0)
        {
            const auto count = static_cast<int> (std::min<std::int64_t> (frames, 65536));
            if (! writer.writeFromFloatArrays (channel, 1, count))
                throw std::runtime_error ("cannot write the take");
            frames -= count;
        }
    }
} // namespace

SongRange TakeRenderer::render (const juce::File& raw, double songStart, double rate, double pitchSemitones,
                                std::int64_t songFrames, double songSampleRate, const juce::File& destination)
{
    if (rate <= 0 || songSampleRate <= 0)
        throw TakeError (TakeError::Kind::conversionFailed);
    WorkDirectory work;

    auto source = raw;
    if (std::abs (rate - 1) > 0 || std::abs (pitchSemitones) > 0)
    {
        source = work.directory.getChildFile ("stretched.wav");
        audio::Stretcher::processFile (raw, source, 1 / rate, -pitchSemitones, audio::WriterSpec::scratch());
    }
    auto audio = readMono (source);
    if (std::abs (audio.sampleRate - songSampleRate) > 0)
        audio = resample (audio, songSampleRate);

    const auto length = static_cast<std::int64_t> (audio.samples.size());
    const auto offset = static_cast<std::int64_t> (std::llround (songStart * songSampleRate));
    const auto skip = std::max<std::int64_t> (0, -offset);
    const auto begin = std::max<std::int64_t> (0, offset);
    const auto end = std::min (songFrames, offset + length);
    if (end <= begin || skip >= length)
        throw TakeError (TakeError::Kind::outsideSong);

    const auto partial = destination.getParentDirectory().getChildFile ("." + destination.getFileName() + ".partial");
    partial.deleteFile();
    try
    {
        auto writer = audio::AudioFileIO::createWriter (partial, { audio::FileType::wav, audio::SampleFormat::int24 },
                                                        songSampleRate, 1);
        writeSilence (*writer, begin);
        const float* body[] = { audio.samples.data() + skip };
        if (! writer->writeFromFloatArrays (body, 1, static_cast<int> (end - begin)))
            throw std::runtime_error ("cannot write the take");
        writeSilence (*writer, songFrames - end);
        writer.reset(); // flush and close
    }
    catch (...)
    {
        partial.deleteFile();
        throw;
    }
    destination.deleteFile();
    if (! partial.moveFileTo (destination))
    {
        partial.deleteFile();
        throw std::runtime_error ("cannot move the take to " + destination.getFullPathName().toStdString());
    }
    return { static_cast<double> (begin) / songSampleRate, static_cast<double> (end) / songSampleRate };
}
} // namespace gc::studio

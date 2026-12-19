#include "gc/export/MixdownExporter.h"

#include "gc/audio/AudioFileIO.h"
#include "gc/audio/BackingStabilizer.h"
#include "gc/export/TimePitchRenderer.h"
#include "gc/process/ChildProcess.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

namespace gc
{
namespace
{
std::string describe (ExportError::Kind kind, const std::string& detail)
{
    switch (kind)
    {
        case ExportError::Kind::nothingToExport: return "Every stem is silent in the current mix, so there is nothing to export.";
        case ExportError::Kind::mismatchedStems: return "The stems do not share the same length and sample rate.";
        case ExportError::Kind::encoderMissing:
#if JUCE_MAC
            return "MP3 export needs FFmpeg (brew install ffmpeg).";
#else
            return "MP3 export needs FFmpeg. Install FFmpeg and try again.";
#endif
        case ExportError::Kind::encoderFailed: return "The MP3 encoder failed: " + detail;
        case ExportError::Kind::cancelled: return "The export was cancelled.";
    }
    return {};
}

using Readers = std::map<StemKind, std::unique_ptr<juce::AudioFormatReader>>;
using Sink = std::function<void (const juce::AudioBuffer<float>&, int frames)>;

void checkCancelled (const process::CancelToken* cancel)
{
    if (cancel != nullptr && cancel->isCancelled())
        throw ExportError (ExportError::Kind::cancelled);
}

std::unique_ptr<juce::AudioFormatReader> open (const juce::File& file)
{
    auto reader = audio::AudioFileIO::openReader (file);
    if (reader == nullptr || reader->numChannels == 0)
        throw std::runtime_error ("cannot read audio from " + file.getFullPathName().toStdString());
    return reader;
}

audio::WriterSpec specFor (ExportFormat format)
{
    // MP3 is encoded from a 24-bit WAV intermediate.
    return { format == ExportFormat::flac ? audio::FileType::flac : audio::FileType::wav, audio::SampleFormat::int24 };
}

/** Mixes every chunk to stereo, hands it to `sink`, and returns the peak of the delivered audio. */
float render (const Readers& readers, const MixerState& mixer, float gain, const process::CancelToken* cancel, const Sink& sink)
{
    juce::AudioBuffer<float> mix (2, MixdownExporter::chunkFrames);
    std::map<StemKind, juce::AudioBuffer<float>> buffers;
    for (const auto& [kind, reader] : readers)
        buffers[kind].setSize (static_cast<int> (reader->numChannels), MixdownExporter::chunkFrames);
    const auto length = readers.begin()->second->lengthInSamples;
    float peak = 0;
    for (juce::int64 position = 0; position < length;)
    {
        checkCancelled (cancel);
        const auto frames = static_cast<int> (std::min<juce::int64> (MixdownExporter::chunkFrames, length - position));
        mix.clear (0, frames);
        for (const auto& [kind, reader] : readers)
        {
            auto& buffer = buffers[kind];
            if (! reader->read (&buffer, 0, frames, position, true, true))
                throw std::runtime_error ("cannot read a stem");
            const auto level = mixer.effectiveGain (kind) * mixer.masterVolume * gain;
            const auto pan = std::clamp (mixer[kind].pan, -1.0f, 1.0f);
            // Balance law matching AVAudioMixing.pan for stereo sources.
            const float channelGains[] = { level * std::min (1.0f, 1.0f - pan), level * std::min (1.0f, 1.0f + pan) };
            for (int ch = 0; ch < 2; ++ch)
                mix.addFrom (ch, 0, buffer, std::min (ch, buffer.getNumChannels() - 1), 0, frames, channelGains[ch]);
        }
        for (int ch = 0; ch < 2; ++ch)
            peak = std::max (peak, mix.getMagnitude (ch, 0, frames));
        sink (mix, frames);
        position += frames;
    }
    return peak;
}

Sink writeTo (juce::AudioFormatWriter& writer, const juce::File& file)
{
    return [&writer, file] (const juce::AudioBuffer<float>& buffer, int frames)
    {
        if (! writer.writeFromAudioSampleBuffer (buffer, 0, frames))
            throw std::runtime_error ("cannot write audio to " + file.getFullPathName().toStdString());
    };
}

/** Copies `source` into `destination` with one static gain. */
void copy (const juce::File& source, const juce::File& destination, const audio::WriterSpec& spec, float gain,
           const process::CancelToken* cancel)
{
    const auto input = open (source);
    const auto channels = static_cast<int> (input->numChannels);
    auto writer = audio::AudioFileIO::createWriter (destination, spec, input->sampleRate, channels);
    const auto sink = writeTo (*writer, destination);
    juce::AudioBuffer<float> buffer (channels, MixdownExporter::chunkFrames);
    for (juce::int64 position = 0; position < input->lengthInSamples;)
    {
        checkCancelled (cancel);
        const auto frames = static_cast<int> (std::min<juce::int64> (MixdownExporter::chunkFrames, input->lengthInSamples - position));
        input->read (&buffer, 0, frames, position, true, true);
        buffer.applyGain (0, frames, gain);
        sink (buffer, frames);
        position += frames;
    }
}

std::string trimmed (const std::string& text) { return juce::String (text).trim().toStdString(); }

/** The variables FFmpeg needs to start: none on POSIX, the system folder on Windows. */
std::map<std::string, std::string> toolEnvironment()
{
    std::map<std::string, std::string> environment;
#if JUCE_WINDOWS
    for (const auto* name : { "SYSTEMROOT", "WINDIR" })
        if (const auto value = juce::SystemStats::getEnvironmentVariable (name, {}); value.isNotEmpty())
            environment[name] = value.toStdString();
#endif
    return environment;
}

/** Runs FFmpeg with an argument array (no shell): 320 kbit/s CBR LAME. */
void encodeMP3 (const juce::File& source, const juce::File& destination, const ExportOptions& options)
{
    process::ProcessSpec spec;
    spec.executable = juce::File (options.encoder.front());
    spec.arguments.assign (options.encoder.begin() + 1, options.encoder.end());
    for (const auto* arg : { "-nostdin", "-hide_banner", "-v", "error", "-y", "-i" })
        spec.arguments.emplace_back (arg);
    spec.arguments.push_back (source.getFullPathName().toStdString());
    for (const auto* arg : { "-codec:a", "libmp3lame", "-b:a", "320k", "-f", "mp3" })
        spec.arguments.emplace_back (arg);
    spec.arguments.push_back (destination.getFullPathName().toStdString());
    spec.environment = toolEnvironment();
    spec.standardInput = process::ProcessSpec::Input::none;
    spec.standardOutput = process::ProcessSpec::Output::discard;
    spec.standardError = process::ProcessSpec::Errors::pipe;

    process::ProcessResult result;
    try
    {
        result = process::run (spec, {}, options.cancel);
    }
    catch (const process::ProcessError& error)
    {
        throw ExportError (ExportError::Kind::encoderFailed, error.what());
    }
    if (result.cancelled)
        throw ExportError (ExportError::Kind::cancelled);
    if (result.exitStatus != 0)
        throw ExportError (ExportError::Kind::encoderFailed, trimmed (result.errors));
}

/** A private folder for intermediate files, removed with everything in it. */
class ScratchFolder
{
public:
    explicit ScratchFolder (const juce::File& parent)
        : folder ((parent != juce::File() ? parent : juce::File::getSpecialLocation (juce::File::tempDirectory))
                      .getChildFile ("gc-export-" + juce::Uuid().toString()))
    {
        if (! folder.createDirectory())
            throw std::runtime_error ("cannot create " + folder.getFullPathName().toStdString());
    }
    ~ScratchFolder() { folder.deleteRecursively(); }
    ScratchFolder (const ScratchFolder&) = delete;
    ScratchFolder& operator= (const ScratchFolder&) = delete;

    juce::File file (const char* name) const { return folder.getChildFile (name); }

private:
    juce::File folder;
};

ExportReport mixdown (const Readers& readers, const MixerState& mixer, const juce::File& pcm, const audio::WriterSpec& spec,
                      const ExportOptions& options, const ScratchFolder& scratch)
{
    const auto sampleRate = readers.begin()->second->sampleRate;
    const auto cancel = options.cancel;
    const auto gainFor = [] (float peak) { return peak > MixdownExporter::ceiling ? MixdownExporter::ceiling / peak : 1.0f; };
    const auto changesTime = options.rate < 1.0f || options.rate > 1.0f;
    const auto changesPitch = options.pitchSemitones < 0.0f || options.pitchSemitones > 0.0f;
    if (! changesTime && ! changesPitch)
    {
        const auto peak = render (readers, mixer, 1, cancel, [] (const juce::AudioBuffer<float>&, int) {});
        const auto gain = gainFor (peak);
        auto writer = audio::AudioFileIO::createWriter (pcm, spec, sampleRate, 2);
        render (readers, mixer, gain, cancel, writeTo (*writer, pcm));
        return { peak, gain };
    }
    // Mix at unity into float (cannot clip), stretch, then apply one static gain.
    const auto dry = scratch.file ("dry.wav"), wet = scratch.file ("wet.wav");
    {
        auto writer = audio::AudioFileIO::createWriter (dry, audio::WriterSpec::scratch(), sampleRate, 2);
        render (readers, mixer, 1, cancel, writeTo (*writer, dry));
    }
    checkCancelled (cancel);
    const auto peak = TimePitchRenderer::process (
        dry, wet, std::clamp (options.rate, MultitrackPlayerLimits::minRate, MultitrackPlayerLimits::maxRate),
        std::clamp (options.pitchSemitones, MultitrackPlayerLimits::minPitch, MultitrackPlayerLimits::maxPitch),
        audio::WriterSpec::scratch());
    const auto gain = gainFor (peak);
    copy (wet, pcm, spec, gain, cancel);
    return { peak, gain };
}
} // namespace

ExportError::ExportError (Kind kind, const std::string& detail)
    : std::runtime_error (describe (kind, detail)), errorKind (kind), errorDetail (detail)
{
}

ExportReport MixdownExporter::exportMix (const std::map<StemKind, juce::File>& stems, const MixerState& mixer,
                                         const juce::File& destination, const ExportOptions& options)
{
    if (needsExternalEncoder (options.format) && options.encoder.empty())
        throw ExportError (ExportError::Kind::encoderMissing);
    std::map<StemKind, juce::File> sources;
    try
    {
        sources = mixer.stabilizeBacking ? audio::BackingStabilizer::processedStems (stems, options.cancel) : stems;
    }
    catch (const audio::ProcessingCancelled&)
    {
        throw ExportError (ExportError::Kind::cancelled);
    }
    Readers readers;
    for (const auto& [kind, file] : sources)
        if (mixer.effectiveGain (kind) > 0)
            readers.emplace (kind, nullptr);
    if (readers.empty() || ! (mixer.masterVolume > 0))
        throw ExportError (ExportError::Kind::nothingToExport);
    for (auto& [kind, reader] : readers)
        reader = open (sources.at (kind));
    const auto& first = *readers.begin()->second;
    for (const auto& [kind, reader] : readers)
        if (reader->lengthInSamples != first.lengthInSamples || std::abs (reader->sampleRate - first.sampleRate) > 0.0)
            throw ExportError (ExportError::Kind::mismatchedStems);

    const ScratchFolder scratch (options.scratchDirectory);
    const auto encodes = needsExternalEncoder (options.format);
    // Write next to the destination and replace it atomically only on success, so a
    // failed or cancelled export never touches a file the user chose to overwrite.
    const auto partial = destination.getSiblingFile ("." + destination.getFileName() + ".partial-" + juce::Uuid().toString());
    const auto pcm = encodes ? scratch.file ("mix.wav") : partial;
    try
    {
        const auto report = mixdown (readers, mixer, pcm, specFor (options.format), options, scratch);
        if (encodes)
            encodeMP3 (pcm, partial, options);
        checkCancelled (options.cancel);
        if (! partial.replaceFileIn (destination))
            throw std::runtime_error ("cannot write " + destination.getFullPathName().toStdString());
        return report;
    }
    catch (...)
    {
        partial.deleteFile();
        throw;
    }
}
} // namespace gc

#include "gc/import/AudioDecoders.h"

#include "gc/process/ChildProcess.h"

#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

namespace gc
{
DecodedAudio::DecodedAudio (std::unique_ptr<juce::AudioFormatReader> reader, juce::File scratchFile)
    : scratch (std::move (scratchFile)), audioReader (std::move (reader))
{
}

DecodedAudio::~DecodedAudio()
{
    audioReader.reset(); // close the stream before deleting its file (Windows)
    if (scratch != juce::File())
        scratch.deleteFile();
}

DecodedAudio::DecodedAudio (DecodedAudio&& other) noexcept
    : scratch (std::exchange (other.scratch, {})), audioReader (std::move (other.audioReader))
{
}

DecodedAudio& DecodedAudio::operator= (DecodedAudio&& other) noexcept
{
    if (this != &other)
    {
        audioReader.reset();
        if (scratch != juce::File())
            scratch.deleteFile();
        scratch = std::exchange (other.scratch, {});
        audioReader = std::move (other.audioReader);
    }
    return *this;
}

namespace
{
std::string nameOf (const juce::File& file) { return file.getFileName().toStdString(); }

std::unique_ptr<juce::AudioFormat> nativeFormat (AudioContainer container)
{
    switch (container)
    {
        case AudioContainer::wav: return std::make_unique<juce::WavAudioFormat>();
        case AudioContainer::aiff: return std::make_unique<juce::AiffAudioFormat>();
        case AudioContainer::flac: return std::make_unique<juce::FlacAudioFormat>();
        case AudioContainer::mp3: return std::make_unique<juce::MP3AudioFormat>();
        case AudioContainer::mpeg4:
        case AudioContainer::adts:
#if JUCE_MAC
            return std::make_unique<juce::CoreAudioFormat>();
#else
            return nullptr;
#endif
    }
    return nullptr;
}

std::unique_ptr<juce::AudioFormatReader> openWith (juce::AudioFormat& format, const juce::File& file)
{
    auto stream = std::make_unique<juce::FileInputStream> (file);
    if (! stream->openedOk())
        return nullptr;
    std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (stream.release(), true));
    if (reader == nullptr || reader->sampleRate <= 0 || reader->numChannels == 0)
        return nullptr;
    return reader;
}

struct ToolResult
{
    int exitCode = -1;
    std::string errorOutput;
};

/** Runs a tool from an argv array through gc::process (no shell): an empty
    environment (plus the variables Windows needs to load system DLLs), stdin
    closed, stdout discarded, stderr captured. A watchdog stops a tool that is
    still running at `deadline`. */
ToolResult runTool (const std::vector<std::string>& argv, std::chrono::milliseconds deadline)
{
    ToolResult result;
    if (argv.empty())
        return result;
    process::ProcessSpec spec;
    spec.executable = juce::File (argv.front());
    spec.arguments.assign (argv.begin() + 1, argv.end());
    spec.environment = std::map<std::string, std::string>();
#if JUCE_WINDOWS
    for (const auto* name : { "SYSTEMROOT", "WINDIR" })
        if (const auto value = juce::SystemStats::getEnvironmentVariable (name, {}); value.isNotEmpty())
            (*spec.environment)[name] = value.toStdString();
#endif
    spec.standardInput = process::ProcessSpec::Input::none;
    spec.standardOutput = process::ProcessSpec::Output::discard;
    spec.standardError = process::ProcessSpec::Errors::pipe;

    const process::CancelToken expired;
    std::mutex mutex;
    std::condition_variable finished;
    bool done = false;
    std::thread watchdog ([&]
                          {
                              std::unique_lock lock (mutex);
                              if (! finished.wait_for (lock, deadline, [&] { return done; }))
                                  expired.cancel();
                          });
    try
    {
        const auto outcome = process::run (spec, {}, &expired);
        result.exitCode = outcome.cancelled ? -1 : outcome.exitStatus;
        result.errorOutput = outcome.errors;
        if (outcome.cancelled)
            result.errorOutput += "stopped after the time limit";
    }
    catch (const process::ProcessError& error)
    {
        result.errorOutput = error.what();
    }
    {
        const std::scoped_lock lock (mutex);
        done = true;
    }
    finished.notify_all();
    watchdog.join();
    return result;
}

DecodedAudio decodeWithFFmpeg (const juce::File& file, const DecoderOptions& options)
{
    const auto directory = options.scratchDirectory != juce::File()
                               ? options.scratchDirectory
                               : juce::File::getSpecialLocation (juce::File::tempDirectory);
    directory.createDirectory();
    const auto scratch = directory.getNonexistentChildFile ("gc-decode-" + juce::Uuid().toString(), ".wav", false);

    auto argv = options.ffmpeg;
    for (const auto* arg : { "-nostdin", "-hide_banner", "-v", "error", "-y", "-i" })
        argv.emplace_back (arg);
    argv.push_back (file.getFullPathName().toStdString());
    for (const auto* arg : { "-vn", "-map_metadata", "-1", "-c:a", "pcm_f32le", "-f", "wav" })
        argv.emplace_back (arg);
    argv.push_back (scratch.getFullPathName().toStdString());

    const auto result = runTool (argv, std::chrono::minutes (15));
    if (result.exitCode != 0)
    {
        scratch.deleteFile();
        throw DecodeError (DecodeError::Kind::unreadable,
                           "FFmpeg could not decode " + nameOf (file) + " (exit " + std::to_string (result.exitCode)
                               + "): " + result.errorOutput);
    }
    juce::WavAudioFormat wav;
    auto reader = openWith (wav, scratch);
    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        reader.reset();
        scratch.deleteFile();
        throw DecodeError (DecodeError::Kind::unreadable, "FFmpeg produced no audio for " + nameOf (file));
    }
    return DecodedAudio (std::move (reader), scratch);
}
} // namespace

bool AudioDecoders::decodesNatively (AudioContainer container) { return nativeFormat (container) != nullptr; }

DecodedAudio AudioDecoders::open (const juce::File& file, AudioContainer container, const DecoderOptions& options)
{
    const bool compressedAAC = container == AudioContainer::mpeg4 || container == AudioContainer::adts;
    if (! file.existsAsFile())
        throw DecodeError (DecodeError::Kind::unreadable, "File not found: " + nameOf (file));

    if (auto format = nativeFormat (container); format != nullptr && (options.systemDecoders || ! compressedAAC))
        if (auto reader = openWith (*format, file))
            return DecodedAudio (std::move (reader));

    if (! compressedAAC)
        throw DecodeError (DecodeError::Kind::unreadable, "The file " + nameOf (file) + " could not be decoded as audio.");
    if (options.ffmpeg.empty())
    {
        if (options.systemDecoders && decodesNatively (container))
            throw DecodeError (DecodeError::Kind::unreadable, "The file " + nameOf (file) + " could not be decoded as audio.");
        throw DecodeError (DecodeError::Kind::decoderMissing, "Decoding " + nameOf (file) + " needs FFmpeg.");
    }
    return decodeWithFFmpeg (file, options);
}
} // namespace gc

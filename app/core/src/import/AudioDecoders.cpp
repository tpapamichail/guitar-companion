#include "gc/import/AudioDecoders.h"

#include <reproc++/drain.hpp>
#include <reproc++/reproc.hpp>

#include <chrono>
#include <map>
#include <utility>

#if ! JUCE_WINDOWS
 #include <sys/resource.h>
#endif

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

/** JUCE raises RLIMIT_NOFILE to RLIM_INFINITY at start-up; reproc then refuses
    to fork (it closes every descriptor below the soft limit and caps that at
    2^20), failing with a stale errno. Bring the soft limit back to a size
    reproc accepts. Process-wide and idempotent. */
void keepFileLimitSpawnable()
{
#if ! JUCE_WINDOWS
    constexpr rlim_t spawnableLimit = 65536;
    rlimit limit {};
    if (getrlimit (RLIMIT_NOFILE, &limit) == 0 && (limit.rlim_cur == RLIM_INFINITY || limit.rlim_cur > (1 << 20)))
    {
        limit.rlim_cur = spawnableLimit;
        setrlimit (RLIMIT_NOFILE, &limit);
    }
#endif
}

/** Runs a tool from an argv array: no shell, an empty environment (plus the
    variables Windows needs to load system DLLs), stdin closed.
    TODO(WP3): route through gc::process::ChildProcess once it exists. */
ToolResult runTool (const std::vector<std::string>& argv, std::chrono::milliseconds deadline)
{
    std::map<std::string, std::string> environment;
#if JUCE_WINDOWS
    for (const auto* name : { "SYSTEMROOT", "WINDIR" })
        if (const auto value = juce::SystemStats::getEnvironmentVariable (name, {}); value.isNotEmpty())
            environment[name] = value.toStdString();
#endif
    keepFileLimitSpawnable();
    reproc::options options;
    options.env.behavior = reproc::env::empty;
    options.env.extra = environment;
    options.redirect.in.type = reproc::redirect::discard;
    options.redirect.out.type = reproc::redirect::discard;
    options.redirect.err.type = reproc::redirect::pipe; // the default would be the parent's stderr
    options.deadline = deadline;
    // Output is drained (EOF) before stop(): the tool is exiting; the deadline bounds a hang.
    options.stop = { { reproc::stop::wait, reproc::milliseconds (10000) },
                     { reproc::stop::terminate, reproc::milliseconds (2000) },
                     { reproc::stop::kill, reproc::milliseconds (2000) } };

    ToolResult result;
    reproc::process process;
    if (const auto error = process.start (argv, options))
    {
        result.errorOutput = "cannot start " + (argv.empty() ? std::string() : argv.front()) + ": " + error.message();
        return result;
    }
    std::string ignored;
    reproc::drain (process, reproc::sink::string (ignored), reproc::sink::string (result.errorOutput));
    const auto [status, error] = process.stop (options.stop);
    result.exitCode = error ? -1 : status;
    if (error)
        result.errorOutput += error.message();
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

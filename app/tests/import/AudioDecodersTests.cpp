// New in the JUCE port: container-based decoder choice per OS (plan §1.3) with
// the FFmpeg fallback for M4A/AAC where the OS has no decoder.
#include <catch2/catch_test_macros.hpp>

#include "gc/import/AudioDecoders.h"
#include "support/AudioTestSupport.h"

#include <cmath>

using gc::AudioContainer;
using gc::AudioDecoders;
using gc::DecodeError;
using gc::DecoderOptions;
using gc::test::fixture;
using gc::test::TempDirectory;

namespace
{
double seconds (const juce::AudioFormatReader& reader)
{
    return static_cast<double> (reader.lengthInSamples) / reader.sampleRate;
}

std::optional<DecodeError::Kind> decodeErrorOf (const std::function<void()>& action)
{
    try
    {
        action();
    }
    catch (const DecodeError& e)
    {
        return e.kind;
    }
    return std::nullopt;
}

/** python3 (or python) from PATH, for the stand-in FFmpeg script. */
std::optional<juce::File> findPython()
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("PATH", {});
    const auto separator = juce::File::getSeparatorChar() == '\\' ? ";" : ":";
    for (const auto& dir : juce::StringArray::fromTokens (path, separator, ""))
    {
        if (dir.isEmpty() || dir.containsIgnoreCase ("WindowsApps")) // Store aliases are not Python
            continue;
        for (const auto* name : { "python3", "python3.exe", "python.exe" })
        {
            const auto candidate = juce::File (dir).getChildFile (name);
            if (candidate.existsAsFile())
                return candidate;
        }
    }
    return std::nullopt;
}

/** A stand-in "ffmpeg": records its arguments next to the output, then writes a
    1 s 48 kHz mono 16-bit WAV to the last argument (or fails with exit 1). */
std::vector<std::string> stubFFmpeg (const TempDirectory& dir, bool fail = false)
{
    const auto python = findPython();
    if (! python)
        SKIP ("no python3 in PATH for the stand-in FFmpeg");
    const auto script = dir / "ffmpeg_stub.py";
    script.replaceWithText (juce::String (R"PY(
import json, os, struct, sys, wave
args = sys.argv[1:]
out = args[-1]
with open(os.path.join(os.path.dirname(out), "args.json"), "w", encoding="utf-8") as f:
    json.dump(args, f)
if )PY") + (fail ? "True" : "False") + R"PY(:
    sys.stderr.write("stub failure\n")
    sys.exit(1)
with wave.open(out, "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(48000)
    w.writeframes(struct.pack("<h", 1000) * 48000)
)PY");
    return { python->getFullPathName().toStdString(), "-I", script.getFullPathName().toStdString() };
}

std::optional<juce::File> installedFFmpeg()
{
    for (const auto* dir : { "/opt/homebrew/bin", "/usr/local/bin", "/usr/bin" })
        if (const auto tool = juce::File (dir).getChildFile ("ffmpeg"); tool.existsAsFile())
            return tool;
    return std::nullopt;
}
} // namespace

TEST_CASE ("AudioDecoders: WAV, AIFF, FLAC and MP3 decode natively on every OS", "[import][decoders]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "tone.wav", 1.5, 48000.0);
    {
        juce::AudioBuffer<float> buffer (1, 22050);
        buffer.clear();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (dir / "tone.aiff");
        auto writer = juce::AiffAudioFormat().createWriterFor (
            stream, juce::AudioFormatWriterOptions {}.withSampleRate (22050).withNumChannels (1).withBitsPerSample (16));
        REQUIRE (writer != nullptr);
        REQUIRE (writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples()));
    }

    const auto wav = AudioDecoders::open (dir / "tone.wav", AudioContainer::wav, {});
    CHECK (wav.reader().sampleRate == 48000.0);
    CHECK (wav.reader().lengthInSamples == 72000);

    const auto aiff = AudioDecoders::open (dir / "tone.aiff", AudioContainer::aiff, {});
    CHECK (aiff.reader().sampleRate == 22050.0);
    CHECK (aiff.reader().lengthInSamples == 22050);

    for (const auto& [name, container] : { std::pair { "plain.flac", AudioContainer::flac }, { "plain.mp3", AudioContainer::mp3 } })
    {
        INFO (name);
        const auto decoded = AudioDecoders::open (fixture (name), container, {});
        CHECK (decoded.reader().sampleRate == 44100.0);
        CHECK (std::abs (seconds (decoded.reader()) - 2.0) < 0.1);
        CHECK_FALSE (decoded.usedFFmpeg());
    }
}

TEST_CASE ("AudioDecoders: M4A/AAC decode natively only on macOS", "[import][decoders]")
{
#if JUCE_MAC
    CHECK (AudioDecoders::decodesNatively (AudioContainer::mpeg4));
    CHECK (AudioDecoders::decodesNatively (AudioContainer::adts));
    for (const auto& [name, container] : { std::pair { "tagged.m4a", AudioContainer::mpeg4 }, { "plain.aac", AudioContainer::adts } })
    {
        INFO (name);
        const auto decoded = AudioDecoders::open (fixture (name), container, {});
        CHECK (decoded.reader().sampleRate == 44100.0);
        CHECK (std::abs (seconds (decoded.reader()) - 2.0) < 0.1);
        CHECK_FALSE (decoded.usedFFmpeg());
    }
#else
    CHECK_FALSE (AudioDecoders::decodesNatively (AudioContainer::mpeg4));
    CHECK_FALSE (AudioDecoders::decodesNatively (AudioContainer::adts));
#endif
    for (const auto container : { AudioContainer::wav, AudioContainer::aiff, AudioContainer::flac, AudioContainer::mp3 })
        CHECK (AudioDecoders::decodesNatively (container));
}

TEST_CASE ("AudioDecoders: M4A without a system decoder or FFmpeg reports the missing decoder", "[import][decoders]")
{
    DecoderOptions options;
    options.systemDecoders = false;
    CHECK (decodeErrorOf ([&] { AudioDecoders::open (fixture ("tagged.m4a"), AudioContainer::mpeg4, options); })
           == DecodeError::Kind::decoderMissing);
#if ! JUCE_MAC
    CHECK (decodeErrorOf ([&] { AudioDecoders::open (fixture ("tagged.m4a"), AudioContainer::mpeg4, {}); })
           == DecodeError::Kind::decoderMissing);
#endif
}

TEST_CASE ("AudioDecoders: data that no decoder accepts is unreadable", "[import][decoders]")
{
    TempDirectory dir;
    const auto fake = dir / "fake.wav";
    REQUIRE (fake.replaceWithText ("RIFF\x01\x02\x03\x04WAVEnot really a wave file"));
    CHECK (decodeErrorOf ([&] { AudioDecoders::open (fake, AudioContainer::wav, {}); }) == DecodeError::Kind::unreadable);
    CHECK (decodeErrorOf ([&] { AudioDecoders::open (dir / "missing.flac", AudioContainer::flac, {}); })
           == DecodeError::Kind::unreadable);
}

TEST_CASE ("AudioDecoders: the FFmpeg fallback passes paths verbatim and cleans up", "[import][decoders]")
{
    TempDirectory dir;
#if JUCE_WINDOWS
    const auto source = dir.file().getChildFile ("my song; it's (live) & $loud.m4a"); // no '"' in Windows names
#else
    const auto source = dir.file().getChildFile ("my song; it's \"live\" & $loud.m4a");
#endif
    REQUIRE (fixture ("tagged.m4a").copyFileTo (source));
    const auto scratch = dir / "scratch";
    REQUIRE (scratch.createDirectory());

    DecoderOptions options;
    options.systemDecoders = false;
    options.ffmpeg = stubFFmpeg (dir);
    options.scratchDirectory = scratch;
    {
        const auto decoded = AudioDecoders::open (source, AudioContainer::mpeg4, options);
        CHECK (decoded.usedFFmpeg());
        CHECK (decoded.reader().sampleRate == 48000.0);
        CHECK (decoded.reader().lengthInSamples == 48000);
    }

    const auto args = juce::JSON::parse (scratch.getChildFile ("args.json"));
    REQUIRE (args.isArray());
    juce::StringArray received;
    for (const auto& value : *args.getArray())
        received.add (value.toString());
    CHECK (received.joinIntoString (" ").startsWith ("-nostdin -hide_banner -v error -y -i "));
    CHECK (received[received.indexOf ("-i") + 1] == source.getFullPathName());
    CHECK (received.contains ("pcm_f32le"));
    // The temporary WAV is gone once the decoded audio is released.
    CHECK (scratch.findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty());
    // The user's file is only read.
    CHECK (source.hasIdenticalContentTo (fixture ("tagged.m4a")));
}

TEST_CASE ("AudioDecoders: a failing FFmpeg makes the file unreadable and leaves no scratch file", "[import][decoders]")
{
    TempDirectory dir;
    const auto scratch = dir / "scratch";
    REQUIRE (scratch.createDirectory());
    DecoderOptions options;
    options.systemDecoders = false;
    options.ffmpeg = stubFFmpeg (dir, true);
    options.scratchDirectory = scratch;
    CHECK (decodeErrorOf ([&] { AudioDecoders::open (fixture ("tagged.m4a"), AudioContainer::mpeg4, options); })
           == DecodeError::Kind::unreadable);
    CHECK (scratch.findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty());
}

TEST_CASE ("AudioDecoders: an FFmpeg that cannot start makes the file unreadable", "[import][decoders]")
{
    TempDirectory dir;
    DecoderOptions options;
    options.systemDecoders = false;
    options.ffmpeg = { (dir / "no-such-ffmpeg").getFullPathName().toStdString() };
    options.scratchDirectory = dir.file();
    try
    {
        AudioDecoders::open (fixture ("tagged.m4a"), AudioContainer::mpeg4, options);
        FAIL ("expected an error");
    }
    catch (const DecodeError& error)
    {
        CHECK (error.kind == DecodeError::Kind::unreadable);
        CHECK (juce::String (error.what()).contains ("no-such-ffmpeg"));
    }
    CHECK (dir.file().findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty());
}

TEST_CASE ("AudioDecoders: a real FFmpeg decodes M4A and ADTS", "[import][decoders]")
{
    const auto ffmpeg = installedFFmpeg();
    if (! ffmpeg)
        SKIP ("FFmpeg is not installed (optional dependency)");
    DecoderOptions options;
    options.systemDecoders = false;
    options.ffmpeg = { ffmpeg->getFullPathName().toStdString() };
    for (const auto& [name, container] : { std::pair { "tagged.m4a", AudioContainer::mpeg4 }, { "plain.aac", AudioContainer::adts } })
    {
        INFO (name);
        const auto decoded = AudioDecoders::open (fixture (name), container, options);
        CHECK (decoded.usedFFmpeg());
        CHECK (decoded.reader().sampleRate == 44100.0);
        CHECK (decoded.reader().numChannels == 2);
        CHECK (std::abs (seconds (decoded.reader()) - 2.0) < 0.1);
    }
}

// Port of ExportOptionsTests.swift (speed, pitch and MP3 export). The
// `toolLocatorSearchesOnlyTheGivenDirectories` test is in tests/process
// (WP3). MP3 export is tested with a stand-in "ffmpeg" Python script on every
// OS, and with the real FFmpeg when one is installed in a fixed directory.
#include <catch2/catch_test_macros.hpp>

#include "export/ExportTestSupport.h"
#include "gc/export/MixdownExporter.h"
#include "gc/export/TimePitchRenderer.h"
#include "gc/import/AudioSniffer.h"
#include "gc/process/ToolLocator.h"
#include "process/TestPython.h"

#include <cmath>
#include <map>

using gc::ExportError;
using gc::ExportFormat;
using gc::ExportOptions;
using gc::MixdownExporter;
using gc::MixerState;
using gc::StemKind;
using gc::test::TempDirectory;

namespace
{
std::map<StemKind, juce::File> tone (const TempDirectory& dir, double seconds = 2)
{
    const auto file = dir / "guitar.wav";
    gc::test::writeTone (file, seconds, 44100, 2, [] (juce::int64 n, double sr) { return gc::test::sine (0.4, 440, n, sr); });
    return { { StemKind::guitar, file } };
}

MixerState guitar() { return MixerState ({ StemKind::guitar }); }

double seconds (const gc::test::LoadedAudio& audio) { return audio.buffer.getNumSamples() / audio.sampleRate; }

double frequency (const gc::test::LoadedAudio& audio)
{
    return gc::test::zeroCrossingFrequency (audio.buffer, audio.sampleRate, 22050, audio.buffer.getNumSamples() - 22050);
}

/** Names in `directory`, sorted. */
juce::StringArray contents (const juce::File& directory)
{
    juce::StringArray names;
    for (const auto& file : directory.findChildFiles (juce::File::findFilesAndDirectories, false, "*"))
        names.add (file.getFileName());
    names.sort (false);
    return names;
}

/** A stand-in "ffmpeg" kept in its own folder: records its arguments there as
    args.json, then copies the input to the output (or fails with exit 1). */
std::vector<std::string> standInFFmpeg (const juce::File& folder, bool fail)
{
    const auto python = gc::test::python();
    if (! python)
        SKIP ("no Python 3 for the stand-in FFmpeg");
    folder.createDirectory();
    const auto script = folder.getChildFile ("ffmpeg_stub.py");
    script.replaceWithText (juce::String (R"PY(
import json, os, shutil, sys
args = sys.argv[1:]
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "args.json"), "w", encoding="utf-8") as f:
    json.dump(args, f)
out = args[-1]
with open(out, "wb") as f:
    f.write(b"partial")
if )PY") + (fail ? "True" : "False") + R"PY(:
    sys.stderr.write("  stub failure: no lame  \n")
    sys.exit(1)
shutil.copyfile(args[args.index("-i") + 1], out)
)PY");
    return { python->getFullPathName().toStdString(), "-I", script.getFullPathName().toStdString() };
}

std::optional<ExportError> exportErrorOf (const std::function<void()>& action)
{
    try
    {
        action();
    }
    catch (const ExportError& error)
    {
        return error;
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("ExportOptions: a slowed export is longer but keeps the pitch", "[export][options]")
{
    TempDirectory dir;
    const auto out = dir / "slow.wav";
    ExportOptions options;
    options.rate = 0.5f;
    MixdownExporter::exportMix (tone (dir), guitar(), out, options);
    const auto b = gc::test::readAll (out);
    CHECK (std::abs (seconds (b) - 4.0) < 0.05);
    CHECK (std::abs (frequency (b) - 440) < 5);
    CHECK (b.bitsPerSample == 24);
}

TEST_CASE ("ExportOptions: a transposed export shifts the pitch", "[export][options]")
{
    TempDirectory dir;
    const auto out = dir / "up.wav";
    ExportOptions options;
    options.pitchSemitones = 12;
    MixdownExporter::exportMix (tone (dir), guitar(), out, options);
    const auto b = gc::test::readAll (out);
    CHECK (std::abs (seconds (b) - 2.0) < 0.05);
    CHECK (std::abs (frequency (b) - 880) < 10);
}

TEST_CASE ("ExportOptions: speed and pitch are clamped to the player's range", "[export][options]")
{
    TempDirectory dir;
    const auto out = dir / "fast.wav";
    ExportOptions options;
    options.rate = 3;            // player maximum 1.5
    options.pitchSemitones = 20; // player maximum +12
    MixdownExporter::exportMix (tone (dir, 3), guitar(), out, options);
    const auto b = gc::test::readAll (out);
    CHECK (std::abs (seconds (b) - 2.0) < 0.05);
    CHECK (std::abs (frequency (b) - 880) < 10);
}

TEST_CASE ("ExportOptions: a stretched loud mix gets one static gain to the ceiling", "[export][options]")
{
    TempDirectory dir;
    const auto file = dir / "guitar.wav";
    gc::test::writeTone (file, 2, 44100, 2, [] (juce::int64 n, double sr) { return gc::test::sine (0.9, 440, n, sr); });
    auto mixer = guitar();
    mixer[StemKind::guitar].volume = 2;
    ExportOptions options;
    options.rate = 0.75f;
    options.format = ExportFormat::flac;
    const auto out = dir / "loud.flac";
    const auto report = MixdownExporter::exportMix ({ { StemKind::guitar, file } }, mixer, out, options);
    CHECK (report.sourcePeak > 1.5f);
    CHECK (std::abs (report.normalizationGain * report.sourcePeak - MixdownExporter::ceiling) < 1e-6f);
    const auto peak = gc::test::audioPeak (out);
    CHECK (peak <= 0.99f);
    CHECK (peak > 0.97f);
}

TEST_CASE ("ExportOptions: the time-pitch renderer reports the output peak", "[export][options]")
{
    TempDirectory dir;
    tone (dir);
    const auto out = dir / "wet.wav";
    const auto peak = gc::TimePitchRenderer::process (dir / "guitar.wav", out, 1.25f, -3, gc::audio::WriterSpec::scratch());
    const auto audio = gc::test::readAll (out);
    CHECK (audio.buffer.getNumSamples() == static_cast<int> (std::llround (88200 / 1.25)));
    CHECK (std::abs (peak - gc::test::audioPeak (audio.buffer)) < 1e-6f);
    CHECK (peak > 0.3f);
}

TEST_CASE ("ExportOptions: MP3 export without an encoder fails", "[export][options][mp3]")
{
    TempDirectory dir;
    const auto stems = tone (dir);
    ExportOptions options;
    options.format = ExportFormat::mp3;
    const auto error = exportErrorOf ([&] { MixdownExporter::exportMix (stems, guitar(), dir / "x.mp3", options); });
    REQUIRE (error.has_value());
    CHECK (error->kind() == ExportError::Kind::encoderMissing);
#if JUCE_MAC
    CHECK (std::string (error->what()) == "MP3 export needs FFmpeg (brew install ffmpeg).");
#else
    CHECK (std::string (error->what()) == "MP3 export needs FFmpeg. Install FFmpeg and try again.");
#endif
    CHECK_FALSE ((dir / "x.mp3").exists());
}

TEST_CASE ("ExportOptions: MP3 export runs the encoder with an argument array", "[export][options][mp3]")
{
    TempDirectory dir, tools;
    const auto out = dir / "my mix; $(echo hi) & 'q'.mp3";
    ExportOptions options;
    options.format = ExportFormat::mp3;
    options.encoder = standInFFmpeg (tools.file(), false);
    MixdownExporter::exportMix (tone (dir), guitar(), out, options);

    const auto args = juce::JSON::parse (tools.file().getChildFile ("args.json"));
    REQUIRE (args.isArray());
    juce::StringArray received;
    for (const auto& arg : *args.getArray())
        received.add (arg.toString());
    REQUIRE (received.size() == 14);
    CHECK (received.joinIntoString (" ").startsWith ("-nostdin -hide_banner -v error -y -i "));
    CHECK (received.joinIntoString (" ").contains (" -codec:a libmp3lame -b:a 320k -f mp3 "));
    // FFmpeg writes a hidden partial file next to the export, which then replaces it.
    const juce::File encoded (received[13]);
    CHECK (encoded.getParentDirectory() == dir.file());
    CHECK (encoded.getFileName().startsWith ("." + out.getFileName() + ".partial-")); // verbatim, never through a shell
    CHECK_FALSE (encoded.exists());
    const juce::File intermediate (received[6]);
    CHECK_FALSE (intermediate.getParentDirectory() == dir.file());
    CHECK_FALSE (intermediate.exists()); // the scratch files are removed

    // The stand-in copied the 24-bit WAV intermediate (read as WAV: the name ends in .mp3).
    CHECK (gc::AudioSniffer::container (out) == gc::AudioContainer::wav);
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> copied (wav.createReaderFor (out.createInputStream().release(), true));
    REQUIRE (copied != nullptr);
    CHECK (copied->bitsPerSample == 24);
    CHECK (copied->numChannels == 2);
    CHECK (copied->lengthInSamples == 88200);
    // No temporary files are left next to the export.
    CHECK (contents (dir.file()) == juce::StringArray { "guitar.wav", out.getFileName() });
}

TEST_CASE ("ExportOptions: a failing MP3 encoder removes its output and reports why", "[export][options][mp3]")
{
    TempDirectory dir, tools;
    const auto out = dir / "mix.mp3";
    ExportOptions options;
    options.format = ExportFormat::mp3;
    options.encoder = standInFFmpeg (tools.file(), true);
    const auto stems = tone (dir);
    const auto error = exportErrorOf ([&] { MixdownExporter::exportMix (stems, guitar(), out, options); });
    REQUIRE (error.has_value());
    CHECK (error->kind() == ExportError::Kind::encoderFailed);
    CHECK (error->detail() == "stub failure: no lame");
    CHECK (std::string (error->what()) == "The MP3 encoder failed: stub failure: no lame");
    CHECK_FALSE (out.exists());
    CHECK (contents (dir.file()) == juce::StringArray { "guitar.wav" });
}

TEST_CASE ("ExportOptions: an encoder that cannot start is reported as a failure", "[export][options][mp3]")
{
    TempDirectory dir;
    ExportOptions options;
    options.format = ExportFormat::mp3;
    options.encoder = { (dir / "no-such-ffmpeg").getFullPathName().toStdString() };
    const auto stems = tone (dir);
    const auto error = exportErrorOf ([&] { MixdownExporter::exportMix (stems, guitar(), dir / "x.mp3", options); });
    REQUIRE (error.has_value());
    CHECK (error->kind() == ExportError::Kind::encoderFailed);
    CHECK_FALSE ((dir / "x.mp3").exists());
}

TEST_CASE ("ExportOptions: MP3 export uses the external encoder", "[export][options][mp3][ffmpeg]")
{
    const auto ffmpeg = gc::process::ToolLocator::ffmpeg();
    if (! ffmpeg)
        SKIP ("FFmpeg is not installed in a fixed directory (optional dependency)");
    TempDirectory dir;
    const auto out = dir / "mix.mp3";
    ExportOptions options;
    options.format = ExportFormat::mp3;
    options.encoder = { ffmpeg->getFullPathName().toStdString() };
    MixdownExporter::exportMix (tone (dir), guitar(), out, options);
    CHECK (gc::AudioSniffer::container (out) == gc::AudioContainer::mp3);
    const auto b = gc::test::readAll (out);
    CHECK (std::abs (seconds (b) - 2.0) < 0.1);
    // No temporary files are left next to the export.
    CHECK (contents (dir.file()) == juce::StringArray { "guitar.wav", "mix.mp3" });
}

TEST_CASE ("ExportOptions: a failed MP3 export keeps an existing destination byte-identical", "[export][options][mp3]")
{
    TempDirectory dir, tools;
    const auto out = dir / "mix.mp3";
    out.replaceWithText ("the user's previous export");
    const auto before = gc::test::fileBytes (out);
    const auto stems = tone (dir);
    for (const auto unstartable : { false, true })
    {
        INFO ("unstartable: " << unstartable);
        ExportOptions options;
        options.format = ExportFormat::mp3;
        options.encoder = unstartable ? std::vector { (tools / "no-such-ffmpeg").getFullPathName().toStdString() }
                                      : standInFFmpeg (tools.file(), true);
        const auto error = exportErrorOf ([&] { MixdownExporter::exportMix (stems, guitar(), out, options); });
        REQUIRE (error.has_value());
        CHECK (error->kind() == ExportError::Kind::encoderFailed);
        CHECK (gc::test::fileBytes (out) == before);
        juce::StringArray names;
        for (const auto& file : dir.file().findChildFiles (juce::File::findFilesAndDirectories, false, "*"))
            names.add (file.getFileName()); // hidden files included
        names.sort (false);
        CHECK (names == juce::StringArray { "guitar.wav", "mix.mp3" });
    }
}

// Port of MixdownExporterTests.swift, plus pan, format and error cases.
#include <catch2/catch_test_macros.hpp>

#include "export/ExportTestSupport.h"
#include "gc/export/ExportSelection.h"
#include "gc/export/MixdownExporter.h"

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
using Stems = std::map<StemKind, juce::File>;

Stems stems (const TempDirectory& dir, double vocalsAmp = 0.3, double instAmp = 0.2)
{
    const auto v = dir / "vocals.wav", i = dir / "instrumental.wav";
    gc::test::writeTone (v, 1.2, 44100, 2, [=] (juce::int64 n, double sr) { return gc::test::sine (vocalsAmp, 440, n, sr); });
    gc::test::writeTone (i, 1.2, 44100, 2, [=] (juce::int64 n, double sr) { return gc::test::sine (instAmp, 110, n, sr); });
    return { { StemKind::vocals, v }, { StemKind::instrumental, i } };
}

MixerState twoStems() { return MixerState ({ StemKind::vocals, StemKind::instrumental }); }

std::optional<ExportError::Kind> exportErrorOf (const std::function<void()>& action)
{
    try
    {
        action();
    }
    catch (const ExportError& error)
    {
        return error.kind();
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("MixdownExporter: a vocals-only export matches the vocal stem", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir);
    auto mixer = twoStems();
    mixer[StemKind::instrumental].isMuted = true;
    const auto out = dir / "export.wav";
    const auto report = MixdownExporter::exportMix (s, mixer, out);
    const auto exported = gc::test::readAll (out), vocals = gc::test::readAll (s.at (StemKind::vocals));
    REQUIRE (exported.buffer.getNumSamples() == vocals.buffer.getNumSamples());
    float maxDiff = 0;
    for (int i = 0; i < vocals.buffer.getNumSamples(); ++i)
        maxDiff = std::max (maxDiff, std::abs (exported.buffer.getSample (0, i) - vocals.buffer.getSample (0, i)));
    CHECK (maxDiff < 1e-4f); // 24-bit quantisation
    CHECK (report.normalizationGain == 1);
    CHECK (exported.bitsPerSample == 24);
    CHECK_FALSE (exported.usesFloatingPointData);
    CHECK (exported.buffer.getNumChannels() == 2);
}

TEST_CASE ("MixdownExporter: the mix sums stems with their gains", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir);
    auto mixer = twoStems();
    mixer[StemKind::vocals].volume = 0.5f;
    const auto out = dir / "mix.wav";
    MixdownExporter::exportMix (s, mixer, out);
    const auto mix = gc::test::readAll (out), v = gc::test::readAll (s.at (StemKind::vocals)),
               inst = gc::test::readAll (s.at (StemKind::instrumental));
    const int i = 1234;
    const auto expected = 0.5f * v.buffer.getSample (0, i) + inst.buffer.getSample (0, i);
    CHECK (std::abs (mix.buffer.getSample (0, i) - expected) < 1e-4f);
}

TEST_CASE ("MixdownExporter: a loud mix is scaled to avoid clipping", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir, 0.9, 0.9);
    const auto out = dir / "loud.wav";
    const auto report = MixdownExporter::exportMix (s, twoStems(), out);
    CHECK (report.sourcePeak > 1);
    CHECK (report.normalizationGain < 1);
    CHECK (std::abs (report.normalizationGain * report.sourcePeak - MixdownExporter::ceiling) < 1e-6f);
    const auto peak = gc::test::audioPeak (out);
    CHECK (peak <= 0.99f);
    CHECK (peak > 0.97f); // one static gain, peak at about −0.18 dBFS
}

TEST_CASE ("MixdownExporter: exports FLAC", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir);
    const auto out = dir / "mix.flac";
    ExportOptions options;
    options.format = ExportFormat::flac;
    MixdownExporter::exportMix (s, twoStems(), out, options);
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (out.createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    CHECK (reader->lengthInSamples == static_cast<juce::int64> (1.2 * 44100));
    CHECK (reader->bitsPerSample == 24);
    CHECK (reader->numChannels == 2);
}

TEST_CASE ("MixdownExporter: a silent mix is refused", "[export][mixdown]")
{
    TempDirectory dir;
    auto mixer = twoStems();
    mixer[StemKind::vocals].isMuted = true;
    mixer[StemKind::instrumental].isMuted = true;
    const auto s = stems (dir);
    CHECK (exportErrorOf ([&] { MixdownExporter::exportMix (s, mixer, dir / "x.wav"); }) == ExportError::Kind::nothingToExport);
    auto quiet = twoStems();
    quiet.masterVolume = 0;
    CHECK (exportErrorOf ([&] { MixdownExporter::exportMix (s, quiet, dir / "x.wav"); }) == ExportError::Kind::nothingToExport);
    CHECK_FALSE ((dir / "x.wav").exists());
    CHECK (std::string (ExportError (ExportError::Kind::nothingToExport).what())
           == "Every stem is silent in the current mix, so there is nothing to export.");
}

TEST_CASE ("MixdownExporter: stems of different lengths or rates are refused", "[export][mixdown]")
{
    TempDirectory dir;
    auto s = stems (dir);
    gc::test::writeTone (s.at (StemKind::instrumental), 1.0);
    CHECK (exportErrorOf ([&] { MixdownExporter::exportMix (s, twoStems(), dir / "x.wav"); })
           == ExportError::Kind::mismatchedStems);
    gc::test::writeTone (s.at (StemKind::instrumental), 1.2, 48000);
    CHECK (exportErrorOf ([&] { MixdownExporter::exportMix (s, twoStems(), dir / "x.wav"); })
           == ExportError::Kind::mismatchedStems);
    // A muted stem is not read, so it cannot get in the way.
    auto mixer = twoStems();
    mixer[StemKind::instrumental].isMuted = true;
    CHECK_NOTHROW (MixdownExporter::exportMix (s, mixer, dir / "x.wav"));
}

TEST_CASE ("MixdownExporter: pan follows the balance law and mono stems feed both sides", "[export][mixdown]")
{
    TempDirectory dir;
    const auto mono = dir / "guitar.wav";
    gc::test::writeTone (mono, 0.5, 44100, 1, [] (juce::int64, double) { return 0.4f; });
    MixerState mixer ({ StemKind::guitar });
    mixer[StemKind::guitar].pan = -0.5f;
    mixer.masterVolume = 0.5f;
    const auto out = dir / "pan.wav";
    MixdownExporter::exportMix ({ { StemKind::guitar, mono } }, mixer, out);
    const auto audio = gc::test::readAll (out);
    // left: 0.4 · 0.5 · min(1, 1.5) = 0.2; right: 0.4 · 0.5 · min(1, 0.5) = 0.1
    CHECK (std::abs (audio.buffer.getSample (0, 100) - 0.2f) < 1e-4f);
    CHECK (std::abs (audio.buffer.getSample (1, 100) - 0.1f) < 1e-4f);
}

TEST_CASE ("MixdownExporter: exports a single stem and the backing track", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir);
    auto mixer = twoStems();
    mixer[StemKind::vocals].isSoloed = true;
    const auto backing = dir / "backing.wav";
    MixdownExporter::exportMix (s, gc::ExportSelection::withoutVocals().mixer (mixer), backing);
    const auto b = gc::test::readAll (backing), inst = gc::test::readAll (s.at (StemKind::instrumental));
    CHECK (std::abs (b.buffer.getSample (0, 777) - inst.buffer.getSample (0, 777)) < 1e-4f);
    const auto single = dir / "single.wav";
    MixdownExporter::exportMix (s, gc::ExportSelection::stem (StemKind::vocals).mixer (mixer), single);
    const auto one = gc::test::readAll (single), v = gc::test::readAll (s.at (StemKind::vocals));
    CHECK (std::abs (one.buffer.getSample (1, 4321) - v.buffer.getSample (1, 4321)) < 1e-4f);
}

namespace
{
/** Everything in `directory` (hidden files included), sorted. */
juce::StringArray allNames (const juce::File& directory)
{
    juce::StringArray names;
    for (const auto& file : directory.findChildFiles (juce::File::findFilesAndDirectories, false, "*"))
        names.add (file.getFileName());
    names.sort (false);
    return names;
}
} // namespace

TEST_CASE ("MixdownExporter: a cancelled export leaves no file", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir);
    gc::process::CancelToken cancel;
    cancel.cancel();
    ExportOptions options;
    options.cancel = &cancel;
    CHECK (exportErrorOf ([&] { MixdownExporter::exportMix (s, twoStems(), dir / "x.wav", options); })
           == ExportError::Kind::cancelled);
    CHECK_FALSE ((dir / "x.wav").exists());
}

TEST_CASE ("MixdownExporter: a cancelled export keeps an existing destination byte-identical", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir);
    const auto out = dir / "export.wav";
    out.replaceWithText ("the user's previous export");
    const auto before = gc::test::fileBytes (out);
    for (const auto stretched : { false, true })
    {
        INFO ("stretched: " << stretched);
        gc::process::CancelToken cancel;
        cancel.cancel();
        ExportOptions options;
        options.cancel = &cancel;
        options.rate = stretched ? 0.8f : 1.0f;
        CHECK (exportErrorOf ([&] { MixdownExporter::exportMix (s, twoStems(), out, options); })
               == ExportError::Kind::cancelled);
        CHECK (gc::test::fileBytes (out) == before);
        CHECK (allNames (dir.file()) == juce::StringArray { "export.wav", "instrumental.wav", "vocals.wav" });
    }
}

TEST_CASE ("MixdownExporter: a successful export replaces an existing destination", "[export][mixdown]")
{
    TempDirectory dir;
    const auto s = stems (dir);
    const auto out = dir / "export.wav";
    out.replaceWithText ("the user's previous export");
    MixdownExporter::exportMix (s, twoStems(), out);
    CHECK (gc::test::readAll (out).buffer.getNumSamples() == static_cast<int> (1.2 * 44100));
    CHECK (allNames (dir.file()) == juce::StringArray { "export.wav", "instrumental.wav", "vocals.wav" });
}

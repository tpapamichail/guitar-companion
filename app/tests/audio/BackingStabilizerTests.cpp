// Port of BackingStabilizerTests.swift.
#include <catch2/catch_test_macros.hpp>

#include "export/ExportTestSupport.h"
#include "gc/audio/BackingStabilizer.h"
#include "gc/export/ExportSelection.h"
#include "gc/export/MixdownExporter.h"

#include <cmath>
#include <map>
#include <vector>

using gc::StemKind;
using gc::audio::BackingStabilizer;
using gc::test::audioLevelDB;
using gc::test::TempDirectory;

namespace
{
float sinOf (double radians) { return std::sin (static_cast<float> (radians)); }

bool within (double t, double from, double to) { return t >= from && t < to; }
} // namespace

TEST_CASE ("BackingStabilizer: lifts only voice-related dips and links all backing lanes", "[audio][stabilizer]")
{
    TempDirectory dir;
    const auto voice = dir / "vocals.wav", bass = dir / "bass.wav", drums = dir / "drums.wav";
    const double duration = 16.013;
    const auto pi = juce::MathConstants<double>::pi;
    gc::test::writeTone (voice, duration, 12000, 2, [pi] (juce::int64 i, double sr)
                         {
                             const auto t = static_cast<double> (i) / sr;
                             return within (t, 3, 6) || within (t, 9, 15) ? 0.32f * sinOf (t * 660 * pi) : 0.0f;
                         });
    for (const auto& [file, laneScale] : { std::pair { bass, 1.0f }, std::pair { drums, 0.5f } })
    {
        gc::test::writeTone (file, duration, 12000, 2, [pi, scale = laneScale] (juce::int64 i, double sr)
                             {
                                 const auto t = static_cast<double> (i) / sr;
                                 if (i == 61200)
                                     return 0.96f * scale;
                                 const float amplitude = within (t, 3, 8) ? 0.16f : (t < 12 ? 0.26f : 0.0001f);
                                 return amplitude * scale * sinOf (t * 220 * pi);
                             });
    }
    const auto original = gc::test::fileBytes (bass);
    const std::map<StemKind, juce::File> sources { { StemKind::vocals, voice }, { StemKind::bass, bass }, { StemKind::drums, drums } };
    const auto processed = BackingStabilizer::processedStems (sources);
    REQUIRE (processed.count (StemKind::bass) == 1);
    REQUIRE (processed.count (StemKind::drums) == 1);
    const auto b = processed.at (StemKind::bass), d = processed.at (StemKind::drums);
    CHECK (processed.at (StemKind::vocals) == voice);
    CHECK (b != bass);
    CHECK (d != drums);
    CHECK (b == dir.file().getChildFile ("stable-backing-v1").getChildFile ("bass.wav"));
    CHECK (gc::test::fileBytes (bass) == original);

    const auto boost = [] (const juce::File& input, const juce::File& output, double start)
    { return audioLevelDB (output, start, start + 0.6) - audioLevelDB (input, start, start + 0.6); };
    const auto gain = boost (bass, b, 3.8);
    INFO ("boost at 3.8 s: " << gain << " dB");
    CHECK (gain > 2.5);
    CHECK (gain <= 4.01);
    CHECK (std::abs (boost (drums, d, 3.8) - gain) < 0.01);
    CHECK (gc::test::audioPeak (b) <= 1);
    for (const auto t : { 1.0, 6.9, 10.1, 13.0 })
    {
        INFO ("t = " << t);
        CHECK (std::abs (boost (bass, b, t)) < 0.05);
    }
    const auto processedAudio = gc::test::readAll (b), sourceAudio = gc::test::readAll (bass);
    CHECK (processedAudio.buffer.getNumSamples() == sourceAudio.buffer.getNumSamples());
    CHECK (processedAudio.sampleRate == 12000);
    CHECK (processedAudio.buffer.getNumChannels() == 2);

    gc::MixerState mixer ({ StemKind::vocals, StemKind::bass, StemKind::drums });
    mixer.stabilizeBacking = true;
    const auto exported = dir / "export.wav";
    gc::MixdownExporter::exportMix (sources, gc::ExportSelection::withoutVocals().mixer (mixer), exported);
    const auto drop = audioLevelDB (exported, 1, 1.6) - audioLevelDB (exported, 3.8, 4.4);
    INFO ("level drop in the export: " << drop << " dB");
    CHECK (std::abs (drop) < 1.8);

    const auto created = b.getLastModificationTime();
    CHECK (BackingStabilizer::processedStems (sources) == processed);
    CHECK (b.getLastModificationTime() == created);
}

TEST_CASE ("BackingStabilizer: independent vocal and backing changes do not trigger compensation", "[audio][stabilizer]")
{
    // A singer entering on top of a constant backing, followed by a
    // change in instrumentation while the singer holds a steady note.
    std::vector<double> music, voice;
    for (int i = 0; i < 200; ++i)
    {
        music.push_back (i < 100 ? 0.04 : 0.016);
        voice.push_back (i >= 60 && i < 150 ? 0.024 : 0);
    }
    const auto gains = BackingStabilizer::gains (voice, music, std::vector<float> (200, 0.4f));
    for (const auto g : gains)
        CHECK (g == 1.0f);
}

TEST_CASE ("BackingStabilizer: gain ramps are bounded on both sides of a peak", "[audio][stabilizer]")
{
    std::vector<double> music, voice;
    for (int i = 0; i < 180; ++i)
    {
        music.push_back (i >= 50 && i < 135 ? 0.012 : 0.04);
        voice.push_back (0.04 - music.back());
    }
    std::vector<float> peaks (music.size(), 0.4f);
    peaks[90] = 0.99f;
    const auto gains = BackingStabilizer::gains (voice, music, peaks);
    REQUIRE (gains.size() == music.size());
    CHECK (gains[70] > 1.5f);
    CHECK (gains[110] > 1.5f);
    CHECK (gains[90] <= 1.001f);
    CHECK (gains[91] <= 1.001f);
    for (std::size_t i = 1; i < gains.size(); ++i)
        CHECK (std::abs (20 * std::log10 (gains[i] / gains[i - 1])) <= 0.501f);
}

TEST_CASE ("BackingStabilizer: short inputs give no curve", "[audio][stabilizer]")
{
    CHECK (BackingStabilizer::gains (std::vector<double> (20, 0.02), std::vector<double> (20, 0.01),
                                     std::vector<float> (20, 0.4f))
               .empty());
}

TEST_CASE ("BackingStabilizer: silent voice needs no copies and unaligned inputs are rejected", "[audio][stabilizer]")
{
    TempDirectory dir;
    const auto vocals = dir / "vocals.wav", music = dir / "instrumental.wav";
    gc::test::writeTone (vocals, 1, 44100, 2, [] (juce::int64, double) { return 0.0f; });
    gc::test::writeTone (music, 1);
    const std::map<StemKind, juce::File> sources { { StemKind::vocals, vocals }, { StemKind::instrumental, music } };
    CHECK (BackingStabilizer::processedStems (sources) == sources);
    CHECK_FALSE ((dir / "stable-backing-v1").exists());
    gc::test::writeTone (music, 0.6);
    CHECK_THROWS_AS (BackingStabilizer::processedStems (sources), gc::audio::MismatchedStemsError);
}

TEST_CASE ("BackingStabilizer: without vocals or backing the stems are returned as they are", "[audio][stabilizer]")
{
    TempDirectory dir;
    const auto vocals = dir / "vocals.wav", drums = dir / "drums.wav";
    const std::map<StemKind, juce::File> onlyVocals { { StemKind::vocals, vocals } };
    const std::map<StemKind, juce::File> onlyDrums { { StemKind::drums, drums } };
    CHECK (BackingStabilizer::processedStems (onlyVocals) == onlyVocals);
    CHECK (BackingStabilizer::processedStems (onlyDrums) == onlyDrums);
}

TEST_CASE ("BackingStabilizer: a cancelled analysis stops and leaves nothing behind", "[audio][stabilizer]")
{
    TempDirectory dir;
    const auto vocals = dir / "vocals.wav", music = dir / "instrumental.wav";
    gc::test::writeTone (vocals, 2);
    gc::test::writeTone (music, 2);
    gc::process::CancelToken cancel;
    cancel.cancel();
    CHECK_THROWS_AS (BackingStabilizer::processedStems ({ { StemKind::vocals, vocals }, { StemKind::instrumental, music } },
                                                        &cancel),
                     gc::audio::ProcessingCancelled);
    CHECK (dir.file().getNumberOfChildFiles (juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles, "*") == 2);
    CHECK (dir.file().findChildFiles (juce::File::findDirectories, false, "*").isEmpty());
}

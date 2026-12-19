// Port of VocalLevelerTests.swift.
#include <catch2/catch_test_macros.hpp>

#include "export/ExportTestSupport.h"
#include "gc/audio/VocalLeveler.h"

#include <algorithm>
#include <random>
#include <vector>

using gc::audio::VocalLeveler;
using gc::test::audioLevelDB;
using gc::test::TempDirectory;

namespace
{
struct Phrase
{
    double start;
    float amplitude;
};

/** Phrases (2 s each) with silence between: loud, quiet, loud, very quiet. */
const std::vector<Phrase> phrases { { 0, 0.9f }, { 3, 0.09f }, { 6, 0.6f }, { 9, 0.07f } };

void writePhrases (const juce::File& file)
{
    gc::test::writeTone (file, 12, 44100, 2, [] (juce::int64 i, double sr)
                         {
                             const auto t = static_cast<double> (i) / sr;
                             for (const auto& p : phrases)
                                 if (t >= p.start && t < p.start + 2)
                                     return gc::test::sine (p.amplitude, 220, i, sr);
                             return 0.0f;
                         });
}

std::vector<double> phraseLevels (const juce::File& file)
{
    std::vector<double> levels;
    for (const auto& p : phrases)
        levels.push_back (audioLevelDB (file, p.start + 0.5, p.start + 1.5));
    return levels;
}

double spread (const std::vector<double>& values)
{
    const auto [low, high] = std::minmax_element (values.begin(), values.end());
    return *high - *low;
}
} // namespace

TEST_CASE ("VocalLeveler: evens out loud and quiet phrases", "[audio][leveler]")
{
    TempDirectory dir;
    const auto input = dir / "vocals.wav", output = dir / "leveled.wav";
    writePhrases (input);
    const auto original = gc::test::fileBytes (input);
    VocalLeveler::render (input, output);

    const auto before = phraseLevels (input), after = phraseLevels (output);
    CHECK (spread (before) > 20);
    INFO ("phrase levels after (dB): " << after[0] << ", " << after[1] << ", " << after[2] << ", " << after[3]);
    CHECK (spread (after) < 4);
    CHECK (gc::test::audioPeak (output) <= 1);
    CHECK (gc::test::fileBytes (input) == original); // the stem itself is never changed
}

TEST_CASE ("VocalLeveler: leaves silence and background noise alone", "[audio][leveler]")
{
    TempDirectory dir;
    const auto input = dir / "vocals.wav", output = dir / "leveled.wav";
    // A phrase, then 3 s of faint hiss at -66 dB that must not be boosted.
    std::mt19937 random (7);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
    gc::test::writeTone (input, 6, 44100, 2, [&] (juce::int64 i, double sr)
                         {
                             const auto t = static_cast<double> (i) / sr;
                             return t < 2 ? gc::test::sine (0.3, 220, i, sr) : 0.0005f * noise (random);
                         });
    VocalLeveler::render (input, output);
    const auto hissBefore = audioLevelDB (input, 3, 5.5), hissAfter = audioLevelDB (output, 3, 5.5);
    INFO ("hiss " << hissBefore << " -> " << hissAfter << " dB");
    CHECK (hissAfter < hissBefore + 1);
}

TEST_CASE ("VocalLeveler: keeps length, rate and channels", "[audio][leveler]")
{
    TempDirectory dir;
    const auto input = dir / "vocals.wav", output = dir / "leveled.wav";
    gc::test::writeTone (input, 1.3, 48000);
    VocalLeveler::render (input, output);
    const auto a = gc::test::readAll (input), b = gc::test::readAll (output);
    CHECK (b.buffer.getNumSamples() == a.buffer.getNumSamples());
    CHECK (b.sampleRate == 48000);
    CHECK (b.buffer.getNumChannels() == a.buffer.getNumChannels());
    CHECK (b.usesFloatingPointData);
}

TEST_CASE ("VocalLeveler: a silent or unreadable stem", "[audio][leveler]")
{
    TempDirectory dir;
    const auto silent = dir / "silent.wav", output = dir / "leveled.wav";
    gc::test::writeTone (silent, 0.5, 44100, 1, [] (juce::int64, double) { return 0.0f; });
    VocalLeveler::render (silent, output); // nothing above the gate: copied unchanged
    const auto copy = gc::test::readAll (output);
    CHECK (copy.buffer.getNumChannels() == 1);
    CHECK (copy.buffer.getNumSamples() == 22050);
    CHECK (gc::test::audioPeak (copy.buffer) == 0);

    (dir / "broken.wav").replaceWithText ("not audio");
    CHECK_THROWS_AS (VocalLeveler::render (dir / "broken.wav", output), std::runtime_error);
}

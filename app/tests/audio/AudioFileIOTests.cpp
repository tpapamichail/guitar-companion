// New in the JUCE port: gc::audio::AudioFileIO replaces AVAudioFile (readers per
// OS, WAV/FLAC writers with explicit bit depths, float WAV scratch files).
#include <catch2/catch_test_macros.hpp>

#include "gc/audio/AudioFileIO.h"
#include "support/AudioTestSupport.h"

#include <cmath>

using gc::audio::AudioFileIO;
using gc::audio::FileType;
using gc::audio::SampleFormat;
using gc::audio::WriterSpec;
using gc::test::TempDirectory;

namespace
{
/** Two channels of different ramps in [-0.9, 0.9]. */
juce::AudioBuffer<float> ramps (int frames)
{
    juce::AudioBuffer<float> buffer (2, frames);
    for (int n = 0; n < frames; ++n)
    {
        const auto t = static_cast<float> (n) / static_cast<float> (frames);
        buffer.setSample (0, n, -0.9f + 1.8f * t);
        buffer.setSample (1, n, 0.9f - 1.8f * t * t);
    }
    return buffer;
}

float maxDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    REQUIRE (a.getNumChannels() == b.getNumChannels());
    REQUIRE (a.getNumSamples() == b.getNumSamples());
    float worst = 0.0f;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int n = 0; n < a.getNumSamples(); ++n)
            worst = std::max (worst, std::abs (a.getSample (c, n) - b.getSample (c, n)));
    return worst;
}
} // namespace

TEST_CASE ("AudioFileIO: float WAV round-trips exactly", "[audio][fileio]")
{
    TempDirectory dir;
    const auto file = dir / "scratch.wav";
    const auto original = ramps (4800);
    AudioFileIO::write (file, original, 48000.0, WriterSpec::scratch());

    const auto loaded = gc::test::readAll (file);
    CHECK (loaded.sampleRate == 48000.0);
    CHECK (loaded.bitsPerSample == 32);
    CHECK (loaded.usesFloatingPointData);
    CHECK (maxDifference (loaded.buffer, original) == 0.0f);
}

TEST_CASE ("AudioFileIO: integer WAV uses the requested bit depth", "[audio][fileio]")
{
    TempDirectory dir;
    const auto original = ramps (1000);

    AudioFileIO::write (dir / "24.wav", original, 44100.0, { FileType::wav, SampleFormat::int24 });
    const auto pcm24 = gc::test::readAll (dir / "24.wav");
    CHECK (pcm24.bitsPerSample == 24);
    CHECK_FALSE (pcm24.usesFloatingPointData);
    CHECK (maxDifference (pcm24.buffer, original) < 2.0f / 8388608.0f);

    AudioFileIO::write (dir / "16.wav", original, 44100.0, { FileType::wav, SampleFormat::int16 });
    const auto pcm16 = gc::test::readAll (dir / "16.wav");
    CHECK (pcm16.bitsPerSample == 16);
    CHECK (maxDifference (pcm16.buffer, original) < 2.0f / 32768.0f);
}

TEST_CASE ("AudioFileIO: FLAC is written with 24 bits and float FLAC is rejected", "[audio][fileio]")
{
    TempDirectory dir;
    const auto original = ramps (3000);
    AudioFileIO::write (dir / "mix.flac", original, 44100.0, { FileType::flac, SampleFormat::int24 });
    const auto loaded = gc::test::readAll (dir / "mix.flac");
    CHECK (loaded.bitsPerSample == 24);
    CHECK (loaded.sampleRate == 44100.0);
    CHECK (maxDifference (loaded.buffer, original) < 2.0f / 8388608.0f);

    CHECK_THROWS_AS (AudioFileIO::createWriter (dir / "float.flac", { FileType::flac, SampleFormat::float32 }, 44100.0, 2),
                     std::invalid_argument);
    CHECK_FALSE ((dir / "float.flac").exists());
}

TEST_CASE ("AudioFileIO: writing replaces an existing file instead of appending", "[audio][fileio]")
{
    TempDirectory dir;
    const auto file = dir / "out.wav";
    AudioFileIO::write (file, ramps (5000), 44100.0, WriterSpec::scratch());
    AudioFileIO::write (file, ramps (100), 44100.0, WriterSpec::scratch());
    const auto loaded = gc::test::readAll (file);
    CHECK (loaded.buffer.getNumSamples() == 100);
}

TEST_CASE ("AudioFileIO: readAll returns every frame and the sample rate", "[audio][fileio]")
{
    TempDirectory dir;
    gc::test::writeTone (dir / "tone.wav", 0.5, 22050.0, 1);
    const auto data = AudioFileIO::readAll (dir / "tone.wav");
    CHECK (data.sampleRate == 22050.0);
    CHECK (data.buffer.getNumChannels() == 1);
    CHECK (data.buffer.getNumSamples() == 11025);
    CHECK (std::abs (data.buffer.getMagnitude (0, 0, 11025) - 0.5f) < 0.001f);

    CHECK_THROWS_AS (AudioFileIO::readAll (dir / "missing.wav"), std::runtime_error);
}

TEST_CASE ("AudioFileIO: readers cover MP3 and FLAC on every OS", "[audio][fileio]")
{
    for (const auto* name : { "plain.mp3", "plain.flac" })
    {
        INFO (name);
        const auto reader = AudioFileIO::openReader (gc::test::fixture (name));
        REQUIRE (reader != nullptr);
        CHECK (reader->sampleRate == 44100.0);
        CHECK (std::abs (static_cast<double> (reader->lengthInSamples) / reader->sampleRate - 2.0) < 0.1);
    }
    CHECK (AudioFileIO::openReader (gc::test::fixture ("does-not-exist.wav")) == nullptr);
}

TEST_CASE ("AudioFileIO: MP3 uses JUCE's decoder on every OS", "[audio][fileio]")
{
    const auto formats = AudioFileIO::makeFormatManager();
    const auto* mp3 = formats->findFormatForFileExtension (".mp3");
    REQUIRE (mp3 != nullptr);
    CHECK (dynamic_cast<const juce::MP3AudioFormat*> (mp3) != nullptr);
}

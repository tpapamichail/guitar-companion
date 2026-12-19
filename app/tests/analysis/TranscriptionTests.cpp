// Port of the word-grouping parts of TranscriptionTests.swift. The worker client
// parts (`readsTranscribedWordsFromWorkerWithUnicodeAndSpaces`,
// `cancelledTranscriptionDoesNotLeaveAWaitingCaller`) are in
// tests/worker/WorkerClientTests.cpp (WP3).
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/Lyrics.h"
#include "gc/analysis/Transcription.h"

#include <cmath>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE

using gc::Lyrics;
using gc::TranscribedWord;
using gc::TranscriptionError;

namespace
{
std::optional<TranscriptionError::Kind> errorKind (const std::vector<TranscribedWord>& words, double duration)
{
    try
    {
        gc::transcribedLyrics (words, duration);
    }
    catch (const TranscriptionError& error)
    {
        return error.kind();
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("Transcription: turns word times into synced phrases and instrumental gaps", "[analysis][transcription]")
{
    const std::vector<TranscribedWord> words {
        { " First", 1.255, 1.6 },
        { "line.", 1.7, 2 },
        { "Next", 2.2, 2.9 },
        { "Again", 63.5, 64 },
    };
    const Lyrics lyrics (gc::transcribedLyrics (words, 80));
    std::vector<std::string> texts;
    std::vector<std::optional<double>> starts;
    for (const auto& line : lyrics.lines())
    {
        texts.push_back (line.text);
        starts.push_back (line.start);
    }
    CHECK (texts == std::vector<std::string> { "First line.", "Next", "", "Again", "" });
    CHECK (starts == std::vector<std::optional<double>> { 1.255, 2.2, 2.9, 63.5, 64 });
    const auto gap = lyrics.index (35);
    REQUIRE (gap.has_value());
    CHECK (lyrics.lines()[*gap].text.empty());
}

TEST_CASE ("Transcription: writes millisecond LRC stamps", "[analysis][transcription]")
{
    const std::vector<TranscribedWord> words { { "Κύμα", 62.0625, 63 }, { "!", 63.1, 63.2 } };
    CHECK (gc::transcribedLyrics (words, 64) == "[01:02.063]Κύμα!");
}

TEST_CASE ("Transcription: rejects missing word times and out-of-range output", "[analysis][transcription]")
{
    const std::vector<TranscribedWord> words {
        { "   ", 1, 2 },
        { "late", 61, 63 },
        { "broken", std::numeric_limits<double>::quiet_NaN(), 3 },
    };
    CHECK (errorKind (words, 60) == TranscriptionError::Kind::noWords);
    CHECK (errorKind ({ { "inf", 1, std::numeric_limits<double>::infinity() } }, 60) == TranscriptionError::Kind::noWords);
    CHECK (errorKind ({ { "backwards", 2, 1 } }, 60) == TranscriptionError::Kind::noWords);
}

TEST_CASE ("Transcription: continuous singing produces readable lines", "[analysis][transcription]")
{
    std::vector<TranscribedWord> words;
    for (int i = 0; i < 18; ++i)
        words.push_back ({ "word", i / 4.0, (i + 1) / 4.0 });
    const Lyrics lyrics (gc::transcribedLyrics (words, 5));
    CHECK (lyrics.lines().size() > 1);
    std::size_t count = 0;
    for (const auto& line : lyrics.lines())
    {
        std::istringstream stream (line.text);
        std::string word;
        while (stream >> word)
            ++count;
    }
    CHECK (count == 18);
}

TEST_CASE ("Transcription: languages come from the worker protocol", "[analysis][transcription]")
{
    const auto& languages = gc::transcriptionLanguages();
    REQUIRE (! languages.empty());
    CHECK (languages.front() == "auto");
    CHECK (languages.size() == 15);
}

GC_END_EXACT_FLOAT_COMPARE

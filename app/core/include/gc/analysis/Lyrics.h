#pragma once

#include "gc/support/Warnings.h"

#include "gc/analysis/MusicTheory.h"

#include <juce_core/juce_core.h>

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** A lyrics file cannot be imported: unreadable, over 1 MiB, not UTF-8 or
    without any lyric line. */
class LyricsReadError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/** Plain or LRC lyrics (port of Swift `Lyrics`). A timed sheet uses
    source-audio seconds, independent of playback rate. */
class Lyrics
{
public:
    struct Word
    {
        std::string text;
        std::vector<std::string> chords;

        friend bool operator== (const Word&, const Word&) = default;
    };

    struct Line
    {
        std::optional<double> start;
        std::string text;
        std::vector<Word> words;

        friend bool operator== (const Line&, const Line&) = default;
    };

    /** Parses LRC (metadata tags, repeated time tags, `[offset:]`, enhanced
        word tags) or plain text. Mixed input keeps every line untimed. */
    explicit Lyrics (std::string_view source);

    const std::vector<Line>& lines() const { return rows; }
    bool isSynced() const { return ! rows.empty() && rows.front().start.has_value(); }

    /** The line sounding at `time` (source seconds); nullopt before the first
        line or for untimed lyrics. */
    std::optional<std::size_t> index (double time) const { return index (rows, time); }
    static std::optional<std::size_t> index (const std::vector<Line>& rows, double time);

    /** Approximate word positions within each timed line. Keeps every chord
        change, including harmony already sounding at the line boundary and
        instrumental gaps. Untimed lyrics or no chords: the lines unchanged. */
    std::vector<Line> songbook (const std::vector<ChordSegment>& chords, double duration, int transpose) const;

    /** Reads a UTF-8 lyrics file of at most 1 MiB without changing it.
        @throws LyricsReadError */
    static std::string read (const juce::File& file);

    static constexpr std::size_t maximumFileSize = 1'048'576;

private:
    std::vector<Line> rows;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE

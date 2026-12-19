#pragma once

#include "gc/support/Warnings.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** Pitch-class spelling used throughout the app (common guitar-chart spellings). */
struct PitchNames
{
    static const std::array<std::string_view, 12> names;
    /** Name of any integer pitch class (wrapped into 0…11). */
    static std::string name (int pitchClass);
};

struct MusicalKey
{
    /** 0 = C … 11 = B. Decoded documents keep the stored value unnormalised, like Swift. */
    int tonic = 0;
    bool isMinor = false;

    MusicalKey() = default;
    /** Wraps `tonic` into 0…11. */
    MusicalKey (int tonic, bool isMinor);

    std::string shortName() const;
    std::string name() const;
    MusicalKey transposed (int semitones) const;

    /** All 24 keys: C, Cm, C#, C#m, … */
    static std::vector<MusicalKey> all();

    friend bool operator== (const MusicalKey&, const MusicalKey&) = default;
};

/** A chord symbol, with an optional bass note independent of the harmony. */
class Chord
{
public:
    enum class Quality
    {
        major,
        minor,
        dominantSeventh,
        majorSeventh,
        minorSeventh,
        sus2,
        sus4
    };
    static constexpr std::array<Quality, 7> allQualities { Quality::major,        Quality::minor,
                                                           Quality::dominantSeventh, Quality::majorSeventh,
                                                           Quality::minorSeventh, Quality::sus2,
                                                           Quality::sus4 };

    /** Raw values as persisted: "", "m", "7", "maj7", "m7", "sus2", "sus4". */
    static std::string_view toString (Quality quality);
    static std::optional<Quality> parseQuality (std::string_view text);

    Chord (int root, bool isMinor);
    /** Wraps root and bass into 0…11; a bass equal to the root is dropped. */
    Chord (int root, Quality quality, std::optional<int> bass = std::nullopt);

    int root() const { return rootValue; }
    Quality quality() const { return qualityValue; }
    std::optional<int> bass() const { return bassValue; }
    bool isMinor() const;

    std::string name() const;
    Chord transposed (int semitones) const;
    /** The upper harmony, excluding any independent bass note. */
    std::vector<int> pitchClasses() const;

    /** An optional reading of the displayed chord for the given language code
        ("el" gives Greek solfège names); nullopt for every other language. */
    std::optional<std::string> secondaryName (std::string_view languageCode) const;

    /** Every root × quality (84 chords, no bass). */
    static std::vector<Chord> all();

    friend bool operator== (const Chord&, const Chord&) = default;

private:
    int rootValue;
    Quality qualityValue;
    std::optional<int> bassValue;
};

struct ChordSegment
{
    double start = 0;
    double end = 0;
    /** nullopt = no chord (silence or no clear harmony). */
    std::optional<Chord> chord;
    /** 0…1, how clearly this chord beat the alternatives. */
    double confidence = 0;

    friend bool operator== (const ChordSegment&, const ChordSegment&) = default;
};
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE

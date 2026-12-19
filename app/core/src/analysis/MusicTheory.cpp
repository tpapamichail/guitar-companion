#include "gc/analysis/MusicTheory.h"

namespace gc
{
namespace
{
    int wrapPitchClass (int value) { return ((value % 12) + 12) % 12; }

    std::vector<int> intervals (Chord::Quality quality)
    {
        switch (quality)
        {
            case Chord::Quality::major: return { 0, 4, 7 };
            case Chord::Quality::minor: return { 0, 3, 7 };
            case Chord::Quality::dominantSeventh: return { 0, 4, 7, 10 };
            case Chord::Quality::majorSeventh: return { 0, 4, 7, 11 };
            case Chord::Quality::minorSeventh: return { 0, 3, 7, 10 };
            case Chord::Quality::sus2: return { 0, 2, 7 };
            case Chord::Quality::sus4: return { 0, 5, 7 };
        }
        return {};
    }
} // namespace

const std::array<std::string_view, 12> PitchNames::names { "C", "C#", "D", "Eb", "E", "F",
                                                           "F#", "G", "Ab", "A", "Bb", "B" };

std::string PitchNames::name (int pitchClass) { return std::string (names[(std::size_t) wrapPitchClass (pitchClass)]); }

MusicalKey::MusicalKey (int tonicValue, bool minor) : tonic (wrapPitchClass (tonicValue)), isMinor (minor) {}

std::string MusicalKey::shortName() const { return PitchNames::name (tonic) + (isMinor ? "m" : ""); }
std::string MusicalKey::name() const { return PitchNames::name (tonic) + (isMinor ? " minor" : " major"); }
MusicalKey MusicalKey::transposed (int semitones) const { return { tonic + semitones, isMinor }; }

std::vector<MusicalKey> MusicalKey::all()
{
    std::vector<MusicalKey> keys;
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        keys.emplace_back (tonic, false);
        keys.emplace_back (tonic, true);
    }
    return keys;
}

std::string_view Chord::toString (Quality quality)
{
    switch (quality)
    {
        case Quality::major: return "";
        case Quality::minor: return "m";
        case Quality::dominantSeventh: return "7";
        case Quality::majorSeventh: return "maj7";
        case Quality::minorSeventh: return "m7";
        case Quality::sus2: return "sus2";
        case Quality::sus4: return "sus4";
    }
    return "";
}

std::optional<Chord::Quality> Chord::parseQuality (std::string_view text)
{
    for (auto quality : allQualities)
        if (toString (quality) == text)
            return quality;
    return std::nullopt;
}

Chord::Chord (int root, bool minor) : Chord (root, minor ? Quality::minor : Quality::major) {}

Chord::Chord (int root, Quality quality, std::optional<int> bass)
    : rootValue (wrapPitchClass (root)), qualityValue (quality)
{
    if (bass && wrapPitchClass (*bass) != rootValue)
        bassValue = wrapPitchClass (*bass);
}

bool Chord::isMinor() const { return qualityValue == Quality::minor || qualityValue == Quality::minorSeventh; }

std::string Chord::name() const
{
    return PitchNames::name (rootValue) + std::string (toString (qualityValue))
         + (bassValue ? "/" + PitchNames::name (*bassValue) : std::string());
}

Chord Chord::transposed (int semitones) const
{
    return { rootValue + semitones, qualityValue,
             bassValue ? std::optional<int> (*bassValue + semitones) : std::nullopt };
}

std::vector<int> Chord::pitchClasses() const
{
    auto result = intervals (qualityValue);
    for (auto& interval : result)
        interval = (rootValue + interval) % 12;
    return result;
}

std::optional<std::string> Chord::secondaryName (std::string_view languageCode) const
{
    if (languageCode != "el")
        return std::nullopt;
    static const std::array<std::string_view, 12> notes { "ντο", "ντο♯", "ρε",  "μι♭", "μι",  "φα",
                                                          "φα♯", "σολ",  "λα♭", "λα",  "σι♭", "σι" };
    std::string suffix;
    switch (qualityValue)
    {
        case Quality::major: break;
        case Quality::minor: suffix = " μινόρε"; break;
        case Quality::minorSeventh: suffix = " μινόρε 7"; break;
        case Quality::dominantSeventh:
        case Quality::majorSeventh:
        case Quality::sus2:
        case Quality::sus4: suffix = " " + std::string (toString (qualityValue)); break;
    }
    return std::string (notes[(std::size_t) rootValue]) + suffix
         + (bassValue ? "/" + std::string (notes[(std::size_t) *bassValue]) : std::string());
}

std::vector<Chord> Chord::all()
{
    std::vector<Chord> chords;
    for (int root = 0; root < 12; ++root)
        for (auto quality : allQualities)
            chords.emplace_back (root, quality);
    return chords;
}
} // namespace gc

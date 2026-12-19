// Port of MusicTheoryTests (AnalysisTests.swift), the chord-symbol parts of
// ExtendedChordTests and the Greek chord names of AppLanguageTests.
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/MusicTheory.h"

using gc::Chord;
using gc::MusicalKey;
using Q = gc::Chord::Quality;

TEST_CASE ("MusicTheory: names use common spellings", "[analysis][musictheory]")
{
    CHECK (MusicalKey (0, false).name() == "C major");
    CHECK (MusicalKey (9, true).shortName() == "Am");
    CHECK (MusicalKey (10, false).shortName() == "Bb");
    CHECK (Chord (6, true).name() == "F#m");
    CHECK (Chord (3, false).name() == "Eb");
}

TEST_CASE ("MusicTheory: transposing chords and keys wraps around the octave", "[analysis][musictheory]")
{
    CHECK (Chord (11, false).transposed (2) == Chord (1, false));
    CHECK (MusicalKey (2, true).transposed (-3) == MusicalKey (11, true));
}

TEST_CASE ("MusicTheory: pitch names wrap negative and large pitch classes", "[analysis][musictheory]")
{
    CHECK (gc::PitchNames::name (-1) == "B");
    CHECK (gc::PitchNames::name (25) == "C#");
    CHECK (MusicalKey (-3, false).tonic == 9);
    CHECK (MusicalKey::all().size() == 24);
    CHECK (MusicalKey::all()[1] == MusicalKey (0, true));
}

TEST_CASE ("ExtendedChord: slash chords, qualities and the chord list", "[analysis][musictheory]")
{
    const Chord chord (0, Q::majorSeventh, 4);
    CHECK (chord.name() == "Cmaj7/E");
    CHECK (chord.pitchClasses() == std::vector<int> { 0, 4, 7, 11 });
    CHECK (chord.transposed (-2).name() == "Bbmaj7/D");
    CHECK (Chord (0, Q::minorSeventh, 12).name() == "Cm7");
    CHECK_FALSE (Chord (0, Q::minorSeventh, 12).bass().has_value());
    CHECK (Chord::all().size() == 84);
    CHECK (Chord (9, true).name() == "Am");
    CHECK (Chord (9, Q::minorSeventh).isMinor());
    CHECK_FALSE (Chord (9, Q::dominantSeventh).isMinor());
}

TEST_CASE ("ExtendedChord: quality raw values", "[analysis][musictheory]")
{
    const std::vector<std::string> raw { "", "m", "7", "maj7", "m7", "sus2", "sus4" };
    for (std::size_t i = 0; i < Chord::allQualities.size(); ++i)
    {
        CHECK (Chord::toString (Chord::allQualities[i]) == raw[i]);
        CHECK (Chord::parseQuality (raw[i]) == Chord::allQualities[i]);
    }
    CHECK_FALSE (Chord::parseQuality ("dim").has_value());
}

TEST_CASE ("AppLanguage: only Greek adds solfège and keeps the original symbol", "[analysis][musictheory]")
{
    const std::vector<std::string> notes { "ντο", "ντο♯", "ρε", "μι♭", "μι", "φα", "φα♯", "σολ", "λα♭", "λα", "σι♭", "σι" };
    for (int root = 0; root < 12; ++root)
    {
        const Chord chord (root, Q::major);
        CHECK (chord.secondaryName ("el") == notes[(std::size_t) root]);
        CHECK_FALSE (chord.secondaryName ("en").has_value());
        CHECK_FALSE (chord.secondaryName ("fr").has_value());
        CHECK (chord.name() == gc::PitchNames::names[(std::size_t) root]);
    }
}

TEST_CASE ("AppLanguage: Greek names follow quality and transposed bass", "[analysis][musictheory]")
{
    const auto chord = Chord (7, Q::majorSeventh, 11).transposed (2);
    CHECK (chord.name() == "Amaj7/C#");
    CHECK (chord.secondaryName ("el") == "λα maj7/ντο♯");
    CHECK (Chord (9, Q::minor).secondaryName ("el") == "λα μινόρε");
    CHECK (Chord (2, Q::minorSeventh).secondaryName ("el") == "ρε μινόρε 7");
    CHECK (Chord (7, Q::dominantSeventh).secondaryName ("el") == "σολ 7");
    CHECK (Chord (2, Q::sus2).secondaryName ("el") == "ρε sus2");
    CHECK (Chord (10, Q::sus4).secondaryName ("el") == "σι♭ sus4");
}

#include "gc/persist/SongCodec.h"

TEST_CASE ("ExtendedChord: legacy triads decode and new qualities round-trip", "[analysis][musictheory][persist]")
{
    const auto legacy = nlohmann::json::parse (R"({"root":9,"isMinor":true})");
    CHECK (gc::persist::decodeChord (legacy).name() == "Am");
    const Chord chord (0, Q::majorSeventh, 4);
    CHECK (gc::persist::decodeChord (nlohmann::json::parse (gc::persist::encodeChord (chord).dump())) == chord);
}

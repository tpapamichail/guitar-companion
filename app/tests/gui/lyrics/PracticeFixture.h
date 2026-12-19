// A loaded song with stems, a stored analysis (chords incl. a seventh and a
// slash chord), LRC lyrics and practice sessions: the realistic state the
// WP16 views show. Shared by the lyrics, chord guide and statistics tests.
#pragma once

#include "app/AppControllerTestSupport.h"
#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/support/Localization.h"

namespace gc::test
{
/** Sets the shared UI language for one test and restores it. */
struct LanguageScope
{
    explicit LanguageScope (const juce::String& code)
    {
        if (! Localization::shared().hasTranslations ("el"))
            gui::loadBundledTranslations (Localization::shared());
        Localization::shared().setLanguage (code);
    }
    ~LanguageScope() { Localization::shared().setLanguage (previous); }
    juce::String previous = Localization::shared().language();
};

inline const char* fixtureLyrics()
{
    return "[ti:Funk Practice]\n"
           "[00:01.00]Down by the river where the lights go low\n"
           "[00:04.00]Every little rhythm has a place to go\n"
           "[00:07.50]\n"
           "[00:08.00]Turn it up and let the guitar sing\n"
           "[00:11.00]Hold the groove, feel the swing\n"
           "[00:14.00]One more time before the night is through\n"
           "[00:17.00]Every chord is coming back to you\n"
           "[00:20.00]La la la\n";
}

/** C · F · G7 · Am · C/E · G, two seconds each, repeated over the song. */
inline std::vector<ChordSegment> fixtureChords (double duration)
{
    const std::vector<Chord> cycle { Chord (0, Chord::Quality::major), Chord (5, Chord::Quality::major),
                                     Chord (7, Chord::Quality::dominantSeventh), Chord (9, Chord::Quality::minor),
                                     Chord (0, Chord::Quality::major, 4), Chord (7, Chord::Quality::major) };
    std::vector<ChordSegment> chords;
    std::size_t i = 0;
    for (double t = 0; t < duration; t += 2, ++i)
        chords.push_back ({ t, std::min (duration, t + 2), cycle[i % cycle.size()], i % 5 == 3 ? 0.2 : 0.9 });
    return chords;
}

struct PracticeFixture : AppFixture
{
    Song song;

    explicit PracticeFixture (bool withLyrics = true, double seconds = 24)
    {
        song = addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Funk Practice", seconds);
        song.artist = "Test Band";
        SongAnalysis analysis;
        analysis.stemsFolder = song.stemsFolder().value();
        analysis.detectedBPM = 120;
        analysis.bpmConfidence = 0.9;
        analysis.detectedFirstBeat = 0;
        analysis.detectedKey = MusicalKey (0, false);
        analysis.keyConfidence = 0.8;
        analysis.chords = fixtureChords (seconds);
        song.analysis = analysis;
        if (withLyrics)
            song.lyrics = fixtureLyrics();
        app().save (song);
        executor.drain();
        app().selectSong (song.id);
        app().loadPlayer (*app().song (song.id));
        executor.drain();
    }

    /** Practice sessions over the last days (today included). */
    void recordSessions()
    {
        const auto now = Date::now();
        auto& store = app().manager().store();
        store.record (PracticeSession::make (song.id, now.adding (-600), 25 * 60));
        store.record (PracticeSession::make (song.id, now.adding (-86400), 12 * 60));
        store.record (PracticeSession::make (song.id, now.adding (-3 * 86400), 40 * 60));
        store.record (PracticeSession::make (std::nullopt, now.adding (-2 * 86400), 8 * 60));
    }
};
} // namespace gc::test

// Headless snapshots of the WP16 views with realistic data (light + dark,
// English + Greek): chord guide, lyrics, songbook (+ focus), the lyrics
// editor, the statistics and a sheet of fret diagrams. Set GC_SNAPSHOT_DIR to
// keep the PNGs for inspection.
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/Theme.h"
#include "gc/gui/library/Statistics.h"
#include "gc/gui/lyrics/LyricsEditor.h"
#include "gc/gui/lyrics/PracticeDisplay.h"
#include "gc/gui/practice/FretDiagram.h"
#include "gui/lyrics/PracticeFixture.h"

using namespace gc;
using namespace gc::gui;
using namespace gc::test;

namespace
{
/** The practice pane's rounded panel around a view (PracticeView background). */
class Card final : public juce::Component
{
public:
    explicit Card (juce::Component& c) : content (c) { addAndMakeVisible (content); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (Theme::colour (*this, windowBackgroundColourId));
        g.setColour (Theme::colour (*this, panelBackgroundColourId));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (8), Theme::corner);
    }
    void resized() override { content.setBounds (getLocalBounds().reduced (24)); }

private:
    juce::Component& content;
};

juce::File outputDirectory (const TempDir& temp)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {});
    return dir.isNotEmpty() ? juce::File (dir) : temp.file();
}

void snapshot (juce::Component& component, ThemeController& theme, const juce::File& dir, const juce::String& name)
{
    const auto files = writeThemedSnapshots (component, theme, dir, name);
    REQUIRE (files.size() == 2);
    for (const auto& file : files)
    {
        const auto image = juce::ImageFileFormat::loadFrom (file);
        REQUIRE (image.isValid());
        CHECK (image.getWidth() == component.getWidth() * 2);
    }
}

void showDisplay (Card& card, PracticeDisplay& display, int width)
{
    card.setSize (width, display.preferredHeight (width - 48) + 48);
}
} // namespace

TEST_CASE ("WP16 snapshots: chord guide, lyrics and songbook", "[gui][snapshot][lyrics]")
{
    TempDir temp;
    const auto dir = outputDirectory (temp);
    ThemeController theme ([] { return false; });
    for (const juce::String language : { "en", "el" })
    {
        ScopedLanguage scope (language);
        PracticeFixture f;
        PracticeDisplay display (f.app());
        display.presentEditor = [] (bool) {};
        Card card (display);

        f.app().seek (5.2);
        showDisplay (card, display, 900);
        display.chordGuide()->refresh();
        snapshot (card, theme, dir, "chord-guide-" + language);

        showDisplay (card, display, 420);
        snapshot (card, theme, dir, "chord-guide-narrow-" + language);

        f.app().setFocusMode (true);
        showDisplay (card, display, 1250);
        display.chordGuide()->refresh();
        snapshot (card, theme, dir, "chord-guide-focus-" + language);
        f.app().setFocusMode (false);

        f.app().seek (9);
        f.app().setPracticeDisplay (app::PracticeDisplay::lyrics);
        showDisplay (card, display, 900);
        display.lyricsReader()->refresh();
        snapshot (card, theme, dir, "lyrics-" + language);

        f.app().setPracticeDisplay (app::PracticeDisplay::songbook);
        f.app().setPitch (2);
        showDisplay (card, display, 900);
        display.lyricsReader()->refresh();
        snapshot (card, theme, dir, "songbook-" + language);

        f.app().setFocusMode (true);
        f.app().seek (15);
        showDisplay (card, display, 1250);
        display.lyricsReader()->refresh();
        snapshot (card, theme, dir, "songbook-focus-" + language);
    }
}

TEST_CASE ("WP16 snapshots: lyrics prompt and editor", "[gui][snapshot][lyrics]")
{
    TempDir temp;
    const auto dir = outputDirectory (temp);
    ThemeController theme ([] { return false; });
    for (const juce::String language : { "en", "el" })
    {
        ScopedLanguage scope (language);
        PracticeFixture f (false);
        PracticeDisplay display (f.app());
        display.presentEditor = [] (bool) {};
        Card card (display);
        f.app().setPracticeDisplay (app::PracticeDisplay::lyrics);
        showDisplay (card, display, 900);
        snapshot (card, theme, dir, "lyrics-empty-" + language);

        // Search results and the transcription panel (empty draft, vocals, capable worker).
        AppFixture g ([] (app::AppController::Options& o) {
            o.lyricsTransport = [] (const LyricsRequest&) {
                return LyricsResponse { 200, {}, R"json([
                    {"id":1,"trackName":"Funk Practice","artistName":"Test Band","duration":24,"plainLyrics":"x","syncedLyrics":"[00:01.00]Down by the river","instrumental":false},
                    {"id":2,"trackName":"Funk Practice (Live)","artistName":"Test Band","duration":250,"plainLyrics":"Down by the river","syncedLyrics":null,"instrumental":false}])json" };
            };
        });
        auto song = g.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Funk Practice", 24);
        song.artist = "Test Band";
        g.app().save (song);
        LyricsEditor editor (g.app(), *g.app().song (song.id));
        editor.onClose = [] {};
        editor.search();
        g.executor.drain();
        snapshot (editor, theme, dir, "lyrics-editor-" + language);

        editor.chooseResult (0);
        snapshot (editor, theme, dir, "lyrics-editor-draft-" + language);
    }
}

TEST_CASE ("WP16 snapshots: practice statistics", "[gui][snapshot][statistics]")
{
    TempDir temp;
    const auto dir = outputDirectory (temp);
    ThemeController theme ([] { return false; });
    for (const juce::String language : { "en", "el" })
    {
        ScopedLanguage scope (language);
        PracticeFixture f;
        f.recordSessions();
        const auto other = f.addSong ("Blues in A (slow practice version with a long title)");
        f.app().manager().store().record (PracticeSession::make (other.id, Date::now().adding (-4 * 86400), 18 * 60));
        StatisticsView view (f.app());
        view.setSize (900, 760);
        view.refresh();
        snapshot (view, theme, dir, "6-statistics-" + language);

        StatisticsView empty (f.app(), [] { return PracticeStats ({}, Date::now()); });
        empty.setSize (900, 640);
        empty.refresh();
        snapshot (empty, theme, dir, "6-statistics-empty-" + language);
    }
}

TEST_CASE ("WP16 snapshots: fret diagrams for open, barre, seventh and slash chords", "[gui][snapshot][chordguide]")
{
    TempDir temp;
    const auto dir = outputDirectory (temp);
    ThemeController theme ([] { return false; });
    using Q = Chord::Quality;
    const std::vector<Chord> chords { Chord (0, Q::major),          Chord (5, Q::major),  Chord (7, Q::dominantSeventh),
                                      Chord (9, Q::minor),          Chord (0, Q::major, 4), Chord (11, Q::minor),
                                      Chord (2, Q::sus4),           Chord (3, Q::majorSeventh), Chord (6, Q::minorSeventh),
                                      Chord (9, Q::major, 1) };
    struct Sheet final : juce::Component
    {
        std::vector<std::unique_ptr<FretDiagram>> diagrams;
        juce::StringArray names;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (Theme::colour (*this, panelBackgroundColourId));
            g.setColour (Theme::colour (*this, primaryTextColourId));
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            for (std::size_t i = 0; i < diagrams.size(); ++i)
                g.drawText (names[(int) i], diagrams[i]->getBounds().translated (0, -22).withHeight (20),
                            juce::Justification::centred, false);
        }
    } sheet;
    for (std::size_t i = 0; i < chords.size(); ++i)
    {
        auto diagram = std::make_unique<FretDiagram>();
        diagram->setShape (guitarShape (chords[i]));
        diagram->setBounds (16 + (int) (i % 5) * 170, 34 + (int) (i / 5) * 182, 152, 142);
        sheet.addAndMakeVisible (*diagram);
        sheet.diagrams.push_back (std::move (diagram));
        sheet.names.add (juce::String (chords[i].name()));
    }
    sheet.setSize (16 + 5 * 170, 34 + 2 * 182);
    snapshot (sheet, theme, dir, "fret-diagrams");
}

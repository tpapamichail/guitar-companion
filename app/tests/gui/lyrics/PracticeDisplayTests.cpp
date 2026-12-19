// PracticeDisplay: the diagrams / lyrics / songbook switch, the lyrics prompt
// and the editor presentation (LyricsView.swift `PracticeDisplayView`).
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/lyrics/LyricsEditor.h"
#include "gc/gui/lyrics/PracticeDisplay.h"
#include "gui/lyrics/PracticeFixture.h"

using namespace gc;
using namespace gc::gui;
using namespace gc::test;
using Display = gc::app::PracticeDisplay;

TEST_CASE ("Practice display switches between the chord guide, lyrics and songbook", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    PracticeDisplay display (f.app());
    display.presentEditor = [] (bool) {};
    display.setSize (900, display.preferredHeight (900));

    CHECK (display.segment (Display::diagrams).getToggleState());
    CHECK (display.segment (Display::diagrams).getButtonText() == "Chord diagrams");
    CHECK (display.segment (Display::songbook).getButtonText() == "Lyrics + Chords");
    // Picker(.segmented): the 20 pt bezel of a regular NSSegmentedControl.
    CHECK (display.segment (Display::diagrams).getHeight() == 20);
    REQUIRE (display.chordGuide() != nullptr);
    CHECK (display.lyricsReader() == nullptr);
    CHECK_FALSE (display.editButton().isVisible());

    display.segment (Display::lyrics).onClick();
    CHECK (f.app().practiceDisplay() == Display::lyrics);
    CHECK (display.segment (Display::lyrics).getToggleState());
    CHECK (display.chordGuide() == nullptr);
    REQUIRE (display.lyricsReader() != nullptr);
    CHECK_FALSE (display.lyricsReader()->isCombined());
    CHECK (display.editButton().isVisible());
    CHECK_FALSE (display.addLyricsButton().isVisible());

    f.app().setPracticeDisplay (Display::songbook);
    REQUIRE (display.lyricsReader() != nullptr);
    CHECK (display.lyricsReader()->isCombined());
    bool chordsAboveWords = false;
    for (const auto& row : display.lyricsReader()->rows())
        for (const auto& word : row.words)
            chordsAboveWords = chordsAboveWords || ! word.chords.empty();
    CHECK (chordsAboveWords);
}

TEST_CASE ("The reader is rebuilt only when what it shows changes", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    PracticeDisplay display (f.app());
    display.presentEditor = [] (bool) {};
    f.app().setPracticeDisplay (Display::songbook);
    auto* reader = display.lyricsReader();
    REQUIRE (reader != nullptr);
    reader->setFollow (false);

    f.app().seek (5); // unrelated change
    CHECK (display.lyricsReader() == reader);

    f.app().setPitch (2); // songbook chords are transposed
    REQUIRE (display.lyricsReader() != nullptr);
    CHECK (display.lyricsReader()->follows()); // a fresh reader
}

TEST_CASE ("Without lyrics the display offers to add them and opens the editor", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f (false);
    std::vector<bool> presented;
    PracticeDisplay display (f.app());
    display.presentEditor = [&] (bool show) { presented.push_back (show); };
    display.setSize (900, display.preferredHeight (900));

    f.app().setPracticeDisplay (Display::lyrics);
    CHECK (display.lyricsReader() == nullptr);
    CHECK (display.addLyricsButton().isVisible());
    CHECK (display.addLyricsButton().getButtonText() == juce::String::fromUTF8 ("Add Lyrics…"));
    CHECK_FALSE (display.editButton().isVisible());

    display.addLyricsButton().onClick();
    CHECK (f.app().editingLyrics());
    CHECK (presented == std::vector<bool> { true });

    f.app().setEditingLyrics (false);
    CHECK (presented == std::vector<bool> { true, false });
}

TEST_CASE ("Saving lyrics in the editor window shows them in the reader", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f (false);
    PracticeDisplay display (f.app());
    display.setSize (900, display.preferredHeight (900));
    f.app().setPracticeDisplay (Display::lyrics);
    f.app().setEditingLyrics (true);
    REQUIRE (display.editorWindow() != nullptr);
    auto& editor = display.editorWindow()->editor();
    editor.setDraft ("[00:01.00]Saved from the editor");
    editor.save();
    CHECK (display.editorWindow() == nullptr);
    REQUIRE (display.lyricsReader() != nullptr);
    CHECK (display.lyricsReader()->rows().front().text == "Saved from the editor");
}

TEST_CASE ("Focus mode makes the lyrics area taller", "[gui][lyrics][focus]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    PracticeDisplay display (f.app());
    display.presentEditor = [] (bool) {};
    f.app().setPracticeDisplay (Display::lyrics);
    const auto normal = display.preferredHeight (900);
    f.app().setFocusMode (true);
    CHECK (display.preferredHeight (900) == normal + 150);
}

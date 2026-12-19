// LyricsReader: highlight, click-to-seek, auto-scroll and the header
// (LyricsView.swift `LyricsReader`).
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/lyrics/LyricsReader.h"
#include "gui/lyrics/PracticeFixture.h"

using namespace gc;
using namespace gc::gui;
using namespace gc::test;

TEST_CASE ("Lyrics reader highlights the sounding line", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const Lyrics lyrics (fixtureLyrics());
    LyricsReader reader (f.app(), lyrics.lines(), lyrics.isSynced(), false);
    reader.setSize (700, reader.preferredHeight());

    reader.refresh();
    CHECK_FALSE (reader.activeRow().has_value()); // before the first line

    f.app().seek (9);
    reader.refresh();
    REQUIRE (reader.activeRow().has_value());
    CHECK (reader.rows()[*reader.activeRow()].text == "Turn it up and let the guitar sing");
}

TEST_CASE ("Clicking a timed line seeks there and clears a loop that does not contain it", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const Lyrics lyrics (fixtureLyrics());
    LyricsReader reader (f.app(), lyrics.lines(), true, false);
    reader.setSize (700, reader.preferredHeight());

    f.app().setLoop (loop (10, 16));
    reader.activate (4); // 11 s: inside the loop
    CHECK (f.app().currentTime() == 11);
    CHECK (f.app().loop().has_value());

    reader.activate (1); // 4 s: outside
    CHECK (f.app().currentTime() == 4);
    CHECK_FALSE (f.app().loop().has_value());

    // Click on the row's bounds hits the same row.
    for (std::size_t row = 0; row < reader.rows().size(); ++row)
        CHECK (reader.rowAt (reader.rowBounds (row).getCentre()) == row);
}

TEST_CASE ("Untimed lines and lines past the end cannot be clicked", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f (true, 12);
    const Lyrics lyrics (fixtureLyrics());
    LyricsReader timed (f.app(), lyrics.lines(), true, false);
    CHECK (timed.canActivate (0));
    CHECK_FALSE (timed.canActivate (6)); // 17 s, the song is 12 s long
    timed.activate (6);
    CHECK (f.app().currentTime() == 0);

    const Lyrics plain ("First line\nSecond line");
    LyricsReader reader (f.app(), plain.lines(), false, false);
    CHECK_FALSE (reader.canActivate (0));
    CHECK (reader.hint() == juce::String::fromUTF8 ("Plain text · Add LRC timestamps to sync lines."));
    CHECK_FALSE (reader.followToggle().isVisible());
}

TEST_CASE ("The reader's hint and auto-scroll toggle depend on sync and songbook mode", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const Lyrics lyrics (fixtureLyrics());
    LyricsReader reader (f.app(), lyrics.lines(), true, false);
    CHECK (reader.hint() == "Click a line to jump to it.");
    CHECK (reader.followToggle().isVisible());
    CHECK (reader.follows());
    CHECK (reader.followToggle().getButtonText() == "Auto-scroll");
    // LyricsView: Toggle(...).toggleStyle(.switch).controlSize(.small)
    CHECK (reader.followToggle().getProperties()[Theme::styleProperty].toString() == Theme::switchStyle);
    reader.setSize (600, reader.preferredHeight());
    CHECK (reader.followToggle().getHeight() == 18);

    const auto rows = lyrics.songbook (f.app().analysis()->chords, f.app().engine().duration(), 0);
    LyricsReader songbook (f.app(), rows, true, true);
    CHECK (songbook.hint() == "Approximate chord positions");
}

TEST_CASE ("Auto-scroll keeps the active line in view, and stops when switched off", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    std::string text;
    for (int i = 0; i < 22; ++i)
        text += "[00:" + juce::String (i).paddedLeft ('0', 2).toStdString() + ".00]Line number " + std::to_string (i) + "\n";
    const Lyrics lyrics (text);
    LyricsReader reader (f.app(), lyrics.lines(), true, false);
    reader.setSize (600, reader.preferredHeight());
    CHECK (reader.preferredHeight() == 230 + 30);

    f.app().seek (20.5);
    reader.refresh();
    REQUIRE (reader.activeRow() == std::size_t (20));
    auto& viewport = reader.viewport();
    const auto visible = viewport.getViewArea();
    CHECK (viewport.getViewPositionY() > 0);
    CHECK (visible.contains (reader.rowBounds (20).getCentre()));

    reader.setFollow (false);
    f.app().seek (0.5);
    reader.refresh();
    CHECK (reader.activeRow() == std::size_t (0));
    CHECK (viewport.getViewArea() == visible); // not followed

    reader.setFollow (true); // switching back on scrolls to the line
    CHECK (viewport.getViewPositionY() == 0);

    f.app().setFocusMode (true);
    CHECK (reader.preferredHeight() == 380 + 30);
}

TEST_CASE ("Songbook rows place the chords above their words", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const Lyrics lyrics (fixtureLyrics());
    const auto rows = lyrics.songbook (f.app().analysis()->chords, f.app().engine().duration(), 0);
    LyricsReader reader (f.app(), rows, true, true);
    reader.setSize (260, reader.preferredHeight());
    bool anyWords = false;
    for (const auto& row : reader.rows())
        anyWords = anyWords || ! row.words.empty();
    CHECK (anyWords);
    // A narrow pane wraps the words, so the longest row grows taller.
    std::size_t longest = 0;
    for (std::size_t i = 0; i < reader.rows().size(); ++i)
        if (reader.rows()[i].words.size() > reader.rows()[longest].words.size())
            longest = i;
    const auto narrow = reader.rowBounds (longest);
    reader.setSize (1200, reader.preferredHeight());
    CHECK (reader.rowBounds (longest).getHeight() < narrow.getHeight());
}

TEST_CASE ("Lyric rows use point sizes like LyricsView (23 pt lines, 17 pt songbook)", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const Lyrics lyrics ("[00:01.00]One line");
    LyricsReader reader (f.app(), lyrics.lines(), true, false);
    reader.setSize (600, reader.preferredHeight());
    // .font(.system(size: 23, weight: .bold)) with .padding(.vertical, 7)
    const auto line = gui::Typography::font (23.0f, gui::FontWeight::bold).getHeight();
    CHECK (reader.rowBounds (0).getHeight() >= juce::roundToInt (line) + 14 - 1);
}

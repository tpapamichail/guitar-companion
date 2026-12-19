// Focus mode: the shared sizes and the header toggle (SongDetailView.swift,
// RootView.swift and the focusMode-dependent sizes of the practice views).
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/focus/FocusMode.h"
#include "gui/lyrics/PracticeFixture.h"

using namespace gc;
using namespace gc::gui;
using namespace gc::test;

TEST_CASE ("Focus metrics grow the practice views like the Swift app", "[gui][focus]")
{
    const auto normal = FocusMetrics::forMode (false);
    CHECK (normal.detailMaxWidth == 930);
    CHECK (normal.waveformHeight == 116);
    CHECK (normal.chordLaneHeight == 28);
    CHECK (normal.quickMixHeight == 34);
    CHECK (normal.lyricsHeight == 230);
    CHECK (normal.lyricsFontSize == 23);
    CHECK (normal.songbookFontSize == 17);

    const auto focus = FocusMetrics::forMode (true);
    CHECK (focus.detailMaxWidth == 1250);
    CHECK (focus.waveformHeight == 170);
    CHECK (focus.chordLaneHeight == 36);
    CHECK (focus.quickMixHeight == 42);
    CHECK (focus.lyricsHeight == 380);
    CHECK (focus.lyricsFontSize == 32);
    CHECK (focus.songbookFontSize == 23);
}

TEST_CASE ("The focus toggle is offered for the loaded song and while focus mode is on", "[gui][focus]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const auto other = f.addSong ("Other");
    CHECK (showsFocusToggle (f.app(), f.song.id));
    CHECK_FALSE (showsFocusToggle (f.app(), other.id));
    f.app().setFocusMode (true);
    CHECK (showsFocusToggle (f.app(), other.id));
}

TEST_CASE ("The focus button toggles focus mode and relabels", "[gui][focus]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    const auto other = f.addSong ("Other");
    FocusModeButton button (f.app(), f.song.id);
    FocusModeButton hidden (f.app(), other.id);
    CHECK (button.isVisible());
    CHECK_FALSE (hidden.isVisible());
    CHECK (button.getButtonText() == "Focus Mode");
    // This platform's shortcut: ⇧⌘F on macOS, Ctrl+Shift+F elsewhere.
    const auto shortcut = juce::KeyPress ('F', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)
                              .getTextDescriptionWithIcons();
    CHECK (button.getTooltip() == "Toggle focus (" + shortcut + ")");

    button.clicked();
    CHECK (f.app().focusMode());
    CHECK (button.getButtonText() == "Show Library");
    CHECK (hidden.isVisible()); // focus mode is on

    {
        ScopedLanguage greek ("el");
        CHECK (button.getButtonText() == juce::String::fromUTF8 ("Εμφάνιση βιβλιοθήκης"));
    }
    button.clicked();
    CHECK_FALSE (f.app().focusMode());
    CHECK (button.getButtonText() == "Focus Mode");
    CHECK (button.preferredWidth() > 60);
}

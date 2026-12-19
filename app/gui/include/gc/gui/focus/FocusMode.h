#pragma once

#include "gc/app/AppController.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Sizes that grow in focus mode (the `model.focusMode ? a : b` values spread
    over the Swift views), so every view uses the same numbers. */
struct FocusMetrics
{
    /** Song detail content (SongDetailView `maxWidth`). */
    int detailMaxWidth = 930;
    /** PracticeView waveform and chord lane. */
    int waveformHeight = 116;
    int chordLaneHeight = 28;
    /** QuickMixBar button height. */
    int quickMixHeight = 34;
    /** LyricsReader scroll area. */
    int lyricsHeight = 230;
    /** LyricsReader row font: lyrics only and lyrics + chords. */
    float lyricsFontSize = 23;
    float songbookFontSize = 17;

    static FocusMetrics forMode (bool focusMode);
    static FocusMetrics of (const app::AppController& controller) { return forMode (controller.focusMode()); }
};

/** Focus mode hides the library columns (the shell's job: RootView shows only
    the detail). The toggle is offered for the loaded song, and always while
    focus mode is on (SongDetailView header). */
bool showsFocusToggle (const app::AppController& controller, const Uuid& songID);

/** The "Focus Mode" / "Show Library" button of the song detail header.
    Hidden unless `showsFocusToggle`; clicking toggles the controller's focus mode. */
class FocusModeButton final : public juce::TextButton,
                              private app::AppController::Listener,
                              private gc::Localization::Listener
{
public:
    FocusModeButton (app::AppController& controller, Uuid songID);
    ~FocusModeButton() override;

    void clicked() override;
    /** Width that fits the icon and the current label. */
    int preferredWidth() const;
    /** Bordered, with "arrow.up.left.and.arrow.down.right" (or "sidebar.left"
        in focus mode) before the label, like the SwiftUI Label. */
    void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

private:
    void appControllerChanged() override;
    void languageChanged() override;
    void update();

    app::AppController& controller;
    Uuid songID;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FocusModeButton)
};
} // namespace gc::gui

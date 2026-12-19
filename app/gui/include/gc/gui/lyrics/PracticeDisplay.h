#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/lyrics/LyricsReader.h"
#include "gc/gui/practice/ChordGuide.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace gc::gui
{
class LyricsEditorWindow;

/** The top of the practice pane (LyricsView.swift `PracticeDisplayView`):
    Chord diagrams / Lyrics / Lyrics + Chords, an edit button when the song has
    lyrics, then the chord guide, the lyrics reader or the "Add Lyrics…" prompt.
    Shows the loaded song. Opens the lyrics editor while the controller's
    `editingLyrics()` is on. */
class PracticeDisplay final : public juce::Component,
                              private app::AppController::Listener,
                              private gc::Localization::Listener
{
public:
    explicit PracticeDisplay (app::AppController& controller);
    ~PracticeDisplay() override;

    /** Shows (true) or closes (false) the lyrics editor. Default: a LyricsEditorWindow. */
    std::function<void (bool show)> presentEditor;

    /** Height the display needs at `width` (for the practice pane's layout). */
    int preferredHeight (int width) const;
    /** Called when `preferredHeight` may have changed (content switched). */
    std::function<void()> onPreferredHeightChanged;

    // Parts, for tests and the debug walkthrough.
    juce::TextButton& segment (app::PracticeDisplay display);
    juce::Button& editButton() { return edit; }
    juce::TextButton& addLyricsButton() { return addLyrics; }
    ChordGuideView* chordGuide() { return guide.get(); }
    LyricsReader* lyricsReader() { return reader.get(); }
    LyricsEditorWindow* editorWindow() { return window.get(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void appControllerChanged() override;
    void languageChanged() override;
    void relabel();
    void update();
    void showEditor (bool show);
    std::optional<Song> song() const;

    app::AppController& controller;
    std::array<juce::TextButton, 3> segments;
    juce::DrawableButton edit { "edit", juce::DrawableButton::ImageFitted };
    juce::Label emptyText;
    juce::TextButton addLyrics;
    std::unique_ptr<ChordGuideView> guide;
    std::unique_ptr<LyricsReader> reader;
    std::unique_ptr<LyricsEditorWindow> window;
    /** What the reader was built from, to rebuild it only when needed. */
    struct ReaderKey
    {
        std::string lyrics;
        app::PracticeDisplay display = app::PracticeDisplay::lyrics;
        int transpose = 0;
        std::vector<ChordSegment> chords;
        /** Song length in milliseconds (exact comparison). */
        long long durationMs = 0;
        bool operator== (const ReaderKey&) const = default;
    };
    std::optional<ReaderKey> readerKey;
    bool hasLyrics = false;
    bool editorPresented = false;
    int lastPreferredHeight = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PracticeDisplay)
};
} // namespace gc::gui

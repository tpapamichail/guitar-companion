#pragma once

#include "gc/analysis/Lyrics.h"
#include "gc/app/AppController.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace gc::gui
{
/** Scrolling lyrics (LyricsView.swift `LyricsReader`): the sounding line is
    highlighted and kept centred while "Auto-scroll" is on; clicking a timed
    line seeks there (clearing a loop that does not contain it). In songbook
    mode the chords sit above their words and the header shows the current
    chord. Polls the engine at 10 Hz. */
class LyricsReader final : public juce::Component,
                           private app::AppController::Listener,
                           private gc::Localization::Listener,
                           private juce::Timer
{
public:
    LyricsReader (app::AppController& controller, std::vector<Lyrics::Line> rows, bool synced, bool combined);
    ~LyricsReader() override;

    const std::vector<Lyrics::Line>& rows() const { return lines; }
    bool isSynced() const { return synced; }
    bool isCombined() const { return combined; }

    /** The line sounding now (as of the last poll). */
    std::optional<std::size_t> activeRow() const { return active; }
    /** A timed line before the end of the song. */
    bool canActivate (std::size_t row) const;
    /** Click on a line: seek to its start. */
    void activate (std::size_t row);

    bool follows() const { return followButton.getToggleState(); }
    void setFollow (bool follow);

    /** Bounds of a line inside the scrolled content. */
    juce::Rectangle<int> rowBounds (std::size_t row) const;
    /** Index of the line at a point of the scrolled content. */
    std::optional<std::size_t> rowAt (juce::Point<int> contentPoint) const;
    juce::Viewport& viewport() { return scroller; }
    juce::ToggleButton& followToggle() { return followButton; }
    /** Header hint ("Click a line to jump to it." …). */
    juce::String hint() const;

    /** Header plus the scroll area (focus mode makes it taller). */
    int preferredHeight() const;
    /** Polls the engine (the timer does this). */
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    class Content;

    void appControllerChanged() override;
    void languageChanged() override;
    void timerCallback() override;
    void scrollToActive();
    void relabel();

    app::AppController& controller;
    std::vector<Lyrics::Line> lines;
    bool synced, combined;
    std::optional<std::size_t> active;
    bool focusMode = false;
    std::unique_ptr<Content> content;
    juce::Viewport scroller;
    juce::ToggleButton followButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LyricsReader)
};
} // namespace gc::gui

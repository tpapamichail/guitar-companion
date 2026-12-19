#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace gc::gui
{
class CommandRegistry;

/** The transport along the bottom of the window while a song is loaded (Swift
    `TransportBar`): play/pause, stop, record, the position with a scrub slider
    and the times, master volume and the speed badge.

    With a `CommandRegistry` the buttons run the same commands as the menus and
    shortcuts, and the tooltips name the keys. Its 20 Hz timer moves the
    playhead and calls `AppController::dispatchNotifications()` (end of song). */
class TransportBar final : public juce::Component,
                           public juce::TooltipClient,
                           private app::AppController::Listener,
                           private gc::Localization::Listener,
                           private juce::Timer
{
public:
    /** The tooltip of the painted parts (the speed badge). */
    juce::String tooltipAt (juce::Point<int> position) const;
    juce::String getTooltip() override { return tooltipAt (getMouseXYRelative()); }


    /** The bar's height; a recording block reason adds a banner above it
        (the bar resizes itself, the host re-lays out). */
    static constexpr int preferredHeight = 52;

    explicit TransportBar (app::AppController& controller, CommandRegistry* commands = nullptr);
    ~TransportBar() override;

    void refresh();
    /** One timer step: position, times, end-of-song notification. */
    void tick();

    juce::String currentTimeText() const { return current; }
    juce::String durationText() const { return total; }
    juce::String rateText() const { return rate; }
    /** The studio's recording block reason shown above the bar (empty when none). */
    juce::String blockReasonText() const { return blockReason; }
    bool isScrubbing() const { return scrubbing.has_value(); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void appControllerChanged() override;
    void languageChanged() override;
    void timerCallback() override;
    void perform (int commandID, const std::function<void()>& fallback);
    juce::String withShortcut (const juce::String& text, int commandID) const;

    app::AppController& app;
    CommandRegistry* registry;
    practice::IconButton playPause, stop, record;
    practice::IconButton inputOn { "inputOn", practice::glyphs::microphone };
    juce::TextButton clearLoop;
    juce::Slider position, master;
    juce::String current, total, rate, blockReason;
    std::optional<double> scrubbing;
    juce::Rectangle<int> currentArea, totalArea, speakerArea, rateArea, bannerArea;
    struct StudioState
    {
        bool inputOn = false, recording = false;
        juce::String reason;
        bool operator== (const StudioState&) const = default;
    } lastStudio;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportBar)
};
} // namespace gc::gui

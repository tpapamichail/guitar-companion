#pragma once

#include "gc/persist/SettingsStore.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <string>

namespace gc::gui::platform
{
/** Keeps a window's size and position across launches (the Swift app got this
    from the NSWindow frame autosave).

    On construction it applies the state stored under `key` in settings.json
    (`ResizableWindow::getWindowStateAsString`; JUCE moves a window that would
    be off screen back onto a display). Moves and resizes are saved
    `saveDelayMs` after the last change and when the keeper is destroyed —
    destroy it before the window. Message thread only. */
class WindowStateKeeper final : private juce::ComponentListener, private juce::Timer
{
public:
    WindowStateKeeper (juce::ResizableWindow& window, persist::SettingsStore& settings, std::string key,
                       int saveDelayMs = 500);
    ~WindowStateKeeper() override;

    /** True when a stored state was applied on construction. */
    bool restored() const { return didRestore; }
    /** True while a change waits for its delayed save. */
    bool savePending() const { return isTimerRunning(); }
    /** Writes the current state now (only when it changed). */
    void save();

private:
    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;
    void timerCallback() override { save(); }

    juce::ResizableWindow& window;
    persist::SettingsStore& settings;
    std::string key;
    int delay;
    bool didRestore = false;

    JUCE_DECLARE_NON_COPYABLE (WindowStateKeeper)
};
} // namespace gc::gui::platform

#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/DebugFlags.h"
#include "gc/gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace gc::gui
{
/** The first part of the Swift DebugAutomation walkthrough (debug builds):
    import → edit info → rename → separation setup → separating → loaded,
    with themed snapshots of the main window (`0-empty`, `1-imported`,
    `1b-edit-info`, `1c-renamed`, `1d-setup`, `2-separating`, `3-loaded`,
    `3b-mixer` (detail scrolled down), `3c-focus`, `3d-loop` (recording
    blocked), `5-guitar`, `6-statistics`, `7-settings`) and `[automation]`
    lines on stdout. WP19 continues it (lyrics, songbook, shortcuts). Without an import it writes `0-empty` and quits. */
class DebugWalkthrough final : private juce::Timer
{
public:
    /** The app's other windows: open one (returns it, or nullptr) and close it. */
    struct Windows
    {
        std::function<juce::Component*()> guitar, settings;
        std::function<void()> closeGuitar, closeSettings;
    };

    DebugWalkthrough (app::AppController& controller, ThemeController& theme, juce::Component& window,
                      DebugFlags flags, std::function<void()> quit, Windows windows = {});
    ~DebugWalkthrough() override;

private:
    struct Step
    {
        std::function<bool()> ready;
        std::function<void()> action;
        int delayMs = 0;
    };

    void timerCallback() override;
    void snapshot (const juce::String& name);
    void snapshotOf (juce::Component* component, const juce::String& name);
    /** Scrolls the song detail to its top or end (the mixer and takes). */
    void scrollDetail (bool toEnd);
    void report (const juce::String& text);
    void buildSteps();

    app::AppController& app;
    ThemeController& theme;
    juce::Component& window;
    DebugFlags flags;
    std::function<void()> quit;
    Windows windows;
    std::vector<Step> steps;
    size_t next = 0;
    double readySince = -1;
    double started = 0;
    bool capturedSeparating = false;
    juce::Component::SafePointer<juce::Component> guitarWindow, settingsWindow;
};
} // namespace gc::gui

#pragma once

#include "gc/app/AppController.h"
#include "gc/app/StudioController.h"
#include "gc/gui/DebugFlags.h"
#include "gc/domain/PracticeStats.h"
#include "gc/gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace gc::gui
{
/** The Swift DebugAutomation walkthrough (debug builds): import → edit info →
    rename → separation setup → separating → loaded → playing with practice
    settings (guitar stem) or steady backing and vocal leveling → analysis and
    metronome → lyrics and songbook (with `--gc-debug-lyrics`) → mixer, focus,
    loop → guitar window → mixer in each theme → statistics → settings, with
    the same `[automation]` lines on stdout ("FAIL …" on failure).

    Snapshots of the main window (and the guitar and settings windows) are
    written as `<name>-light.png` and `<name>-dark.png`: `0-empty`,
    `1-imported`, `1b-edit-info`, `1c-renamed`, `1d-setup`, `2-separating`,
    `3-loaded`, `3b-vocal-leveling` (vocals songs), `lyrics`, `lyrics-editor`,
    `songbook`, `songbook-focus`, `3b-mixer` (detail scrolled down),
    `3c-focus`, `3d-loop` (recording blocked), `5-studio`, `6-statistics`,
    `7-settings`; `3-mixer-dark.png` and `4-mixer-light.png` in one theme each,
    like the Swift names; `FAIL` when separation fails. Without an import it
    writes `0-empty` and quits.

    Before the guitar window it records the Swift synthetic take
    (`StudioController::recordSyntheticTake`: 3 s with a burst at 1 s, from
    song time 2 s) and reports `take <name> <start>–<end> s burst at <t> s
    (expected <t>)`, or `FAIL no take`. Unlike the Swift app, the lyrics shots
    do not end the run: playback resumes after them, so the session is long
    enough to count as practice (≥ 10 s) for the `stats` line. */
class DebugWalkthrough final : private juce::Timer
{
public:
    /** The app's other windows: open one (returns it, or nullptr) and close it. */
    struct Windows
    {
        std::function<juce::Component*()> guitar, settings;
        std::function<void()> closeGuitar, closeSettings;
        /** The studio's practice statistics (for the `stats` line), or nullptr. */
        std::function<const PracticeStats*()> stats;
        /** The studio (synthetic take), or nullptr. */
        std::function<app::StudioController*()> studio;
    };

    DebugWalkthrough (app::AppController& controller, ThemeController& theme, juce::Component& window,
                      DebugFlags flags, std::function<void()> quit, Windows windows = {});
    ~DebugWalkthrough() override;

private:
    struct Step
    {
        std::function<bool()> ready;
        std::function<void()> action;
        /** Wait after `ready` before the action. */
        int delayMs = 0;
        /** When > 0: run the action anyway once `ready` stayed false this long. */
        double timeoutMs = 0;
    };

    void timerCallback() override;
    void snapshot (const juce::String& name);
    void snapshotOf (juce::Component* component, const juce::String& name);
    /** `<name>.png` of the main window in one theme. */
    void snapshotIn (AppearanceMode mode, const juce::String& name);
    static juce::String yesNo (bool value, const char* yes = "yes", const char* no = "no");
    /** Scrolls the song detail to its top or end (the mixer and takes). */
    void scrollDetail (bool toEnd);
    void report (const juce::String& text);
    void buildSteps();
    void buildPracticeSteps();
    void buildLyricsSteps();
    void buildTourSteps();
    void buildTakeSteps();
    /** First time (s) the take file rises above 0.05 (Swift `firstOnset`), or -1. */
    static double firstOnset (const juce::File& take);

    app::AppController& app;
    ThemeController& theme;
    juce::Component& window;
    DebugFlags flags;
    std::function<void()> quit;
    Windows windows;
    std::vector<Step> steps;
    size_t next = 0;
    double readySince = -1;
    double waitingSince = -1;
    double started = 0;
    bool capturedSeparating = false;
    bool hasGuitar = false;
    bool levelingSeen = false;
    double timeBefore = 0;
    std::optional<double> takeStart;
    std::optional<LoopRegion> takeLoop;
    std::optional<LoopRegion> savedLoop, lyricsLoop;
    juce::Component::SafePointer<juce::Component> guitarWindow, settingsWindow;
};
} // namespace gc::gui

#pragma once

#include "gc/app/AppController.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace gc::gui
{
/** Port of the Swift `DebugAutomation.checkShortcuts` / `checkSongList`
    self-test (debug builds, `--gc-debug-shortcut-test <audio>`): imports the
    fixture twice, uses it as the instrumental stem of the selected song, loads
    it and then drives every CommandRegistry shortcut through the window's
    native peer (`ComponentPeer::handleKeyPress`, the path a real key takes),
    checking each effect on the app controller. It also checks that typing in a
    text field is not intercepted and the song list's click and delete
    behaviour (blank area keeps the selection, another row selects it,
    deleting the selected song clears it).

    Timing-free: `advance()` runs the next step and returns how long the app
    should run before the next call (the app's ShortcutSelfTestRunner waits,
    tests drain their executor). Failure texts match the Swift ones where the
    check exists there. */
class ShortcutSelfTest
{
public:
    /** What the test cannot see through the app controller. All optional. */
    struct Environment
    {
        /** The audio device runs the playback clock: only then can playback
            positions advance (headless CI machines have no output device). */
        std::function<bool()> clockRuns;
        /** Whether the settings window is open, and closing it. */
        std::function<bool()> settingsShown;
        std::function<void()> closeSettings;
        /** How often Import Audio… was requested (the shell replaces the
            native file chooser by a counter while the test runs). */
        std::function<int()> importRequests;
        /** Whether the window is the active (key) window; default: its peer
            has the focus. Keys and typing wait for it: the OS activates the
            app asynchronously and another app may hold the focus for a while. */
        std::function<bool()> windowActive;
        /** How long to wait for the window to become active before giving up. */
        double activationTimeoutMs = 10'000;
        /** The heard playback position; default: the controller's. */
        std::function<double()> playheadTime;
        /** How long a check waits for the app's state (playback starting,
            the playhead moving) before it fails. */
        double stateTimeoutMs = 5'000;
    };

    ShortcutSelfTest (app::AppController& controller, juce::Component& window, juce::File fixture,
                      Environment environment);
    ShortcutSelfTest (app::AppController& controller, juce::Component& testWindow, juce::File audio)
        : ShortcutSelfTest (controller, testWindow, std::move (audio), Environment())
    {
    }
    ~ShortcutSelfTest();

    bool isFinished() const { return next >= steps.size(); }
    /** Runs the next step when it is ready. Returns the milliseconds the app
        should run before the next call. */
    int advance();
    const std::vector<std::string>& failures() const { return failed; }

    /** Writes the failures, one per line (an empty file when all passed). */
    static bool writeReport (const std::vector<std::string>& failures, const juce::File& file);

private:
    struct Step
    {
        std::function<bool()> ready;
        std::function<void()> action;
        int waitMs = 0;
        /** How long `ready` may stay false before the test gives up. */
        double timeoutMs = 0;
        std::string timeoutFailure;
        /** Whether a timeout ends the test (otherwise it fails and goes on). */
        bool abortOnTimeout = true;
        /** The state at a timeout, for the log. */
        std::function<std::string()> timeoutDetail {};
    };

    void buildSteps();
    void buildSongListSteps();
    void fail (std::string text) { failed.push_back (std::move (text)); }
    /** A key going down (and up again when `release`) through the window's
        peer; returns whether a component or key listener used it. */
    bool press (const juce::KeyPress& key, bool release = true);
    /** An auto-repeated key: another key press without a key state change. */
    bool repeat (const juce::KeyPress& key);
    void releaseKeys();
    /** A left click through the window's peer at `position` in `component`. */
    void click (juce::Component& component, juce::Point<int> position);
    void step (std::function<void()> action, int waitMs = 0);
    /** Presses `key` (after `before`), lets the app run, then runs `check`. */
    void keyStep (const juce::KeyPress& key, std::function<void()> check, std::function<void()> before = {});
    bool clockRuns() const { return env.clockRuns && env.clockRuns(); }
    bool windowIsActive() const;
    double playhead() const { return env.playheadTime ? env.playheadTime() : app.currentTime(); }
    /** Waits (up to stateTimeoutMs) until `condition` holds; fails with
        `failure` and goes on if it never does. */
    void waitFor (std::function<bool()> condition, std::string failure);
    /** Playback, playhead, focus and the last key's use: logged with a timeout. */
    std::string describeState() const;
    /** A step that waits (asking the OS again on every poll) until the window
        is active: real keys only reach the key window, and focus changes
        made while it activates would race the checks. */
    void waitForActiveWindow();
    void finish() { next = steps.size(); }

    app::AppController& app;
    juce::Component& window;
    juce::File fixture;
    Environment env;
    std::vector<Step> steps;
    std::vector<std::string> failed;
    size_t next = 0;
    double waitingSince = -1;

    // State shared between steps.
    std::optional<Uuid> songID;
    double paused = 0;
    float rate = 1;
    bool used = false;
    bool recordingEnabled = false;
    bool refusedTake = false;
    int imports = 0;
    std::unique_ptr<juce::TextEditor> field;
    int listRow = -1;
    std::optional<Uuid> otherID;
    bool deleted = false;
};

/** Drives a ShortcutSelfTest on the message thread, then writes the report
    (`<root>/shortcuts.txt`) and calls `done`. */
class ShortcutSelfTestRunner final : private juce::Timer
{
public:
    ShortcutSelfTestRunner (std::unique_ptr<ShortcutSelfTest> test, juce::File report, std::function<void()> done);
    ~ShortcutSelfTestRunner() override;

private:
    void timerCallback() override;

    std::unique_ptr<ShortcutSelfTest> test;
    juce::File report;
    std::function<void()> done;
};
} // namespace gc::gui

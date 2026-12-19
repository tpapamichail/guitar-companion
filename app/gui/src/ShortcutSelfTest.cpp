#include "gc/gui/ShortcutSelfTest.h"

#include "gc/gui/library/LibraryViews.h"

#include <cmath>
#include <iostream>
#include <typeinfo>

namespace gc::gui
{
namespace
{
constexpr int keyWait = 300; // Swift: 300 ms after every key
constexpr int notReadyWait = 100;

juce::KeyPress plain (int code, juce::juce_wchar text = 0) { return { code, juce::ModifierKeys(), text }; }
juce::KeyPress character (char c) { return plain (c, static_cast<juce::juce_wchar> (c)); }
juce::KeyPress command (int code, bool shift = false)
{
    int modifiers = juce::ModifierKeys::commandModifier;
    if (shift)
        modifiers |= juce::ModifierKeys::shiftModifier;
    return { code, juce::ModifierKeys (modifiers), 0 };
}

bool near (double a, double b, double tolerance = 0.01) { return std::abs (a - b) <= tolerance; }

template <typename T>
T* descendant (juce::Component& root)
{
    if (auto* match = dynamic_cast<T*> (&root))
        return match;
    for (auto* child : root.getChildren())
        if (auto* found = descendant<T> (*child))
            return found;
    return nullptr;
}

double now() { return juce::Time::getMillisecondCounterHiRes(); }
} // namespace

ShortcutSelfTest::ShortcutSelfTest (app::AppController& controller, juce::Component& w, juce::File audio, Environment e)
    : app (controller), window (w), fixture (std::move (audio)), env (std::move (e))
{
    buildSteps();
}

ShortcutSelfTest::~ShortcutSelfTest() = default;

int ShortcutSelfTest::advance()
{
    if (isFinished())
        return 0;
    auto& step = steps[next];
    if (step.ready && ! step.ready())
    {
        if (waitingSince < 0)
            waitingSince = now();
        if (now() - waitingSince < step.timeoutMs)
            return notReadyWait;
        waitingSince = -1;
        fail (step.timeoutFailure);
        if (step.timeoutDetail)
            std::cout << "[shortcuts] " << step.timeoutFailure << ": " << step.timeoutDetail() << std::endl;
        if (step.abortOnTimeout)
        {
            finish();
            return 0;
        }
        ++next; // skip its action, go on with the next check
        return 0;
    }
    waitingSince = -1;
    ++next;
    if (step.action)
        step.action();
    return step.waitMs;
}

bool ShortcutSelfTest::writeReport (const std::vector<std::string>& failures, const juce::File& file)
{
    juce::StringArray lines;
    for (const auto& failure : failures)
        lines.add (juce::String::fromUTF8 (failure.c_str()));
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (lines.joinIntoString ("\n"), false, false, nullptr);
}

bool ShortcutSelfTest::press (const juce::KeyPress& key, bool release)
{
    auto* peer = window.getPeer();
    if (peer == nullptr)
        return false;
    peer->handleKeyUpOrDown (true);
    const auto wasUsed = peer->handleKeyPress (key);
    if (release)
        peer->handleKeyUpOrDown (false);
    return wasUsed;
}

bool ShortcutSelfTest::repeat (const juce::KeyPress& key)
{
    // An auto-repeated key: another key press without a key state change.
    auto* peer = window.getPeer();
    return peer != nullptr && peer->handleKeyPress (key);
}

void ShortcutSelfTest::releaseKeys()
{
    if (auto* peer = window.getPeer())
        peer->handleKeyUpOrDown (false);
}

void ShortcutSelfTest::click (juce::Component& component, juce::Point<int> position)
{
    // To the component under the point, like the window would deliver it.
    // (Not through ComponentPeer::handleMouseEvent: the OS hit-tests that
    // against the real screen, so a window behind another one gets nothing.)
    auto* target = window.getComponentAt (window.getLocalPoint (&component, position));
    if (target == nullptr)
        return;
    const auto at = target->getLocalPoint (&component, position).toFloat();
    const auto time = juce::Time::getCurrentTime();
    auto event = [&] (juce::ModifierKeys modifiers, int clicks) {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, modifiers,
                                 juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, target, target, time,
                                 at, time, clicks, false);
    };
    const juce::Component::SafePointer<juce::Component> safe (target);
    target->mouseDown (event (juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1));
    if (safe != nullptr)
        target->mouseUp (event (juce::ModifierKeys(), 1));
}

bool ShortcutSelfTest::windowIsActive() const
{
    if (env.windowActive)
        return env.windowActive();
    auto* peer = window.getPeer();
    return peer != nullptr && peer->isFocused();
}

void ShortcutSelfTest::waitForActiveWindow()
{
    steps.push_back ({ [this] {
                          if (windowIsActive())
                              return true;
                          juce::Process::makeForegroundProcess();
                          window.toFront (true);
                          return false;
                      },
                       {}, 0, env.activationTimeoutMs, "The window did not become active" });
}

void ShortcutSelfTest::waitFor (std::function<bool()> condition, std::string failure)
{
    steps.push_back ({ std::move (condition), {}, 0, env.stateTimeoutMs, std::move (failure), false,
                       [this] { return describeState(); } });
}

std::string ShortcutSelfTest::describeState() const
{
    auto* focused = juce::Component::getCurrentlyFocusedComponent();
    juce::String focus = "none";
    if (focused != nullptr)
        focus = juce::String (typeid (*focused).name()) + " '" + focused->getComponentID() + "'"
                + (window.isParentOf (focused) || focused == &window ? " in the window" : " elsewhere");
    return (juce::String ("playing ") + (app.isPlaying() ? "yes" : "no") + ", playhead "
            + juce::String (playhead(), 3) + " s, clock " + (clockRuns() ? "runs" : "stopped") + ", last key "
            + (used ? "used" : "unused") + ", window " + (windowIsActive() ? "active" : "inactive") + ", focus " + focus)
        .toStdString();
}

void ShortcutSelfTest::step (std::function<void()> action, int waitMs)
{
    steps.push_back ({ {}, std::move (action), waitMs, 0, {} });
}

void ShortcutSelfTest::keyStep (const juce::KeyPress& key, std::function<void()> check, std::function<void()> before)
{
    step ([this, key, before = std::move (before)] {
        if (before)
            before();
        used = press (key);
    }, keyWait);
    step (std::move (check));
}

void ShortcutSelfTest::buildSteps()
{
    // Exercise the actual key path without opening Playback first. The
    // fixture doubles as a stem, so this needs no worker.
    step ([this] {
        if (window.getPeer() == nullptr)
        {
            fail ("No window");
            finish();
            return;
        }
        // Like NSApp.activate in the Swift test: focus needs the frontmost app.
        juce::Process::makeForegroundProcess();
        window.toFront (true);
        // Two separate library entries exercise both blank and populated rows.
        app.importFiles ({ fixture, fixture });
    });
    steps.push_back ({ [this] { return ! app.importInProgress(); },
                       [this] {
                           auto song = app.selectedSong();
                           if (! song || app.songs().size() < 2)
                           {
                               fail ("Import failed");
                               finish();
                               return;
                           }
                           song->stems = { { StemKind::instrumental, song->sourceFileName } };
                           app.save (*song);
                           app.loadPlayer (*song);
                           songID = song->id;
                       },
                       0, 60'000, "Import failed" });
    steps.push_back ({ [this] { return app.loadedSongID() == songID && app.analysis().has_value(); },
                       {},
                       100, // let the views apply the selection before the first key
                       60'000, "Load or analysis failed" });
    waitForActiveWindow();

    // Space: start, hold (auto-repeat), pause in place, resume. The audio
    // device starts asynchronously (late on a busy machine): checks that need
    // the playhead to move wait for it instead of assuming a fixed delay.
    step ([this] {
        app.seek (2);
        used = press (plain (juce::KeyPress::spaceKey, ' '), false);
    }, keyWait);
    waitFor ([this] { return app.isPlaying() && (! clockRuns() || playhead() > 2); }, "Space did not start playback");
    step ([this] { repeat (plain (juce::KeyPress::spaceKey, ' ')); }, keyWait);
    step ([this] {
        if (! app.isPlaying())
            fail ("Holding Space toggled playback again");
        releaseKeys();
        press (plain (juce::KeyPress::spaceKey, ' '));
    }, keyWait);
    step ([this] {
        paused = playhead();
        if (app.isPlaying() || (clockRuns() && paused <= 2))
            fail ("Space did not pause in place");
        press (plain (juce::KeyPress::spaceKey, ' '));
    }, keyWait);
    waitFor ([this] { return app.isPlaying() && (! clockRuns() || playhead() > paused); }, "Space did not resume");
    keyStep (command ('.'), [this] {
        if (app.isPlaying() || app.currentTime() != 0)
            fail ("Command-period did not stop");
    });
    keyStep (plain (juce::KeyPress::rightKey), [this] {
        if (! near (app.currentTime(), 5))
            fail ("Right arrow did not seek forward");
    });
    keyStep (plain (juce::KeyPress::leftKey), [this] {
        if (! near (app.currentTime(), 0))
            fail ("Left arrow did not seek back");
    });
    keyStep (character ('-'), [this] {
        rate = app.practice().rate;
        if (rate >= 1)
            fail ("Speed shortcut inactive");
    });
    keyStep (character ('='), [this] {
        if (app.practice().rate <= rate)
            fail ("Faster shortcut inactive");
    });
    keyStep (character ('['), [this] {
        if (! app.loop() || ! near (app.loop()->start(), 2))
            fail ("Loop start inactive");
    }, [this] { app.seek (2); });
    keyStep (character (']'), [this] {
        if (! app.loop() || ! near (app.loop()->end(), 5))
            fail ("Loop end inactive");
    }, [this] { app.seek (5); });
    keyStep (character ('\\'), [this] {
        if (app.loop())
            fail ("Clear loop inactive");
    });
    keyStep (character ('k'), [this] {
        if (! app.practice().metronome)
            fail ("Metronome shortcut inactive");
    });
    for (int i = 0; i < 4; ++i)
        keyStep (character ('t'), [this] {
            if (! used)
                fail ("Tap tempo shortcut inactive");
        });
    keyStep (character ('b'), [this] {
        const auto& analysis = app.analysis();
        const auto beat = analysis && analysis->bpm() > 0 ? 60.0 / analysis->bpm() : 0.0;
        if (beat <= 0 || ! near (std::remainder (3.1 - analysis->firstBeat(), beat), 0, 0.02))
            fail ("Beat 1 shortcut inactive");
    }, [this] { app.seek (3.1); });

    // Record follows the command's enablement: it acts only when a take may start.
    // A machine without an audio input (headless CI) refuses the take with an
    // alert: the shortcut still acted. Answer the alert like a user would
    // (Escape, through the window), or it blocks every later key.
    keyStep (character ('r'), [this] {
        refusedTake = recordingEnabled && used && ! app.studioHooks().isRecording() && app.alert().has_value();
        if (recordingEnabled && ! app.studioHooks().isRecording() && ! refusedTake)
            fail ("Record shortcut inactive");
        if (! recordingEnabled && (used || app.studioHooks().isRecording()))
            fail ("Record shortcut acted while recording is blocked");
        if (app.studioHooks().isRecording())
            app.studioHooks().toggleRecording();
        app.stopPlayback(); // a take starts playback
        if (refusedTake)
            press (plain (juce::KeyPress::escapeKey));
    }, [this] { recordingEnabled = ! app.studioHooks().isRecordingBlocked(); });
    steps.push_back ({ [this] { return ! refusedTake || ! app.alert().has_value(); }, {}, 0, 5'000,
                       "Escape did not close the alert" });

    keyStep (command ('f', true), [this] {
        if (! app.focusMode())
            fail ("Focus mode shortcut inactive");
    });
    keyStep (command ('f', true), [this] {
        if (app.focusMode())
            fail ("Focus mode shortcut did not show the library");
    });
    keyStep (command ('g', true), [this] {
        if (! app.showGuitarPanel())
            fail ("Guitar panel shortcut inactive");
        app.setShowGuitarPanel (false);
        window.toFront (true);
    });
    if (env.settingsShown)
        keyStep (command (','), [this] {
            if (! env.settingsShown())
                fail ("Settings shortcut inactive");
            if (env.closeSettings)
                env.closeSettings();
            window.toFront (true);
        });
    if (env.importRequests)
        keyStep (command ('o'), [this] {
            if (env.importRequests() <= imports)
                fail ("Import shortcut inactive");
        }, [this] { imports = env.importRequests(); });
    keyStep (command ('o', true), [this] {
        if (! app.isURLImportPresented())
            fail ("Web import shortcut inactive");
        app.setURLImportPresented (false);
        window.toFront (true);
    });

    // Typing in a text field is never intercepted. The settings, guitar and
    // web-import windows took the focus above: wait until the main window has
    // it again, then until the field has it (both arrive asynchronously).
    waitForActiveWindow();
    step ([this] {
        app.stopPlayback();
        auto* content = &window;
        if (auto* resizable = dynamic_cast<juce::ResizableWindow*> (&window); resizable && resizable->getContentComponent())
            content = resizable->getContentComponent();
        field = std::make_unique<juce::TextEditor>();
        field->setBounds (0, 0, 120, 24);
        content->addAndMakeVisible (*field);
    });
    steps.push_back ({ [this] {
                          if (field->hasKeyboardFocus (false) && windowIsActive())
                              return true;
                          window.toFront (true);
                          field->grabKeyboardFocus();
                          return field->hasKeyboardFocus (false) && windowIsActive();
                      },
                       [this] {
                           press (plain (juce::KeyPress::spaceKey, ' '));
                           press (character ('k'));
                       },
                       keyWait, env.activationTimeoutMs, "Cannot focus text field" });
    step ([this] {
        if (field == nullptr)
            return;
        if (field->getText() != " k" || app.isPlaying() || ! app.practice().metronome)
            fail ("Playback shortcuts interfered with typing (text \"" + field->getText().toStdString() + "\", playing "
                  + (app.isPlaying() ? "yes" : "no") + ", metronome " + (app.practice().metronome ? "on" : "off") + ")");
        field.reset();
    });

    buildSongListSteps();

    step ([this] {
        app.unloadPlayer();
        rate = app.practice().rate;
    }, 100);
    keyStep (character ('-'), [this] {
        if (! near (app.practice().rate, rate, 1e-4))
            fail ("Speed shortcut still active after unload");
    });
}

void ShortcutSelfTest::buildSongListSteps()
{
    // The song list (Swift checkSongList): selection survives a click below
    // the rows, another row selects, deleting the selected song clears it.
    step ([this] {
        const auto songs = app.visibleSongs();
        auto* list = descendant<SongList> (window);
        listRow = -1;
        for (size_t i = 0; i < songs.size(); ++i)
            if (songs[i].id == app.selectedSongID())
                listRow = static_cast<int> (i);
        if (songs.size() != 2 || listRow < 0 || list == nullptr)
        {
            fail ("Expected two songs and a selection");
            listRow = -1;
            return;
        }
        auto& table = list->listBox();
        if (table.getListBoxModel() == nullptr || table.getListBoxModel()->getNumRows() != 2 || table.getSelectedRow() != listRow)
        {
            fail ("No selected song row");
            listRow = -1;
            return;
        }
        const auto sort = list->sortButton().getScreenBounds();
        if (! list->sortButton().isShowing())
            fail ("Missing sort control");
        else if (sort.getX() < list->getScreenX() || sort.getRight() > list->getScreenBounds().getRight())
            fail ("Sort control overflows the song column");

        const auto blank = juce::Point<int> (table.getWidth() / 2, table.getRowPosition (1, true).getBottom() + 24);
        if (blank.y >= table.getHeight() || table.getRowContainingPosition (blank.x, blank.y) != -1)
        {
            fail ("No blank area");
            listRow = -1;
            return;
        }
        click (table, blank);
    }, keyWait);
    step ([this] {
        if (listRow < 0)
            return;
        const auto songs = app.visibleSongs();
        auto& table = descendant<SongList> (window)->listBox();
        const auto selected = songs[static_cast<size_t> (listRow)].id;
        if (app.selectedSongID() != selected || table.getSelectedRow() != listRow || app.loadedSongID() != selected)
            fail ("Clicking below the songs cleared the selection");
        const auto other = 1 - listRow;
        otherID = songs[static_cast<size_t> (other)].id;
        const auto row = table.getRowPosition (other, true);
        click (table, { table.getWidth() / 2, row.getCentreY() });
    }, keyWait);
    step ([this] {
        if (listRow < 0)
            return;
        auto& table = descendant<SongList> (window)->listBox();
        if (app.selectedSongID() != otherID || table.getSelectedRow() != 1 - listRow)
        {
            fail ("Clicking another song did not change selection");
            return;
        }
        if (const auto song = app.song (*otherID))
        {
            app.deleteSong (*song);
            deleted = true;
        }
    }, keyWait);
    step ([this] {
        if (deleted && app.selectedSongID().has_value())
            fail ("Deleting the selected song left a selection");
    });
}

//==============================================================================
ShortcutSelfTestRunner::ShortcutSelfTestRunner (std::unique_ptr<ShortcutSelfTest> t, juce::File file, std::function<void()> d)
    : test (std::move (t)), report (std::move (file)), done (std::move (d))
{
    startTimer (1000); // Swift: let the window settle for a second
}

ShortcutSelfTestRunner::~ShortcutSelfTestRunner() { stopTimer(); }

void ShortcutSelfTestRunner::timerCallback()
{
    stopTimer();
    const auto wait = test->advance();
    if (! test->isFinished())
    {
        startTimer (std::max (wait, 10));
        return;
    }
    for (const auto& failure : test->failures())
        std::cout << "[shortcuts] FAIL " << failure << std::endl;
    std::cout << "[shortcuts] " << (test->failures().empty() ? "all shortcuts passed" : "failures written to " + report.getFullPathName().toStdString())
              << std::endl;
    ShortcutSelfTest::writeReport (test->failures(), report);
    if (done)
        done();
}
} // namespace gc::gui

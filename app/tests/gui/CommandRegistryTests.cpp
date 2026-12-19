// The PlaybackShortcutTests.swift expectations (checked there through the
// running app by DebugAutomation.checkShortcuts), here headless against the
// command registry: key → command, enablement, text-input precedence.
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/CommandRegistry.h"

#include <set>
#include <vector>

namespace
{
using namespace gc::gui;

struct FakeHandler final : CommandHandler
{
    CommandState state;
    std::vector<juce::CommandID> performed;

    CommandState commandState() const override { return state; }
    void performCommand (juce::CommandID id) override { performed.push_back (id); }
};

CommandState loadedWithAnalysis()
{
    CommandState state;
    state.songLoaded = true;
    state.hasAnalysis = true;
    state.recordingBlocked = false;
    return state;
}

juce::KeyPress key (int code, juce::ModifierKeys modifiers = {}) { return { code, modifiers, 0 }; }

struct Fixture
{
    FakeHandler handler;
    gc::Localization strings;
    bool spaceDown = false;
    CommandRegistry registry { handler, strings, [this] (int code) {
                                  return code == juce::KeyPress::spaceKey && spaceDown;
                              } };
    juce::Component window;

    Fixture() { handler.state = loadedWithAnalysis(); }

    /** A key going down and up again, like DebugAutomation's press(). */
    bool press (const juce::KeyPress& k, juce::Component* origin = nullptr)
    {
        const auto used = pressWithoutRelease (k, origin);
        release (origin);
        return used;
    }

    bool pressWithoutRelease (const juce::KeyPress& k, juce::Component* origin = nullptr)
    {
        spaceDown = k.getKeyCode() == juce::KeyPress::spaceKey;
        return registry.keyPressed (k, origin != nullptr ? origin : &window);
    }

    void release (juce::Component* origin = nullptr)
    {
        spaceDown = false;
        registry.keyStateChanged (false, origin != nullptr ? origin : &window);
    }

    juce::String nameOf (juce::CommandID id)
    {
        juce::ApplicationCommandInfo info (id);
        registry.getCommandInfo (id, info);
        return info.shortName;
    }

    bool isEnabled (juce::CommandID id)
    {
        juce::ApplicationCommandInfo info (id);
        registry.getCommandInfo (id, info);
        return (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
    }
};
} // namespace

TEST_CASE ("Space toggles playback and ignores auto-repeat", "[gui][commands]")
{
    Fixture f;
    CHECK (f.pressWithoutRelease (key (juce::KeyPress::spaceKey)));
    // Holding Space delivers repeats before the key goes up: swallowed, not toggled.
    CHECK (f.pressWithoutRelease (key (juce::KeyPress::spaceKey)));
    CHECK (f.pressWithoutRelease (key (juce::KeyPress::spaceKey)));
    f.release();
    CHECK (f.press (key (juce::KeyPress::spaceKey)));
    CHECK (f.press (key (juce::KeyPress::spaceKey)));
    CHECK (f.handler.performed == std::vector<juce::CommandID> { playPause, playPause, playPause });
}

TEST_CASE ("Command-period stops and arrows seek", "[gui][commands]")
{
    Fixture f;
    CHECK (f.press (key ('.', juce::ModifierKeys::commandModifier)));
    CHECK_FALSE (f.press (key ('.')));
    CHECK (f.press (key (juce::KeyPress::rightKey)));
    CHECK (f.press (key (juce::KeyPress::leftKey)));
    CHECK (f.handler.performed == std::vector<juce::CommandID> { stop, forward5Seconds, back5Seconds });
}

TEST_CASE ("Single-key practice shortcuts map to their commands", "[gui][commands]")
{
    Fixture f;
    f.handler.state.hasLoop = true;
    const std::vector<std::pair<int, juce::CommandID>> keys {
        { '[', setLoopStart }, { ']', setLoopEnd }, { '\\', clearLoop }, { '-', slower },  { '=', faster },
        { 'k', toggleMetronome }, { 't', tapTempo }, { 'b', setBeatOne }, { 'r', toggleRecording },
    };
    for (const auto& [code, command] : keys)
    {
        f.handler.performed.clear();
        CHECK (f.press (key (code)));
        CHECK (f.handler.performed == std::vector<juce::CommandID> { command });
    }
    // Letters work whatever the case JUCE reports.
    f.handler.performed.clear();
    CHECK (f.press (key ('K')));
    CHECK (f.handler.performed == std::vector<juce::CommandID> { toggleMetronome });
}

TEST_CASE ("Window shortcuts use the command modifier", "[gui][commands]")
{
    Fixture f;
    f.handler.state.canEnterFocusMode = true;
    const auto commandShift = juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier;
    CHECK (f.press (key ('o', juce::ModifierKeys::commandModifier)));
    CHECK (f.press (key ('o', commandShift)));
    CHECK (f.press (key ('f', commandShift)));
    CHECK (f.press (key ('g', commandShift)));
    CHECK (f.press (key (',', juce::ModifierKeys::commandModifier)));
    CHECK (f.handler.performed
           == std::vector<juce::CommandID> { importAudio, importFromWeb, toggleFocusMode, showGuitarPanel, showSettings });
}

TEST_CASE ("Typing in a text editor is not intercepted", "[gui][commands]")
{
    Fixture f;
    juce::TextEditor editor;
    f.window.addAndMakeVisible (editor);

    CHECK_FALSE (f.press (key (juce::KeyPress::spaceKey), &editor));
    CHECK_FALSE (f.press (key ('k'), &editor));
    CHECK_FALSE (f.press (key (juce::KeyPress::leftKey), &editor));
    CHECK (f.handler.performed.empty());

    // Menu shortcuts with the command key still work while typing, like menu key equivalents.
    CHECK (f.press (key ('.', juce::ModifierKeys::commandModifier), &editor));
    CHECK (f.handler.performed == std::vector<juce::CommandID> { stop });

    // Focus moving into the editor never hooks the shortcut listener onto it.
    f.registry.attachTo (f.window);
    f.registry.focusChanged (&editor);
    CHECK (f.registry.shortcutFocusTarget() == nullptr);
    f.registry.detachFrom (f.window);
}

TEST_CASE ("Shortcuts get the first chance when another component has focus", "[gui][commands]")
{
    Fixture f;
    juce::ListBox list;
    juce::Component outside;
    f.window.addAndMakeVisible (list);
    f.registry.attachTo (f.window);

    f.registry.focusChanged (&list);
    CHECK (f.registry.shortcutFocusTarget() == &list);
    CHECK (f.press (key (juce::KeyPress::leftKey), &list));
    CHECK (f.handler.performed == std::vector<juce::CommandID> { back5Seconds });

    // Components in windows that are not attached are left alone.
    f.registry.focusChanged (&outside);
    CHECK (f.registry.shortcutFocusTarget() == nullptr);
    f.registry.detachFrom (f.window);
}

TEST_CASE ("Playback commands are disabled without a loaded song", "[gui][commands]")
{
    Fixture f;
    f.handler.state = {};
    for (auto k : { key (juce::KeyPress::spaceKey), key ('.', juce::ModifierKeys::commandModifier),
                    key (juce::KeyPress::leftKey), key (juce::KeyPress::rightKey), key ('['), key (']'),
                    key ('\\'), key ('-'), key ('='), key ('k'), key ('t'), key ('b'), key ('r') })
        CHECK_FALSE (f.press (k));
    CHECK (f.handler.performed.empty());
    CHECK_FALSE (f.isEnabled (playPause));
    CHECK_FALSE (f.isEnabled (toggleFocusMode));
    // Import, settings and the guitar panel need no song.
    CHECK (f.isEnabled (importAudio));
    CHECK (f.isEnabled (importFromWeb));
    CHECK (f.isEnabled (showSettings));
    CHECK (f.isEnabled (showGuitarPanel));
}

TEST_CASE ("Command enablement follows the Swift menu rules", "[gui][commands]")
{
    Fixture f;
    f.handler.state = {};
    f.handler.state.songLoaded = true;
    CHECK (f.isEnabled (playPause));
    CHECK_FALSE (f.isEnabled (clearLoop)); // no loop
    CHECK_FALSE (f.isEnabled (toggleMetronome)); // no analysis
    CHECK_FALSE (f.isEnabled (tapTempo));
    CHECK_FALSE (f.isEnabled (setBeatOne));
    f.handler.state.hasLoop = true;
    f.handler.state.hasAnalysis = true;
    CHECK (f.isEnabled (clearLoop));
    CHECK (f.isEnabled (toggleMetronome));

    // Recording: blocked unless already recording (then it stops).
    f.handler.state.recordingBlocked = true;
    CHECK_FALSE (f.isEnabled (toggleRecording));
    f.handler.state.isRecording = true;
    CHECK (f.isEnabled (toggleRecording));

    // Focus mode can always be left, entered only when allowed.
    f.handler.state.canEnterFocusMode = false;
    CHECK_FALSE (f.isEnabled (toggleFocusMode));
    f.handler.state.focusMode = true;
    CHECK (f.isEnabled (toggleFocusMode));
}

TEST_CASE ("Command names follow state and the language", "[gui][commands]")
{
    Fixture f;
    f.strings.addTranslations ("el",
                               juce::String::fromUTF8 ("\"Play / Pause\" = \"Αναπαραγωγή / Παύση\"\n"
                                                       "\"Playback\" = \"Αναπαραγωγή\"\n"
                                                       "\"Stop Recording\" = \"Διακοπή εγγραφής\"\n"));
    CHECK (f.nameOf (playPause) == "Play / Pause");
    CHECK (f.nameOf (toggleRecording) == "Record");
    CHECK (f.nameOf (toggleFocusMode) == "Focus Mode");
    f.handler.state.isRecording = true;
    f.handler.state.focusMode = true;
    CHECK (f.nameOf (toggleRecording) == "Stop Recording");
    CHECK (f.nameOf (toggleFocusMode) == "Show Library");

    f.strings.setLanguage ("el");
    CHECK (f.nameOf (playPause) == juce::String::fromUTF8 ("Αναπαραγωγή / Παύση"));
    CHECK (f.nameOf (toggleRecording) == juce::String::fromUTF8 ("Διακοπή εγγραφής"));
    CHECK (f.registry.menuBar().getMenuBarNames().contains (juce::String::fromUTF8 ("Αναπαραγωγή")));
}

TEST_CASE ("Every command has a name, a category and its default key", "[gui][commands]")
{
    Fixture f;
    juce::Array<juce::CommandID> all;
    f.registry.getAllCommands (all);
    CHECK (all.size() == 18);
    std::set<juce::CommandID> unique (all.begin(), all.end());
    CHECK (unique.size() == (size_t) all.size());
    for (auto id : all)
    {
        juce::ApplicationCommandInfo info (id);
        f.registry.getCommandInfo (id, info);
        CHECK (info.shortName.isNotEmpty());
        CHECK (info.categoryName.isNotEmpty());
        CHECK_FALSE (info.defaultKeypresses.isEmpty());
    }
    const auto mapped = f.registry.commandManager().getKeyMappings()->getKeyPressesAssignedToCommand (playPause);
    CHECK (mapped.contains (key (juce::KeyPress::spaceKey)));
}

TEST_CASE ("The menu bar lists the playback commands and refreshes with the language", "[gui][commands]")
{
    Fixture f;
    auto& menu = f.registry.menuBar();
    const auto names = menu.getMenuBarNames();
    REQUIRE (names.size() >= 2);
    CHECK (names.contains ("Playback"));
    const auto playback = menu.getMenuForIndex (names.indexOf ("Playback"), "Playback");
    int items = 0;
    for (juce::PopupMenu::MenuItemIterator it (playback); it.next();)
        if (! it.getItem().isSeparator)
            ++items;
    CHECK (items == 15);
}

TEST_CASE ("Plain-key shortcuts pause while a sheet is open; command keys still work", "[gui][commands]")
{
    // Swift PlaybackShortcuts: no shortcut while `window.attachedSheet != nil`
    // (here the in-window sheets: song info, web import, lyrics editor).
    Fixture f;
    f.handler.state.sheetPresented = true;
    CHECK_FALSE (f.press (key (juce::KeyPress::spaceKey)));
    CHECK_FALSE (f.press (key (juce::KeyPress::rightKey)));
    CHECK_FALSE (f.press (key ('k')));
    CHECK (f.press (key ('.', juce::ModifierKeys::commandModifier)));
    CHECK (f.handler.performed == std::vector<juce::CommandID> { stop });

    f.handler.state.sheetPresented = false;
    CHECK (f.press (key (juce::KeyPress::spaceKey)));
}

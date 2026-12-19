#include "gc/gui/CommandRegistry.h"

#include <algorithm>
#include <iterator>

namespace gc::gui
{
namespace
{
constexpr juce::CommandID playbackMenu[] = { playPause,  stop,           0,           back5Seconds,   forward5Seconds,
                                             0,          setLoopStart,   setLoopEnd,  clearLoop,      0,
                                             slower,     faster,         0,           toggleMetronome, tapTempo,
                                             setBeatOne, 0,              toggleRecording, toggleFocusMode, showGuitarPanel };

constexpr juce::CommandID allCommandIds[] = { importAudio,     importFromWeb,  showSettings,    playPause,    stop,
                                              back5Seconds,    forward5Seconds, setLoopStart,   setLoopEnd,   clearLoop,
                                              slower,          faster,         toggleMetronome, tapTempo,     setBeatOne,
                                              toggleRecording, toggleFocusMode, showGuitarPanel };

bool isInsideTextEditor (const juce::Component* component)
{
    for (auto* c = component; c != nullptr; c = c->getParentComponent())
        if (dynamic_cast<const juce::TextEditor*> (c) != nullptr)
            return true;
    return false;
}

bool isPlainSpace (const juce::KeyPress& key)
{
    return key.getKeyCode() == juce::KeyPress::spaceKey && ! key.getModifiers().isAnyModifierKeyDown();
}
} // namespace

//==============================================================================
class CommandRegistry::ShortcutListener final : public juce::KeyListener
{
public:
    explicit ShortcutListener (CommandRegistry& r) : registry (r) {}

    bool keyPressed (const juce::KeyPress& key, juce::Component* origin) override
    {
        return registry.keyPressed (key, origin);
    }

    bool keyStateChanged (bool down, juce::Component* origin) override
    {
        registry.keyStateChanged (down, origin);
        return false; // never hide key-up/down from the components
    }

private:
    CommandRegistry& registry;
};

//==============================================================================
class CommandRegistry::Menus final : public juce::MenuBarModel
{
public:
    explicit Menus (CommandRegistry& r) : registry (r) { setApplicationCommandManagerToWatch (&registry.manager); }

    juce::StringArray getMenuBarNames() override { return { registry.tr ("File"), registry.tr ("Playback") }; }

    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override
    {
        juce::PopupMenu menu;
        auto* commands = &registry.manager;
        if (index == 0)
        {
            menu.addCommandItem (commands, importAudio);
            menu.addCommandItem (commands, importFromWeb);
#if ! JUCE_MAC
            // On macOS Settings… and Quit live in the application menu.
            menu.addSeparator();
            menu.addCommandItem (commands, showSettings);
            menu.addSeparator();
            menu.addCommandItem (commands, juce::StandardApplicationCommandIDs::quit, registry.tr ("Quit"));
#endif
        }
        else if (index == 1)
        {
            for (auto id : playbackMenu)
            {
                if (id == 0)
                    menu.addSeparator();
                else
                    menu.addCommandItem (commands, id);
            }
        }
        return menu;
    }

    void menuItemSelected (int, int) override {}

private:
    CommandRegistry& registry;
};

//==============================================================================
CommandRegistry::CommandRegistry (CommandHandler& h, gc::Localization& l, std::function<bool (int)> keyDown)
    : handler (h), localization (l), isKeyDown (std::move (keyDown)), listener (std::make_unique<ShortcutListener> (*this))
{
    if (! isKeyDown)
        isKeyDown = [] (int code) { return juce::KeyPress::isKeyCurrentlyDown (code); };

    manager.setFirstCommandTarget (this);
    manager.registerAllCommandsForTarget (this);
    if (auto* app = juce::JUCEApplication::getInstance())
        manager.registerAllCommandsForTarget (app); // quit
    menus = std::make_unique<Menus> (*this);
    localization.addListener (this);
    juce::Desktop::getInstance().addFocusChangeListener (this);
}

CommandRegistry::~CommandRegistry()
{
    juce::Desktop::getInstance().removeFocusChangeListener (this);
    localization.removeListener (this);
    unhookFocusTarget();
    for (auto& window : windows)
        if (window != nullptr)
            window->removeKeyListener (listener.get());
    menus.reset();
    manager.setFirstCommandTarget (nullptr);
}

void CommandRegistry::attachTo (juce::Component& window)
{
    if (isAttachedWindow (&window))
        return;
    windows.emplace_back (&window);
    window.addKeyListener (listener.get());
}

void CommandRegistry::detachFrom (juce::Component& window)
{
    if (focusTarget != nullptr && focusTarget->getTopLevelComponent() == &window)
        unhookFocusTarget();
    window.removeKeyListener (listener.get());
    windows.erase (std::remove_if (windows.begin(),
                                   windows.end(),
                                   [&] (const auto& w) { return w == nullptr || w.getComponent() == &window; }),
                   windows.end());
}

bool CommandRegistry::isAttachedWindow (const juce::Component* component) const
{
    return std::any_of (windows.begin(), windows.end(), [&] (const auto& w) {
        return w != nullptr && w.getComponent() == component;
    });
}

bool CommandRegistry::keyPressed (const juce::KeyPress& key, juce::Component* origin)
{
    // While typing only command-key shortcuts act (like menu key equivalents);
    // plain keys belong to the text.
    const auto typing = isInsideTextEditor (origin) || isInsideTextEditor (juce::Component::getCurrentlyFocusedComponent());
    // Swift PlaybackShortcuts also stand aside while a sheet is attached.
    if ((typing || handler.commandState().sheetPresented) && ! key.getModifiers().isCommandDown())
        return false;

    if (isPlainSpace (key))
    {
        // Auto-repeat while Space is held: swallow it instead of toggling again.
        if (spaceHeld)
            return true;
        spaceHeld = true;
    }

    const auto command = manager.getKeyMappings()->findCommandForKeyPress (key);
    if (command == 0)
        return false;

    juce::ApplicationCommandInfo info (command);
    getCommandInfo (command, info);
    if ((info.flags & juce::ApplicationCommandInfo::isDisabled) != 0)
        return false; // like a disabled menu item: the key goes on to the components

    InvocationInfo invocation (command);
    invocation.invocationMethod = InvocationInfo::fromKeyPress;
    invocation.keyPress = key;
    invocation.isKeyDown = true;
    invocation.originatingComponent = origin;
    return manager.invoke (invocation, false);
}

void CommandRegistry::keyStateChanged (bool, juce::Component*)
{
    if (spaceHeld && ! isKeyDown (juce::KeyPress::spaceKey))
        spaceHeld = false;
}

void CommandRegistry::focusChanged (juce::Component* focused)
{
    unhookFocusTarget();
    spaceHeld = false;
    if (focused == nullptr || isInsideTextEditor (focused) || isAttachedWindow (focused)
        || ! isAttachedWindow (focused->getTopLevelComponent()))
        return;
    focusTarget = focused;
    focused->addKeyListener (listener.get());
}

void CommandRegistry::unhookFocusTarget()
{
    if (focusTarget != nullptr)
        focusTarget->removeKeyListener (listener.get());
    focusTarget = nullptr;
}

void CommandRegistry::globalFocusChanged (juce::Component* focused) { focusChanged (focused); }

void CommandRegistry::stateChanged()
{
    manager.commandStatusChanged();
    menus->menuItemsChanged();
}

void CommandRegistry::languageChanged() { stateChanged(); }

juce::String CommandRegistry::tr (const char* key) const
{
    return localization.translate (juce::String::fromUTF8 (key));
}

juce::MenuBarModel& CommandRegistry::menuBar() { return *menus; }

juce::ApplicationCommandTarget* CommandRegistry::getNextCommandTarget()
{
    // Unhandled commands (quit) go on to the application.
    return juce::JUCEApplication::getInstance();
}

void CommandRegistry::getAllCommands (juce::Array<juce::CommandID>& commands)
{
    commands.addArray (allCommandIds, (int) std::size (allCommandIds));
}

void CommandRegistry::getCommandInfo (juce::CommandID commandID, juce::ApplicationCommandInfo& result)
{
    const auto state = handler.commandState();
    const auto command = juce::ModifierKeys::commandModifier;
    const auto commandShift = juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier;
    const juce::ModifierKeys none;
    const auto file = tr ("File");
    const auto playback = tr ("Playback");

    auto set = [&] (const juce::String& name, const juce::String& category, bool enabled, int key, juce::ModifierKeys mods) {
        result.setInfo (name, name, category, 0);
        result.setActive (enabled);
        result.defaultKeypresses.clear();
        result.addDefaultKeypress (key, mods);
    };

    switch (commandID)
    {
        case importAudio: set (tr ("Import Audio…"), file, true, 'o', command); break;
        case importFromWeb: set (tr ("Import from Web Address…"), file, true, 'o', commandShift); break;
        case showSettings: set (tr ("Settings…"), file, true, ',', command); break;
        case playPause: set (tr ("Play / Pause"), playback, state.songLoaded, juce::KeyPress::spaceKey, none); break;
        case stop: set (tr ("Stop"), playback, state.songLoaded, '.', command); break;
        case back5Seconds: set (tr ("Back 5 Seconds"), playback, state.songLoaded, juce::KeyPress::leftKey, none); break;
        case forward5Seconds:
            set (tr ("Forward 5 Seconds"), playback, state.songLoaded, juce::KeyPress::rightKey, none);
            break;
        case setLoopStart: set (tr ("Set Loop Start"), playback, state.songLoaded, '[', none); break;
        case setLoopEnd: set (tr ("Set Loop End"), playback, state.songLoaded, ']', none); break;
        case clearLoop: set (tr ("Clear Loop"), playback, state.hasLoop, '\\', none); break;
        case slower: set (tr ("Slower"), playback, state.songLoaded, '-', none); break;
        case faster: set (tr ("Faster"), playback, state.songLoaded, '=', none); break;
        case toggleMetronome: set (tr ("Metronome On/Off"), playback, state.hasAnalysis, 'k', none); break;
        case tapTempo: set (tr ("Tap Tempo"), playback, state.hasAnalysis, 't', none); break;
        case setBeatOne: set (tr ("Set Beat 1 at Playhead"), playback, state.hasAnalysis, 'b', none); break;
        case toggleRecording:
            set (state.isRecording ? tr ("Stop Recording") : tr ("Record"),
                 playback,
                 state.isRecording || ! state.recordingBlocked,
                 'r',
                 none);
            break;
        case toggleFocusMode:
            set (state.focusMode ? tr ("Show Library") : tr ("Focus Mode"),
                 playback,
                 state.focusMode || state.canEnterFocusMode,
                 'f',
                 commandShift);
            break;
        case showGuitarPanel: set (tr ("Show Guitar Panel"), playback, true, 'g', commandShift); break;
        default: break;
    }
}

bool CommandRegistry::perform (const InvocationInfo& info)
{
    if (std::find (std::begin (allCommandIds), std::end (allCommandIds), info.commandID) == std::end (allCommandIds))
        return false;
    handler.performCommand (info.commandID);
    return true;
}
} // namespace gc::gui

#pragma once

#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace gc::gui
{
/** Command ids of the app menus and shortcuts (port of AppCommands). */
enum CommandIds : juce::CommandID
{
    importAudio = 0x2001,
    importFromWeb,
    showSettings,

    playPause = 0x2101,
    stop,
    back5Seconds,
    forward5Seconds,
    setLoopStart,
    setLoopEnd,
    clearLoop,
    slower,
    faster,
    toggleMetronome,
    tapTempo,
    setBeatOne,
    toggleRecording,
    toggleFocusMode,
    showGuitarPanel
};

/** What the menus need to know to enable and label commands. */
struct CommandState
{
    bool songLoaded = false;
    bool hasLoop = false;
    bool hasAnalysis = false;
    bool isRecording = false;
    /** StudioModel.recordingBlockReason != nil. */
    bool recordingBlocked = true;
    bool focusMode = false;
    /** A loaded song that is also selected, statistics not shown. */
    bool canEnterFocusMode = false;
    /** An in-window sheet (song info, web import, lyrics editor) is open. */
    bool sheetPresented = false;
};

/** The app side of the commands (AppController glue from WP13 on). */
class CommandHandler
{
public:
    virtual ~CommandHandler() = default;
    virtual CommandState commandState() const = 0;
    virtual void performCommand (juce::CommandID command) = 0;
};

/** All app commands: names (translated), default keys, enablement, menus and
    the shortcut dispatch.

    Shortcuts behave like the Swift app's PlaybackShortcuts monitor: in an
    attached window they get the first chance at a key, before the focused
    component (a list does not eat the arrows), unless a TextEditor has focus,
    so typing is never intercepted. Holding Space does not toggle playback
    repeatedly. Cmd on macOS is Ctrl on Windows and Linux
    (ModifierKeys::commandModifier). */
class CommandRegistry final : public juce::ApplicationCommandTarget,
                              private gc::Localization::Listener,
                              private juce::FocusChangeListener
{
public:
    /** @param isKeyDown key state query (default KeyPress::isKeyCurrentlyDown); injectable for tests. */
    CommandRegistry (CommandHandler& handler,
                     gc::Localization& localization = gc::Localization::shared(),
                     std::function<bool (int keyCode)> isKeyDown = {});
    ~CommandRegistry() override;

    juce::ApplicationCommandManager& commandManager() { return manager; }

    /** Routes the window's keys through the shortcuts (and focus changes inside it). */
    void attachTo (juce::Component& window);
    void detachFrom (juce::Component& window);

    /** The key dispatch used by the attached listener; `origin` is the component
        whose listener saw the key. Returns true when the key was used. */
    bool keyPressed (const juce::KeyPress& key, juce::Component* origin);
    void keyStateChanged (bool isKeyDown, juce::Component* origin);

    /** Hooks the shortcuts in front of the newly focused component. */
    void focusChanged (juce::Component* focused);
    /** The focused component the shortcuts currently sit in front of (tests). */
    juce::Component* shortcutFocusTarget() const { return focusTarget.getComponent(); }

    /** Call when the handler's state changed, so menus relabel and re-enable. */
    void stateChanged();

    /** File / Playback menus (macOS main menu, or the in-window bar elsewhere). */
    juce::MenuBarModel& menuBar();

    // ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override;
    void getAllCommands (juce::Array<juce::CommandID>& commands) override;
    void getCommandInfo (juce::CommandID commandID, juce::ApplicationCommandInfo& result) override;
    bool perform (const InvocationInfo& info) override;

private:
    class ShortcutListener;
    class Menus;

    void languageChanged() override;
    void globalFocusChanged (juce::Component* focused) override;
    bool isAttachedWindow (const juce::Component* component) const;
    void unhookFocusTarget();
    /** Translates with this registry's Localization (checked like gc::tr). */
    juce::String tr (const char* key) const;

    CommandHandler& handler;
    gc::Localization& localization;
    std::function<bool (int)> isKeyDown;
    juce::ApplicationCommandManager manager;
    std::unique_ptr<ShortcutListener> listener;
    std::unique_ptr<Menus> menus;
    std::vector<juce::Component::SafePointer<juce::Component>> windows;
    juce::Component::SafePointer<juce::Component> focusTarget;
    bool spaceHeld = false;

    JUCE_DECLARE_NON_COPYABLE (CommandRegistry)
};
} // namespace gc::gui

#include "gc/gui/AppControllerCommands.h"

namespace gc::gui
{
namespace
{
    bool sameState (const CommandState& a, const CommandState& b)
    {
        return a.songLoaded == b.songLoaded && a.hasLoop == b.hasLoop && a.hasAnalysis == b.hasAnalysis
               && a.isRecording == b.isRecording && a.recordingBlocked == b.recordingBlocked && a.focusMode == b.focusMode && a.sheetPresented == b.sheetPresented
               && a.canEnterFocusMode == b.canEnterFocusMode;
    }
} // namespace

AppControllerCommands::AppControllerCommands (app::AppController& controller) : app (controller)
{
    lastState = commandState();
    app.addListener (this);
}

AppControllerCommands::~AppControllerCommands() { app.removeListener (this); }

void AppControllerCommands::attach (CommandRegistry& registry)
{
    onCommandStateChanged = [&registry] { registry.stateChanged(); };
}

CommandState AppControllerCommands::commandState() const
{
    CommandState state;
    const auto& loaded = app.loadedSongID();
    state.songLoaded = loaded.has_value();
    state.hasLoop = app.loop().has_value();
    state.hasAnalysis = app.analysis().has_value();
    state.isRecording = app.studioHooks().isRecording();
    state.recordingBlocked = app.studioHooks().isRecordingBlocked();
    state.focusMode = app.focusMode();
    state.canEnterFocusMode = loaded.has_value() && loaded == app.selectedSongID() && ! app.showStatistics();
    state.sheetPresented = app.editingInfoID().has_value() || app.isURLImportPresented() || app.editingLyrics();
    return state;
}

void AppControllerCommands::performCommand (juce::CommandID command)
{
    switch (command)
    {
        case importAudio:
            if (onImportAudio)
                onImportAudio();
            break;
        case importFromWeb:
            app.setURLImportPresented (true);
            if (onImportFromWeb)
                onImportFromWeb();
            break;
        case showSettings:
            if (onShowSettings)
                onShowSettings();
            break;
        case playPause: app.togglePlayback(); break;
        case stop: app.stopPlayback(); break;
        case back5Seconds: app.seek (app.currentTime() - 5); break;
        case forward5Seconds: app.seek (app.currentTime() + 5); break;
        case setLoopStart: app.markLoopStart(); break;
        case setLoopEnd: app.markLoopEnd(); break;
        case clearLoop: app.setLoop (std::nullopt); break;
        case slower: app.setRate (app.practice().rate - 0.05f); break;
        case faster: app.setRate (app.practice().rate + 0.05f); break;
        case toggleMetronome: app.setMetronome (! app.practice().metronome); break;
        case tapTempo: app.tap(); break;
        case setBeatOne: app.setBeatOneAtPlayhead(); break;
        case toggleRecording: app.studioHooks().toggleRecording(); break;
        case toggleFocusMode: app.setFocusMode (! app.focusMode()); break;
        case showGuitarPanel: // opens the window or brings it forward (Swift openWindow); never closes it
            app.setShowGuitarPanel (true);
            if (onShowGuitarPanel)
                onShowGuitarPanel();
            break;
        default: break;
    }
}

void AppControllerCommands::appControllerChanged()
{
    const auto state = commandState();
    if (sameState (state, lastState))
        return;
    lastState = state;
    if (onCommandStateChanged)
        onCommandStateChanged();
}
} // namespace gc::gui

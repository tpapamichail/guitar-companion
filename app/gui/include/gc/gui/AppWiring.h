#pragma once

#include "gc/app/AppController.h"
#include "gc/hosting/AudioHost.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** AppController's audio output on top of the audio host: a loaded song
    re-opens the device at the song's sample rate (keeps unity playback
    bit-exact); unloading keeps the device as it is. */
class AudioHostOutput final : public app::AudioOutput
{
public:
    explicit AudioHostOutput (hosting::AudioHost& host) : audioHost (host) {}

    void songLoaded (double sampleRate) override;
    void songUnloaded() override {}

    /** The last device error (empty when the rate was applied). */
    const juce::String& lastError() const { return error; }

private:
    hosting::AudioHost& audioHost;
    juce::String error;
};

/** Whether a launch with these arguments may run next to another instance:
    plug-in scan children (`--gc-scan-plugin`) and debug-automation runs must
    not be forwarded to the running app. */
bool allowsAnotherInstance (const juce::StringArray& arguments);

/** The worker factory of the app: WorkerLocator::launch with the running app's
    context → a ClientConnection; nullptr when no interpreter is configured. */
app::AppControllerOptions::WorkerFactory makeWorkerFactory (const AppPaths& paths);
} // namespace gc::gui

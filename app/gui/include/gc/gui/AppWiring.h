#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/DebugFlags.h"
#include "gc/gui/detail/ViewSlots.h"
#include "gc/gui/platform/MicrophonePermission.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Whether a launch with these arguments may run next to another instance:
    plug-in scan children (`--gc-scan-plugin`) and debug-automation runs must
    not be forwarded to the running app. */
bool allowsAnotherInstance (const juce::StringArray& arguments);

/** The worker factory of the app: WorkerLocator::launch with the running app's
    context → a ClientConnection; nullptr when no interpreter is configured. */
app::AppControllerOptions::WorkerFactory makeWorkerFactory (const AppPaths& paths);

/** The StudioController requestMicrophone hook for this launch: the OS
    permission request (platform::requestMicrophoneAccess). Unattended debug
    automation runs (debug root plus shortcut test, import or snapshots, in
    GC_DEBUG_AUTOMATION builds) answer granted at once instead: the system
    prompt would take the key window from the run and no one answers it. */
std::function<void (std::function<void (bool granted)>)>
    makeMicrophoneRequest (const DebugFlags& flags,
                           platform::MicrophoneAccessSystem system = platform::systemMicrophoneAccess());

class CommandRegistry;
class StudioRuntime;

/** The views of WP15/WP16/WP17 in the library shell's mount points:
    practice = PracticeView with PracticeDisplay inside, mixer, transport bar
    (through `commands` when given), statistics, the lyrics editor sheet and,
    with a studio runtime, the takes (with the record button) and the guitar
    window. Practice and mixer follow their preferred height for the width. */
ViewSlots makeAppViewSlots (CommandRegistry* commands, StudioRuntime* studio, std::function<void()> showSettings);
} // namespace gc::gui

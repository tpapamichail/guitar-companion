#pragma once

#include "gc/gui/studio/StudioRuntime.h"
#include "gc/studio/RigSettings.h"

#include <optional>

namespace gc::gui::platform
{
/** Makes the Swift app's Audio Unit (the imported `rigSettings.plugin`) the
    studio's plug-in: resolves it through the runtime's catalog — scanning
    just that Audio Unit, out of process and blocking, when the cache does not
    know it — then saves it as `pluginID` (StudioController::loadPlugin) and
    refreshes the studio's plug-in list. Called once, right after the import.
    @returns the reference, or nothing when the Audio Unit is not installed. */
std::optional<PluginReference> adoptLegacyPlugin (const AudioUnitTriple& triple, StudioRuntime& runtime);
} // namespace gc::gui::platform

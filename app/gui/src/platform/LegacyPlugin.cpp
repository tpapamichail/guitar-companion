#include "gc/gui/platform/LegacyPlugin.h"

#include "gc/gui/platform/SwiftPreferences.h"

namespace gc::gui::platform
{
std::optional<PluginReference> adoptLegacyPlugin (const AudioUnitTriple& triple, StudioRuntime& runtime)
{
    auto& catalog = runtime.pluginCatalog();
    const auto reference = resolveLegacyPlugin (
        triple,
        [&catalog] (const AudioUnitTriple& wanted) -> std::optional<PluginReference> {
            if (const auto description = catalog.find (wanted))
                return hosting::PluginCatalog::reference (*description);
            return std::nullopt;
        },
        [&catalog] (const juce::String& identifier) { catalog.scanFile ("AudioUnit", identifier); });
    if (! reference)
        return std::nullopt;
    auto& studio = runtime.studio();
    studio.refreshDevices(); // the plug-in list now holds the scanned Audio Unit
    studio.loadPlugin (reference);
    return reference;
}
} // namespace gc::gui::platform

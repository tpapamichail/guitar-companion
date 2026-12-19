#include "gc/gui/platform/NativeText.h"

namespace gc::gui::platform
{
#if ! JUCE_MAC
std::optional<float> nativeSystemFontWidth (const juce::String&, float, int) { return std::nullopt; }
#endif
} // namespace gc::gui::platform

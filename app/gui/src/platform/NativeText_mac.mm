#include "gc/gui/platform/NativeText.h"

#import <AppKit/AppKit.h>

namespace gc::gui::platform
{
std::optional<float> nativeSystemFontWidth (const juce::String& text, float points, int weight)
{
    @autoreleasepool
    {
        const NSFontWeight weights[] = { NSFontWeightRegular, NSFontWeightMedium, NSFontWeightSemibold, NSFontWeightBold };
        auto* font = [NSFont systemFontOfSize: (CGFloat) points weight: weights[juce::jlimit (0, 3, weight)]];
        auto* string = [NSString stringWithUTF8String: text.toRawUTF8()];
        const auto size = [string sizeWithAttributes: @{ NSFontAttributeName: font }];
        return (float) size.width;
    }
}
} // namespace gc::gui::platform

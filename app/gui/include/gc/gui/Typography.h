#pragma once

#include <juce_graphics/juce_graphics.h>

namespace gc::gui
{
/** SwiftUI's text styles (`.font(.body)` etc.). */
enum class TextStyle
{
    largeTitle,
    title,
    title2,
    title3,
    headline,
    subheadline,
    body,
    callout,
    footnote,
    caption,
    caption2
};

enum class FontWeight
{
    regular,
    medium,
    semibold,
    bold
};

/** The app's one font service: the OS's UI typeface (SF Pro on macOS, Segoe UI
    on Windows, the fontconfig default on Linux) and the SwiftUI text styles as a
    point scale. Views take every font from here. */
namespace Typography
{
    struct Spec
    {
        float points;
        FontWeight weight;
    };

    /** macOS sizes and weights of a text style (Apple HIG, macOS type sizes). */
    Spec spec (TextStyle style);

    enum class Platform
    {
        mac,
        windows,
        freedesktop
    };

    /** The UI family for `platform`, given the installed families and (Linux)
        the fontconfig default sans family. */
    juce::String preferredFamily (Platform platform, const juce::StringArray& installed, const juce::String& systemDefault);

    /** The family resolved for this OS (cached). */
    const juce::String& uiFamily();

    /** The typeface style name of a weight ("Regular", "Medium", "Semibold", "Bold"). */
    juce::String styleName (FontWeight weight);

    /** The UI font of a text style, optionally with another weight. */
    juce::Font font (TextStyle style);
    juce::Font font (TextStyle style, FontWeight weight);
    /** The UI font at any point size. */
    juce::Font font (float points, FontWeight weight = FontWeight::regular);
} // namespace Typography
} // namespace gc::gui

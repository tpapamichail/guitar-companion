#include "gc/gui/Typography.h"

#include "gc/gui/platform/NativeText.h"

#include <map>
#include <mutex>

#if JUCE_LINUX || JUCE_BSD
 #if __has_include(<fontconfig/fontconfig.h>)
  #include <fontconfig/fontconfig.h>
  #define GC_HAS_FONTCONFIG 1
 #endif
#endif

namespace gc::gui::Typography
{
Spec spec (TextStyle style)
{
    switch (style)
    {
        case TextStyle::largeTitle: return { 26.0f, FontWeight::regular };
        case TextStyle::title: return { 22.0f, FontWeight::regular };
        case TextStyle::title2: return { 17.0f, FontWeight::regular };
        case TextStyle::title3: return { 15.0f, FontWeight::regular };
        case TextStyle::headline: return { 13.0f, FontWeight::bold };
        case TextStyle::subheadline: return { 11.0f, FontWeight::regular };
        case TextStyle::body: return { 13.0f, FontWeight::regular };
        case TextStyle::callout: return { 12.0f, FontWeight::regular };
        case TextStyle::footnote: return { 10.0f, FontWeight::regular };
        case TextStyle::caption: return { 10.0f, FontWeight::regular };
        case TextStyle::caption2: return { 10.0f, FontWeight::medium };
    }
    return { 13.0f, FontWeight::regular };
}

juce::String preferredFamily (Platform platform, const juce::StringArray& installed, const juce::String& systemDefault)
{
    const auto firstInstalled = [&] (std::initializer_list<const char*> names) -> juce::String {
        for (auto* name : names)
            if (installed.contains (name, true))
                return name;
        return {};
    };
    switch (platform)
    {
        case Platform::mac:
            // The hidden system UI family: CoreText resolves it (and its weights)
            // to SF Pro; "SF Pro" by name only exists when installed by hand.
            return ".AppleSystemUIFont";
        case Platform::windows:
            if (auto name = firstInstalled ({ "Segoe UI Variable Text", "Segoe UI Variable" }); name.isNotEmpty())
                return name;
            return "Segoe UI";
        case Platform::freedesktop:
            if (systemDefault.isNotEmpty() && installed.contains (systemDefault, true))
                return systemDefault;
            if (auto name = firstInstalled ({ "Noto Sans", "Cantarell", "DejaVu Sans" }); name.isNotEmpty())
                return name;
            return juce::Font::getDefaultSansSerifFontName();
    }
    return juce::Font::getDefaultSansSerifFontName();
}

namespace
{
    /** Linux: the family fontconfig picks for "sans-serif" (the desktop's UI font). */
    juce::String fontconfigDefaultSans()
    {
#if GC_HAS_FONTCONFIG
        juce::String family;
        if (auto* pattern = FcNameParse (reinterpret_cast<const FcChar8*> ("sans-serif")))
        {
            FcConfigSubstitute (nullptr, pattern, FcMatchPattern);
            FcDefaultSubstitute (pattern);
            FcResult result = FcResultNoMatch;
            if (auto* match = FcFontMatch (nullptr, pattern, &result))
            {
                FcChar8* name = nullptr;
                if (FcPatternGetString (match, FC_FAMILY, 0, &name) == FcResultMatch && name != nullptr)
                    family = juce::String::fromUTF8 (reinterpret_cast<const char*> (name));
                FcPatternDestroy (match);
            }
            FcPatternDestroy (pattern);
        }
        return family;
#else
        return {};
#endif
    }

    Platform currentPlatform()
    {
#if JUCE_MAC
        return Platform::mac;
#elif JUCE_WINDOWS
        return Platform::windows;
#else
        return Platform::freedesktop;
#endif
    }
} // namespace

const juce::String& uiFamily()
{
    static const juce::String family = [] {
        const auto platform = currentPlatform();
        if (platform == Platform::mac)
            return preferredFamily (platform, {}, {});
        return preferredFamily (platform, juce::Font::findAllTypefaceNames(),
                                platform == Platform::freedesktop ? fontconfigDefaultSans() : juce::String());
    }();
    return family;
}

juce::String styleName (FontWeight weight)
{
    switch (weight)
    {
        case FontWeight::regular: return "Regular";
        case FontWeight::medium: return "Medium";
        case FontWeight::semibold: return "Semibold";
        case FontWeight::bold: return "Bold";
    }
    return "Regular";
}

juce::Font font (TextStyle style) { return font (style, spec (style).weight); }

juce::Font font (TextStyle style, FontWeight weight) { return font (spec (style).points, weight); }

namespace
{
    /** JUCE shapes the system font without AppKit's size-specific tracking (SF's
        `trak` table), so text runs wider or narrower than in the Swift app. The
        difference, measured once per size and weight against AppKit on a
        sample, becomes the font's kerning factor (0 where there is no native
        reference). */
    float trackingFor (float points, FontWeight weight, const juce::FontOptions& options)
    {
        static std::mutex mutex;
        static std::map<std::pair<int, int>, float> cache;
        const auto key = std::make_pair (juce::roundToInt (points * 4.0f), static_cast<int> (weight));
        const std::scoped_lock lock (mutex);
        if (const auto found = cache.find (key); found != cache.end())
            return found->second;

        float tracking = 0.0f;
        static const juce::String sample ("The quick brown fox jumps over the lazy dog 0123456789");
        if (const auto native = platform::nativeSystemFontWidth (sample, points, static_cast<int> (weight)))
        {
            const juce::Font plain (options);
            const auto width = juce::GlyphArrangement::getStringWidth (plain, sample);
            tracking = (*native - width) / (static_cast<float> (sample.length()) * plain.getHeight());
        }
        cache.emplace (key, tracking);
        return tracking;
    }
} // namespace

juce::Font font (float points, FontWeight weight)
{
    const auto options = juce::FontOptions (uiFamily(), styleName (weight), 1.0f).withPointHeight (points);
    return juce::Font (options.withKerningFactor (trackingFor (points, weight, options)));
}
} // namespace gc::gui::Typography

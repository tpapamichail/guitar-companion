#pragma once

#include <juce_core/juce_core.h>

#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>

namespace gc
{
/** UI string translation (port of the Swift app's per-language bundles).

    English is the development language: keys are the English strings, so
    English needs no translation file and a missing translation shows the key.
    Translations are JUCE LocalisedStrings files (`app/resources/i18n/<code>.txt`,
    see scripts/convert-strings.py). Placeholders are positional: `{1}`, `{2}`…

    Not thread-safe: use it on the message thread. Listeners are called
    synchronously when the language changes, so open windows can relabel. */
class Localization
{
public:
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void languageChanged() = 0;
    };

    Localization();
    ~Localization();

    /** The instance used by gc::tr. */
    static Localization& shared();

    /** Registers (or replaces) the translations for a language code such as "el". */
    void addTranslations (const juce::String& languageCode, const juce::String& fileContents);
    bool hasTranslations (const juce::String& languageCode) const;

    /** Switches the active language ("en", "el"…); notifies listeners when it changes. */
    void setLanguage (const juce::String& languageCode);
    const juce::String& language() const { return activeLanguage; }

    juce::String translate (const juce::String& key) const;

    void addListener (Listener* listener);
    void removeListener (Listener* listener);

    /** "el-GR", "el_GR", "EL" → "el". */
    static juce::String primaryLanguage (const juce::String& languageCode);

private:
    std::map<juce::String, std::unique_ptr<juce::LocalisedStrings>> translations;
    juce::String activeLanguage { "en" };
    juce::ListenerList<Listener> listeners;

    JUCE_DECLARE_NON_COPYABLE (Localization)
};

/** Replaces `{1}`, `{2}`… with the arguments in one left-to-right pass.
    Placeholders without an argument stay as they are. */
juce::String substitute (const juce::String& text, std::initializer_list<juce::String> arguments);

namespace detail
{
template <typename T>
juce::String trArgument (const T& value)
{
    using Decayed = std::decay_t<T>;
    if constexpr (std::is_same_v<Decayed, juce::String>)
        return value;
    else if constexpr (std::is_same_v<Decayed, const char*> || std::is_same_v<Decayed, char*>
                       || std::is_array_v<T>)
        return juce::String::fromUTF8 (value);
    else if constexpr (std::is_same_v<Decayed, std::string> || std::is_same_v<Decayed, std::string_view>)
        return juce::String::fromUTF8 (value.data(), static_cast<int> (value.size()));
    else
        return juce::String (value);
}
} // namespace detail

/** Translates `key` with the shared Localization and substitutes the arguments.
    Numbers are formatted by juce::String; format them yourself for a fixed
    precision (`gc::tr ("In {1} s", juce::String (seconds, 1))`).
    Keys are checked against app/resources/i18n/el.txt by
    scripts/check-localization-juce.py, so pass string literals. */
template <typename... Args>
juce::String tr (const juce::String& key, const Args&... arguments)
{
    const auto translated = Localization::shared().translate (key);
    if constexpr (sizeof...(Args) == 0)
        return translated;
    else
        return substitute (translated, { detail::trArgument (arguments)... });
}

/** UTF-8 literal keys ("Import Audio…"). */
template <typename... Args>
juce::String tr (const char* utf8Key, const Args&... arguments)
{
    return tr (juce::String::fromUTF8 (utf8Key), arguments...);
}
} // namespace gc

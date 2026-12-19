// The shared UI language is global state (gc::tr reads Localization::shared()).
// Tests must not leak it: JuceTestListener calls resetSharedLocalization()
// before every test case, and tests that switch the language use
// ScopedLanguage so the change ends with the scope.
#pragma once

#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/support/Localization.h"

namespace gc::test
{
/** The state every test case starts from: the bundled translations (a test
    may have replaced them) and English. */
inline void resetSharedLocalization()
{
    auto& shared = Localization::shared();
    gui::loadBundledTranslations (shared);
    shared.setLanguage ("en");
}

/** Switches the shared language for one scope and restores the previous one,
    together with the bundled translations, even when a check fails. */
class ScopedLanguage
{
public:
    explicit ScopedLanguage (const juce::String& code)
    {
        gui::loadBundledTranslations (Localization::shared());
        Localization::shared().setLanguage (code);
    }

    ~ScopedLanguage()
    {
        gui::loadBundledTranslations (Localization::shared());
        Localization::shared().setLanguage (previous);
    }

private:
    juce::String previous = Localization::shared().language();

    JUCE_DECLARE_NON_COPYABLE (ScopedLanguage)
};
} // namespace gc::test

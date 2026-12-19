// Helpers for the library and detail view tests: a recording Dialogs, child
// lookup by component id, synthetic mouse clicks and the shared language.
#pragma once

#include "../../app/AppControllerTestSupport.h"
#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/library/Dialogs.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace gc::test
{
/** Records every request; the test answers through the stored callbacks. */
class FakeDialogs final : public gui::Dialogs
{
public:
    struct Question
    {
        juce::String title, message;
        juce::StringArray buttons;
        std::function<void (int)> done;
    };

    std::vector<std::function<void (std::vector<juce::File>)>> audioRequests;
    std::vector<std::pair<juce::String, std::function<void (juce::File)>>> saveRequests, folderRequests;
    std::vector<Question> questions;

    void chooseAudioFiles (std::function<void (std::vector<juce::File>)> done) override
    {
        audioRequests.push_back (std::move (done));
    }
    void chooseSaveFile (const juce::String& name, std::function<void (juce::File)> done) override
    {
        saveRequests.emplace_back (name, std::move (done));
    }
    void chooseFolder (const juce::String& prompt, std::function<void (juce::File)> done) override
    {
        folderRequests.emplace_back (prompt, std::move (done));
    }
    void ask (const juce::String& title, const juce::String& message, const juce::StringArray& buttons,
              std::function<void (int)> done) override
    {
        questions.push_back ({ title, message, buttons, std::move (done) });
    }
};

template <typename T = juce::Component>
T* findChild (juce::Component& parent, const juce::String& componentID)
{
    for (auto* child : parent.getChildren())
    {
        if (child->getComponentID() == componentID)
            if (auto* found = dynamic_cast<T*> (child))
                return found;
        if (auto* found = findChild<T> (*child, componentID))
            return found;
    }
    return nullptr;
}

inline juce::MouseEvent mouseEvent (juce::Component& component, juce::Point<float> position,
                                    juce::ModifierKeys modifiers = {}, bool up = false)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), position, modifiers, 1.0f, 0.0f, 0.0f,
                             0.0f, 0.0f, &component, &component, now, position, now, up ? 1 : 0, false);
}

/** mouseDown + mouseUp on `component` at `position` (its own coordinates). */
inline void click (juce::Component& component, juce::Point<float> position, juce::ModifierKeys modifiers = {})
{
    const auto buttons = modifiers.withFlags (juce::ModifierKeys::leftButtonModifier);
    component.mouseDown (mouseEvent (component, position, buttons));
    component.mouseUp (mouseEvent (component, position, modifiers, true));
}

/** Replaces the editor's text like typing does (onTextChange runs now). */
inline void type (juce::TextEditor& editor, const juce::String& text)
{
    editor.setText (text, false);
    if (editor.onTextChange)
        editor.onTextChange();
}

/** Switches the shared Localization for one test and restores it. */
struct SharedLanguage
{
    juce::String previous = Localization::shared().language();
    explicit SharedLanguage (const juce::String& code)
    {
        gui::loadBundledTranslations (Localization::shared());
        Localization::shared().setLanguage (code);
    }
    ~SharedLanguage() { Localization::shared().setLanguage (previous); }
};

inline juce::StringArray strings (std::initializer_list<juce::String> items)
{
    juce::StringArray array;
    for (const auto& item : items)
        array.add (item);
    return array;
}

inline juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }

/** A model the fake worker offers, with a download size and conversion flag. */
inline worker::SeparationModel catalogModel (std::string id, SeparationMode mode, std::vector<StemKind> stems,
                                             std::vector<QualityTier> tiers, bool installed = true, int megabytes = 0)
{
    auto model = fakeModel (std::move (id), mode, std::move (stems), std::move (tiers));
    model.isInstalled = installed;
    model.approxDownloadMB = megabytes;
    return model;
}
/** Whether `editor`, rendered, draws its text in `colour`: at least a glyph's
    worth of pixels of exactly that colour (its text keeps the colour it was
    typed in after a theme switch unless the view re-applies it). */
inline bool rendersColour (juce::Component& editor, juce::Colour colour)
{
    const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f);
    int matches = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto pixel = image.getPixelAt (x, y);
            if (std::abs (pixel.getRed() - colour.getRed()) <= 2 && std::abs (pixel.getGreen() - colour.getGreen()) <= 2
                && std::abs (pixel.getBlue() - colour.getBlue()) <= 2)
                ++matches;
        }
    return matches >= 20;
}
} // namespace gc::test

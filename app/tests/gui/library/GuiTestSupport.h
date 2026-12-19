// Helpers for the library and detail view tests: a recording Dialogs, child
// lookup by component id, synthetic mouse clicks and the shared language.
#pragma once

#include "../../app/AppControllerTestSupport.h"
#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/library/Dialogs.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <functional>
#include <map>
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
/** Whether `editor`, rendered, draws its text in `colour` (its text keeps the
    colour it was typed in after a theme switch unless the view re-applies it).

    Rendered with JUCE's software renderer on every platform (Linux only has
    that one), and judged by how antialiased text is drawn: every text pixel is
    the background blended towards the text colour by the glyph's coverage.
    Thin strokes rarely reach full coverage, so exact-colour pixels are scarce
    and renderer-dependent. Instead:
      - the ink pixel farthest from the background must be (nearly) `colour`,
        so text of any other colour (e.g. the previous theme's) fails, and
      - at least a glyph's worth of pixels must be at least half-way from the
        background towards `colour` along that blend line. */
inline bool rendersColour (juce::Component& editor, juce::Colour colour)
{
    juce::Image image (juce::Image::ARGB, editor.getWidth(), editor.getHeight(), true, juce::SoftwareImageType());
    {
        juce::Graphics g (image);
        editor.paintEntireComponent (g, true);
    }
    // Leave out the outline drawn along the edges.
    const auto area = image.getBounds().reduced (3);
    if (area.isEmpty())
        return false;

    std::map<juce::uint32, int> counts;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
            ++counts[image.getPixelAt (x, y).getARGB()];
    const auto background = juce::Colour (
        std::max_element (counts.begin(), counts.end(), [] (auto& a, auto& b) { return a.second < b.second; })->first);

    const auto channels = [] (juce::Colour c) {
        return std::array<float, 3> { float (c.getRed()), float (c.getGreen()), float (c.getBlue()) };
    };
    const auto bg = channels (background);
    // Translucent text (AppKit's label colours) shows blended over the background.
    const auto target = channels (background.overlaidWith (colour));
    std::array<float, 3> towards {};
    float length2 = 0.0f;
    for (size_t i = 0; i < 3; ++i)
    {
        towards[i] = target[i] - bg[i];
        length2 += towards[i] * towards[i];
    }
    if (length2 < 400.0f) // text this close to the background could not be told apart
        return false;

    float farthest = 0.0f;
    juce::Colour farthestPixel = background;
    int inked = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            const auto pixel = image.getPixelAt (x, y);
            const auto p = channels (pixel);
            float distance2 = 0.0f, dot = 0.0f;
            for (size_t i = 0; i < 3; ++i)
            {
                distance2 += (p[i] - bg[i]) * (p[i] - bg[i]);
                dot += (p[i] - bg[i]) * towards[i];
            }
            if (distance2 > farthest)
            {
                farthest = distance2;
                farthestPixel = pixel;
            }
            const auto coverage = dot / length2;
            float off2 = 0.0f;
            for (size_t i = 0; i < 3; ++i)
            {
                const auto off = p[i] - bg[i] - coverage * towards[i];
                off2 += off * off;
            }
            if (coverage >= 0.5f && coverage <= 1.1f && off2 <= 0.01f * length2 + 36.0f)
                ++inked;
        }
    const auto close = [] (juce::Colour a, juce::Colour b) {
        return std::abs (a.getRed() - b.getRed()) <= 8 && std::abs (a.getGreen() - b.getGreen()) <= 8
               && std::abs (a.getBlue() - b.getBlue()) <= 8;
    };
    return close (farthestPixel, background.overlaidWith (colour)) && inked >= 20;
}
} // namespace gc::test

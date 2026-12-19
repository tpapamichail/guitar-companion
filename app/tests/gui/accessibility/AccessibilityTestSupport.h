// Screen-reader checks: put a component on the desktop (JUCE only creates
// accessibility handlers for components with a native peer) and query what a
// screen reader would announce.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <vector>

namespace gc::test
{
/** Keeps `component` on the desktop (an invisible, unfocused native window)
    for the scope, so `getAccessibilityHandler()` returns a handler. */
class OnDesktop
{
public:
    explicit OnDesktop (juce::Component& c) : component (c)
    {
        if (component.getWidth() == 0 || component.getHeight() == 0)
            component.setSize (900, 700);
        component.addToDesktop (0);
    }
    ~OnDesktop() { component.removeFromDesktop(); }

private:
    juce::Component& component;
    JUCE_DECLARE_NON_COPYABLE (OnDesktop)
};

/** The handler a screen reader talks to (the component must be on the desktop). */
inline juce::AccessibilityHandler& handler (juce::Component& component)
{
    auto* h = component.getAccessibilityHandler();
    if (h == nullptr)
        throw std::runtime_error (std::string ("no accessibility handler for ") + typeid (component).name());
    return *h;
}

inline juce::String title (juce::Component& c) { return handler (c).getTitle(); }
inline juce::String description (juce::Component& c) { return handler (c).getDescription(); }
inline juce::String help (juce::Component& c) { return handler (c).getHelp(); }
inline juce::AccessibilityRole role (juce::Component& c) { return handler (c).getRole(); }
/** The value text announced (empty when the handler has no value interface). */
inline juce::String value (juce::Component& c)
{
    auto* v = handler (c).getValueInterface();
    return v != nullptr ? v->getCurrentValueAsString() : juce::String();
}

/** Every visible, accessible control under `root` that a screen reader would
    announce without a name (buttons, toggles, sliders, combo boxes, text
    fields): "<type> id=<componentID> in <parent ids>". */
inline std::vector<std::string> unnamedControls (juce::Component& root)
{
    std::vector<std::string> unnamed;
    std::function<void (juce::Component&)> visit = [&] (juce::Component& c) {
        // The root itself may be hidden: on the desktop it is an invisible window.
        if ((&c != &root && ! c.isVisible()) || ! c.isAccessible())
            return;
        if (auto* h = c.getAccessibilityHandler())
        {
            using R = juce::AccessibilityRole;
            const auto r = h->getRole();
            const bool control = r == R::button || r == R::toggleButton || r == R::radioButton || r == R::slider
                                 || r == R::comboBox || r == R::editableText || r == R::hyperlink;
            // A JUCE button without text or title is announced by its name,
            // which here is the component id ("save"): no name for a user.
            const auto name = h->getTitle().trim();
            const bool identifier = name.isNotEmpty() && juce::CharacterFunctions::isLowerCase (name[0])
                                    && name.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")
                                    && (name == c.getComponentID() || name == c.getName());
            // "⇅", "•••": a symbol is no name either.
            bool letters = false;
            for (auto ch : name)
                letters = letters || (ch < 128 && juce::CharacterFunctions::isLetter (ch))
                          || (ch >= 0x0370 && ch <= 0x03ff) || (ch >= 0x1f00 && ch <= 0x1fff); // Greek
            if (control && ! h->isIgnored() && (! letters || identifier))
            {
                juce::String path;
                for (auto* p = c.getParentComponent(); p != nullptr; p = p->getParentComponent())
                    path << "/" << (p->getComponentID().isNotEmpty() ? p->getComponentID() : juce::String (typeid (*p).name()));
                unnamed.push_back ((juce::String (typeid (c).name()) + " '" + name + "' id=" + c.getComponentID() + " in " + path).toStdString());
            }
        }
        for (auto* child : c.getChildren())
            visit (*child);
    };
    visit (root);
    return unnamed;
}
} // namespace gc::test

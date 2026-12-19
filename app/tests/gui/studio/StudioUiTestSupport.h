// Finding and clicking child components in headless component tests.
#pragma once

#include <catch2/catch_test_macros.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::test
{
/** The descendant of `root` with this component id, or nullptr. */
inline juce::Component* findDescendant (juce::Component& root, const juce::String& id)
{
    if (root.getComponentID() == id)
        return &root;
    for (auto* c : root.getChildren())
        if (auto* found = findDescendant (*c, id))
            return found;
    return nullptr;
}

template <typename T>
T& child (juce::Component& root, const juce::String& id)
{
    auto* found = dynamic_cast<T*> (findDescendant (root, id));
    INFO ("component id: " << id);
    REQUIRE (found != nullptr);
    return *found;
}

/** A synchronous click (Button::triggerClick posts a message). */
inline void click (juce::Button& button)
{
    REQUIRE (button.isEnabled());
    if (button.getClickingTogglesState())
        button.setToggleState (! button.getToggleState(), juce::sendNotificationSync);
    else if (button.onClick)
        button.onClick();
}
} // namespace gc::test

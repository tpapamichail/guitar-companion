#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>

/* Screen-reader support for painted views (SwiftUI gave the Swift app labels,
   values and traits for free; JUCE needs AccessibilityHandlers). */
namespace gc::gui::accessibility
{
/** The handler of a painted view: its role and a read-only value text that is
    computed when the screen reader asks (so it never goes stale). Title,
    description and help come from the component as usual, unless `title`
    gives a title that follows the state (such as "Level" / "Clipping"). */
std::unique_ptr<juce::AccessibilityHandler> valueHandler (juce::Component& component, juce::AccessibilityRole role,
                                                          std::function<juce::String()> value,
                                                          std::function<juce::String()> title = {});

/** Tells a screen reader that `component`'s value changed (only while it is
    showing: hidden components have nothing to announce). */
void notifyValueChanged (juce::Component& component);

/** An invisible element over one part of a painted view (a lyric row, a chord
    panel, a loop handle, a statistics tile): it passes mouse clicks through and
    tells a screen reader its role, title, value, selection and actions. The
    owner positions it over the part and keeps its texts current. */
class Element final : public juce::Component
{
public:
    /** An adjustable value (a slider-like element): the range, the current
        value, how to set it and how to read it out. */
    struct Range
    {
        double minimum = 0, maximum = 1, interval = 0;
        std::function<double()> get;
        std::function<void (double)> set;
        std::function<juce::String (double)> text;
    };

    Element (const juce::String& componentID, juce::AccessibilityRole role);

    /** The value read out after the title. */
    void setValueText (const juce::String& text);
    juce::String valueText() const;
    /** Selectable with this selection (Swift `.isSelected` trait); nullopt: not selectable. */
    void setSelected (std::optional<bool> selected);
    /** The press action (a button-like element). */
    void setPressAction (std::function<void()> action);
    void setRange (std::optional<Range> range);
    bool hasRange() const { return range.has_value(); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    class Handler;

    juce::AccessibilityRole role;
    juce::String value;
    std::optional<bool> selected;
    std::function<void()> press;
    std::optional<Range> range;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Element)
};
} // namespace gc::gui::accessibility

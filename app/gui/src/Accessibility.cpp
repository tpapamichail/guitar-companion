#include "gc/gui/Accessibility.h"

namespace gc::gui::accessibility
{
namespace
{
class TextValue final : public juce::AccessibilityTextValueInterface
{
public:
    explicit TextValue (std::function<juce::String()> text) : get (std::move (text)) {}
    bool isReadOnly() const override { return true; }
    juce::String getCurrentValueAsString() const override { return get ? get() : juce::String(); }
    void setValueAsString (const juce::String&) override {}

private:
    std::function<juce::String()> get;
};

class RangedValue final : public juce::AccessibilityValueInterface
{
public:
    explicit RangedValue (const Element::Range& r) : range (r) {}
    bool isReadOnly() const override { return ! range.set; }
    double getCurrentValue() const override { return range.get ? range.get() : range.minimum; }
    juce::String getCurrentValueAsString() const override
    {
        return range.text ? range.text (getCurrentValue()) : juce::String (getCurrentValue());
    }
    void setValue (double newValue) override
    {
        if (range.set)
            range.set (juce::jlimit (range.minimum, range.maximum, newValue));
    }
    void setValueAsString (const juce::String& newValue) override { setValue (newValue.getDoubleValue()); }
    AccessibleValueRange getRange() const override { return { { range.minimum, range.maximum }, range.interval }; }

private:
    Element::Range range;
};
class TitledHandler final : public juce::AccessibilityHandler
{
public:
    TitledHandler (juce::Component& c, juce::AccessibilityRole role, std::function<juce::String()> value,
                   std::function<juce::String()> t)
        : juce::AccessibilityHandler (c, role, juce::AccessibilityActions(),
                                      Interfaces { std::make_unique<TextValue> (std::move (value)) }),
          title (std::move (t))
    {
    }

    juce::String getTitle() const override { return title ? title() : juce::AccessibilityHandler::getTitle(); }

private:
    std::function<juce::String()> title;
};
} // namespace

std::unique_ptr<juce::AccessibilityHandler> valueHandler (juce::Component& component, juce::AccessibilityRole role,
                                                          std::function<juce::String()> value,
                                                          std::function<juce::String()> title)
{
    return std::make_unique<TitledHandler> (component, role, std::move (value), std::move (title));
}

void notifyValueChanged (juce::Component& component)
{
    if (! component.isShowing())
        return;
    if (auto* handler = component.getAccessibilityHandler())
        handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
}

//==============================================================================
class Element::Handler final : public juce::AccessibilityHandler
{
public:
    Handler (Element& e, juce::AccessibilityActions actions, Interfaces interfaces)
        : juce::AccessibilityHandler (e, e.role, std::move (actions), std::move (interfaces)), element (e)
    {
    }

    juce::AccessibleState getCurrentState() const override
    {
        auto state = juce::AccessibilityHandler::getCurrentState();
        if (element.selected)
        {
            state = state.withSelectable();
            if (*element.selected)
                state = state.withSelected();
        }
        return state;
    }

private:
    Element& element;
};

Element::Element (const juce::String& componentID, juce::AccessibilityRole r) : role (r)
{
    setComponentID (componentID);
    setInterceptsMouseClicks (false, false);
    setWantsKeyboardFocus (false);
}

void Element::setValueText (const juce::String& text)
{
    if (text == value)
        return;
    value = text;
    notifyValueChanged (*this);
}

juce::String Element::valueText() const { return value; }

void Element::setSelected (std::optional<bool> newSelected)
{
    if (newSelected == selected)
        return;
    selected = newSelected;
    if (isShowing())
        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
}

void Element::setPressAction (std::function<void()> action)
{
    const bool had = press != nullptr;
    press = std::move (action);
    if (had != (press != nullptr))
        invalidateAccessibilityHandler();
}

void Element::setRange (std::optional<Range> newRange)
{
    range = std::move (newRange);
    invalidateAccessibilityHandler();
}

std::unique_ptr<juce::AccessibilityHandler> Element::createAccessibilityHandler()
{
    juce::AccessibilityActions actions;
    if (press)
        actions.addAction (juce::AccessibilityActionType::press, [this] {
            if (press)
                press();
        });
    std::unique_ptr<juce::AccessibilityValueInterface> valueInterface;
    if (range)
        valueInterface = std::make_unique<RangedValue> (*range);
    else
        valueInterface = std::make_unique<TextValue> ([this] { return value; });
    return std::make_unique<Handler> (*this, std::move (actions), juce::AccessibilityHandler::Interfaces { std::move (valueInterface) });
}
} // namespace gc::gui::accessibility

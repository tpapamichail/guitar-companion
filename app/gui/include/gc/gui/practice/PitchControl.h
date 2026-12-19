#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/practice/PracticeWidgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Transposition in semitones, −12…+12, tempo kept (Swift `PitchControl`):
    a stepper and "Reset" while transposed. */
class PitchControl final : public juce::Component
{
public:
    static constexpr int preferredHeight = 64;

    explicit PitchControl (app::AppController& controller);

    void refresh();
    int idealWidth() const;
    juce::String valueText() const { return value; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    app::AppController& app;
    juce::String value;
    practice::IconButton reset;
    practice::Stepper stepper { "pitch" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchControl)
};
} // namespace gc::gui

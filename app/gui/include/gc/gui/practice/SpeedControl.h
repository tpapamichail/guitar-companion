#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/practice/PracticeWidgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Playback speed 50–150 % in 5 % steps, pitch preserved (Swift `SpeedControl`).
    "Reset" appears while the speed is not 100 %. */
class SpeedControl final : public juce::Component
{
public:
    static constexpr int preferredHeight = 64;

    explicit SpeedControl (app::AppController& controller);

    void refresh();
    int idealWidth() const;
    juce::String valueText() const { return value; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    app::AppController& app;
    juce::String value;
    practice::IconButton reset;
    juce::Slider slider;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpeedControl)
};
} // namespace gc::gui

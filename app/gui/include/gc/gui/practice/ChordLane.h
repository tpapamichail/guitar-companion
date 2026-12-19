#pragma once

#include "gc/app/AppController.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Detected chords under the waveform (Swift `ChordLaneView`). "≈" marks low
    confidence; names follow the practice transposition. Click a chord to jump
    to its start. While the analysis runs it shows a progress note instead. */
class ChordLane final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ChordLane (app::AppController& controller);

    /** True while the analysis runs and there is nothing to show yet. */
    bool showsProgress() const;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    app::AppController& app;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordLane)
};
} // namespace gc::gui

#pragma once

#include "gc/app/AppController.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace gc::gui
{
/** The loaded song's waveform overview (Swift `WaveformView`): played and
    unplayed peaks, the beat grid, the A–B loop with its handles and the
    playhead. Click to seek; drag a range to loop; drag near an edge to move it.
    Repaint it from a UI timer while playing (`PracticeView` does). */
class WaveformView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WaveformView (app::AppController& controller);

    /** The loop being dragged, otherwise the controller's loop. */
    std::optional<LoopRegion> displayedRegion() const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    double duration() const;

    app::AppController& app;
    std::optional<LoopRegion> dragging;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};
} // namespace gc::gui

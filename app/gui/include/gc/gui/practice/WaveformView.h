#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/Accessibility.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace gc::gui
{
/** The loaded song's waveform overview (Swift `WaveformView`): played and
    unplayed peaks, the beat grid, the A–B loop with its handles and the
    playhead. Click to seek; drag a range to loop; drag near an edge to move it.
    Repaint it from a UI timer while playing (`PracticeView` does). */
class WaveformView final : public juce::Component,
                           public juce::SettableTooltipClient,
                           private app::AppController::Listener,
                           private gc::Localization::Listener
{
public:
    explicit WaveformView (app::AppController& controller);
    ~WaveformView() override;

    /** The loop being dragged, otherwise the controller's loop. */
    std::optional<LoopRegion> displayedRegion() const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void resized() override;
    /** Valued "0:42 of 3:10, loop 0:02 – 0:06". */
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    double duration() const;
    void appControllerChanged() override;
    void languageChanged() override;
    /** The loop handles as adjustable screen-reader elements. */
    void updateLoopElements();

    app::AppController& app;
    std::optional<LoopRegion> dragging;
    double rangeDuration = -1;
    accessibility::Element loopStart { "waveform.loopStart", juce::AccessibilityRole::slider },
        loopEnd { "waveform.loopEnd", juce::AccessibilityRole::slider };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};
} // namespace gc::gui

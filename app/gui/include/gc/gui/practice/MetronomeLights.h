#pragma once

#include "gc/app/AppController.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace gc::gui
{
/** The visual metronome (Swift `MetronomeLights`): one numbered light per beat
    of the bar, beat one orange, group starts ringed, the active beat lit with a
    decaying pulse. Repaint it from a UI timer while playing. */
class MetronomeLights final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MetronomeLights (app::AppController& controller);

    /** Beats per bar of the analysis (0 without one). */
    int lightCount() const;
    /** The lit beat number (1-based) for what is heard now. */
    std::optional<int> activeNumber() const;
    /** Width that fits every light. */
    int idealWidth() const;

    void paint (juce::Graphics&) override;

private:
    app::AppController& app;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MetronomeLights)
};
} // namespace gc::gui

#pragma once

#include "gc/app/AppController.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace gc::gui
{
/** One-click practice mixes above the waveform (Swift `QuickMixBar`): Full mix,
    No guitar / Without vocals…, Guitar only / Vocals only, whichever the stems allow. */
class QuickMixBar final : public juce::Component
{
public:
    explicit QuickMixBar (app::AppController& controller);
    ~QuickMixBar() override;

    void refresh();
    int preferredHeight() const;
    std::vector<PracticePreset> presets() const { return shown; }
    /** The button of a preset (component ID "quickMix.<raw value>"). */
    juce::Button* button (PracticePreset preset) const;

    void resized() override;

private:
    class PresetButton;

    app::AppController& app;
    std::vector<PracticePreset> shown;
    std::vector<std::unique_ptr<PresetButton>> buttons;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuickMixBar)
};
} // namespace gc::gui

#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/mixer/ChannelButton.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** One stem of the mixer (Swift `ChannelStrip`): symbol, name, mute, solo,
    volume with a level meter under it, the gain in dB and pan. Tinted orange
    while muted. */
class ChannelStrip final : public juce::Component
{
public:
    static constexpr int preferredHeight = 32;

    ChannelStrip (app::AppController& controller, StemKind kind);

    StemKind kind() const { return stem; }
    void refresh();
    /** Reads the stem's meter (call from the UI timer). */
    void updateMeter();
    float meterLevel() const { return level; }
    juce::String decibels() const { return gain; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void change (const std::function<void (ChannelState&)>& edit);

    app::AppController& app;
    const StemKind stem;
    ChannelButton mute, solo;
    juce::Slider volume, pan;
    juce::String gain;
    float level = 0;
    bool muted = false;
    juce::Rectangle<int> iconArea, nameArea, meterArea, gainArea, panIconArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChannelStrip)
};
} // namespace gc::gui

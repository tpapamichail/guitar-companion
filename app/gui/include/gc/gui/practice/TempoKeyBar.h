#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/practice/MetronomeLights.h"
#include "gc/gui/practice/PracticeWidgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Tempo, time signature, key, metronome and count-in with manual correction
    (Swift `TempoKeyBar`). Empty without an analysis. One row when it fits,
    otherwise two (tempo, meter, key / metronome). Call `refresh()` when the
    controller changed and `tick()` from the UI timer. */
class TempoKeyBar final : public juce::Component, public juce::TooltipClient
{
public:
    explicit TempoKeyBar (app::AppController& controller);

    /** Height for `width`: 0 without an analysis. */
    int preferredHeight (int width) const;
    void refresh();
    /** Updates the tempo at the playhead (beat maps change it) and the lights. */
    void tick();

    juce::String tempoText() const { return tempo; }
    /** "Original 120" while the speed is not 1, otherwise empty. */
    juce::String originalText() const { return original; }

    /** Tempo and beat grid corrections (the sliders button). */
    juce::PopupMenu tempoMenu();
    /** Time signature choices. */
    juce::PopupMenu meterMenu();
    /** The 24 keys. */
    juce::PopupMenu keyMenu();

    void paint (juce::Graphics&) override;
    void resized() override;
    juce::String getTooltip() override;

private:
    bool fitsOneRow (int width) const;
    int tempoWidth() const;

    app::AppController& app;
    juce::String tempo, original;
    practice::IconButton tempoMenuButton, metronomeToggle, meterButton, keyButton;
    juce::TextButton tapButton;
    MetronomeLights lights;
    juce::Slider clickVolume;
    juce::ComboBox countIn;
    juce::Rectangle<int> tempoArea, tempoGlyphArea, keyGlyphArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TempoKeyBar)
};
} // namespace gc::gui

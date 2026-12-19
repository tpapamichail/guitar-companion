#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/practice/ChordLane.h"
#include "gc/gui/practice/LoopControls.h"
#include "gc/gui/practice/PitchControl.h"
#include "gc/gui/practice/QuickMixBar.h"
#include "gc/gui/practice/SpeedControl.h"
#include "gc/gui/practice/TempoKeyBar.h"
#include "gc/gui/practice/WaveformView.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace gc::gui
{
/** The practice panel of the loaded song (Swift `PracticeView`): quick mixes,
    the practice display (chord guide / lyrics, mounted by its owner), the
    waveform with the chord lane, tempo/key/metronome, speed, transpose and
    loop controls, on a rounded panel.

    Mount it in the song detail when the selected song is the loaded one. It
    watches the controller (`AppController::Listener`) and the language, and
    repaints the playhead, the tempo and the metronome lights from a 30 Hz
    timer. Its height depends on the width: ask `preferredHeight (width)`
    and relayout when `onPreferredHeightChanged` fires. */
class PracticeView final : public juce::Component,
                           private app::AppController::Listener,
                           private gc::Localization::Listener,
                           private juce::Timer
{
public:
    explicit PracticeView (app::AppController& controller);
    ~PracticeView() override;

    /** Places `display` (not owned) between the quick mixes and the waveform:
        WP16's practice display. `height` gives its height for a width. Pass
        nullptr to remove it. */
    void setDisplayComponent (juce::Component* display, std::function<int (int width)> height);

    int preferredHeight (int width) const;
    /** Called when the preferred height may have changed (analysis arrived, loop
        controls wrapped, focus mode…). */
    std::function<void()> onPreferredHeightChanged;

    /** Re-reads everything from the controller (the listener calls it). */
    void refresh();
    /** One UI timer step: playhead, tempo at the playhead, metronome lights. */
    void tick();

    /** True when speed, transpose and the loop controls share one row at `width`. */
    bool controlsFitOneRow (int width) const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void appControllerChanged() override;
    void languageChanged() override;
    void timerCallback() override;

    struct Layout
    {
        int quickMix = 0, display = 0, waveform = 0, chordLane = 0, tempo = 0, controls = 0;
        bool oneRow = true;
        int total() const;
    };
    Layout layout (int width) const;

    app::AppController& app;
    QuickMixBar quickMix;
    WaveformView waveform;
    ChordLane chordLane;
    TempoKeyBar tempoKeyBar;
    SpeedControl speed;
    PitchControl pitch;
    LoopControls loops;
    juce::Component::SafePointer<juce::Component> display;
    std::function<int (int)> displayHeight;
    int lastPreferredHeight = -1;
    double lastTime = -1;
    juce::Rectangle<int> dividerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PracticeView)
};
} // namespace gc::gui

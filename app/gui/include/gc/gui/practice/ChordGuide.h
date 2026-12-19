#pragma once

#include "gc/analysis/ChordGuide.h"
#include "gc/app/AppController.h"
#include "gc/gui/Accessibility.h"
#include "gc/gui/practice/FretDiagram.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace gc::gui
{
/** What the chord guide shows for one cue (Swift `ChordGuideView.chordPanel`
    and `ChangeTarget` texts), independent of drawing. */
struct ChordGuideViewModel
{
    struct Panel
    {
        juce::String title;
        /** "≈" marks an uncertain chord; "–" when there is none. */
        juce::String name;
        /** Greek solfège reading in Greek, otherwise none. */
        std::optional<juce::String> reading;
        std::optional<GuitarShape> shape;
        bool present = false;
    };

    Panel current, next;
    bool countIn = false;
    /** The chord just changed while playing: flash the current panel. */
    bool hit = false;
    /** "In 1.3 s" (rounded up to a tenth), only when a change is coming. */
    std::optional<juce::String> remaining;
    double progress = 0;

    /** @param language the app language ("el" adds the Greek readings). */
    static ChordGuideViewModel make (const ChordGuide& cue, bool playing, const juce::String& language);
};

/** The fixed chord diagrams with the timing marker between them
    (Views/ChordGuideView.swift). Reads the cue from the controller's engine:
    60 Hz while playing, 10 Hz while paused (seeks also happen paused). Larger
    in focus mode; stacks the label above the diagram when narrow. */
class ChordGuideView final : public juce::Component,
                             public juce::TooltipClient,
                             private app::AppController::Listener,
                             private gc::Localization::Listener,
                             private juce::Timer
{
public:
    enum class Layout
    {
        large,   ///< focus mode, side by side
        regular, ///< side by side
        stacked  ///< label above the diagram (narrow panes)
    };

    explicit ChordGuideView (app::AppController& controller);
    ~ChordGuideView() override;

    /** Swift `ViewThatFits`: the first layout that fits `width`. */
    static Layout chooseLayout (int width, bool focusMode);
    static int requiredWidth (Layout layout);
    /** Height the guide needs at `width` (for the parent's layout). */
    int preferredHeight (int width) const;

    Layout layout() const { return currentLayout; }
    const ChordGuideViewModel& model() const { return viewModel; }
    /** Reads the cue again (the timer does this). */
    void refresh();

    FretDiagram& currentDiagram() { return currentFrets; }
    FretDiagram& nextDiagram() { return nextFrets; }

    void paint (juce::Graphics&) override;
    void resized() override;
    /** Explains the change target under the mouse. */
    juce::String getTooltip() override;

private:
    void update (bool force);
    void appControllerChanged() override;
    void languageChanged() override;
    void timerCallback() override;
    void updateTimer();
    void layoutPanels();
    void updateAccessibility();
    void paintPanel (juce::Graphics&, const ChordGuideViewModel::Panel&, juce::Rectangle<float> box,
                     juce::Rectangle<float> label, juce::Rectangle<float> diagram, bool current);
    void paintChangeTarget (juce::Graphics&, juce::Rectangle<float> area);

    app::AppController& controller;
    ChordGuideViewModel viewModel;
    Layout currentLayout = Layout::regular;
    juce::Rectangle<float> currentBox, nextBox, currentLabel, nextLabel, currentDiagramArea, nextDiagramArea, target;
    FretDiagram currentFrets, nextFrets;
    /** Screen-reader panels ("Now" / "Next" valued with the chord), over the labels. */
    accessibility::Element nowElement { "chordGuide.now", juce::AccessibilityRole::group },
        nextElement { "chordGuide.next", juce::AccessibilityRole::group };
    bool hasAnalysis = false;
    int timerRate = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordGuideView)
};
} // namespace gc::gui

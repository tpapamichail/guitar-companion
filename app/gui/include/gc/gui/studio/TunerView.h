#pragma once

#include "gc/app/StudioController.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/gui/studio/StudioWidgets.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** The tuner (Swift TunerView): note name and octave, cents gauge, cents /
    frequency / nearest string, or a hint while there is no reading; and the A4
    reference stepper (430–450 Hz). */
class TunerView final : public juce::Component,
                        private app::StudioController::Listener,
                        private gc::Localization::Listener
{
public:
    explicit TunerView (app::StudioController& studio);
    ~TunerView() override;

    /** Height for the current state at `width`. */
    int preferredHeight() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void studioChanged() override;
    void languageChanged() override;
    void refresh();

    app::StudioController& studio;
    juce::Label note, octave, centsLabel, frequencyLabel, stringLabel, message, referenceLabel;
    CentsGauge gauge;
    practice::Stepper referenceStepper { "reference" }; // referenceUp / referenceDown
    juce::Button& referenceDown = referenceStepper.downButton();
    juce::Button& referenceUp = referenceStepper.upButton();
    bool hasReading = false;
};
} // namespace gc::gui

#pragma once

#include "gc/app/StudioController.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/gui/studio/StudioWidgets.h"
#include "gc/gui/studio/TunerView.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>
#include <vector>

namespace gc::gui
{
/** The guitar window's content (Swift GuitarPanel): guitar input, level meter,
    tuner, device and buffer, amp and effects with the Clean/Crunch/Lead tones,
    the effect plug-in and the recording latency correction. Reads and edits
    the StudioController; its height follows the open sections (put it in a
    Viewport). Child component ids are stable for tests and automation. */
class GuitarPanel final : public juce::Component,
                          private app::StudioController::Listener,
                          private gc::Localization::Listener
{
public:
    explicit GuitarPanel (app::StudioController& studio);
    ~GuitarPanel() override;

    /** "Show Effect Interface" (the window opens the plug-in's editor). */
    std::function<void()> onShowPluginEditor;

    /** Height of the content at the current width. */
    int preferredHeight() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    struct Knob
    {
        const char* id;
        const char* title;
        float RigSettings::*value;
        float minimum, maximum;
        bool decibels;
        std::unique_ptr<juce::Label> label, valueLabel;
        std::unique_ptr<juce::Slider> slider;
    };

    void studioChanged() override;
    void languageChanged() override;
    void relabel();
    void refresh();
    void fillDevices();
    void fillPlugins();
    juce::Label& makeLabel (juce::Label& label, const juce::String& id, bool secondary = false);
    void setupKnob (Knob& knob);
    int layout (int width, bool apply);

    app::StudioController& studio;

    // Input card
    juce::Rectangle<int> inputCard, ampCard;
    SwitchButton inputSwitch;
    juce::Label latencyLabel;
    LevelMeter meter;
    TunerView tuner;
    DisclosureButton deviceDisclosure;
    juce::Label deviceLabel, channelLabel, bufferLabel;
    juce::ComboBox deviceBox, channelBox, bufferBox;

    // Amp & effects
    juce::Label ampTitle;
    SwitchButton monitorSwitch { true };
    std::array<practice::ChoiceButton, 3> toneButtons { practice::ChoiceButton { "tone.clean" },
                                                         practice::ChoiceButton { "tone.crunch" },
                                                         practice::ChoiceButton { "tone.lead" } };
    std::vector<Knob> knobs;
    juce::Label delayTimeLabel, delayTimeValue;
    juce::Slider delayTimeSlider;

    // Plug-in
    DisclosureButton pluginDisclosure;
    juce::Label pluginLabel, pluginStatus;
    juce::ComboBox pluginBox;
    juce::TextButton showPluginButton, scanButton;

    // Recording
    DisclosureButton recordingDisclosure;
    juce::Label nudgeTitle, nudgeValue, nudgeHelp;
    practice::Stepper nudgeStepper { "nudge" }; // nudgeUp / nudgeDown
    juce::Button& nudgeDown = nudgeStepper.downButton();
    juce::Button& nudgeUp = nudgeStepper.upButton();

    bool updating = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarPanel)
};
} // namespace gc::gui

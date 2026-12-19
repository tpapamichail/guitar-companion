// The guitar window's content (Swift GuitarPanel, LevelMeter, TunerView,
// CentsGauge) on a StudioController with fake audio.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "StudioUiTestSupport.h"
#include "app/StudioTestSupport.h"

#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/gui/studio/GuitarPanel.h"
#include "gc/gui/studio/TunerView.h"
#include "support/ScopedLanguage.h"

using Catch::Approx;
using gc::test::child;
using gc::test::click;

namespace
{
struct PanelFixture : gc::test::StudioFixture
{
    gc::gui::GuitarPanel panel { *studio };

    PanelFixture() { panel.setSize (400, panel.preferredHeight()); }

    template <typename T>
    T& get (const juce::String& id)
    {
        return child<T> (panel, id);
    }
};
} // namespace

TEST_CASE ("GuitarPanel: the input switch opens the guitar input; latency and meter show while it is on", "[gui][studio][panel]")
{
    PanelFixture f;
    auto& input = f.get<juce::ToggleButton> ("guitarInput");
    CHECK (input.getButtonText() == "Guitar Input");
    CHECK_FALSE (f.get<juce::Label> ("latency").isVisible());
    CHECK_FALSE (f.get<gc::gui::LevelMeter> ("meter").isVisible());

    click (input);
    CHECK (f.studio->isInputOn());
    CHECK (input.getToggleState());
    CHECK (f.get<juce::Label> ("latency").isVisible());
    CHECK (f.get<juce::Label> ("latency").getText() == "7.5 ms");
    CHECK (f.get<juce::Label> ("latency").getTooltip() == "Monitoring latency");
    CHECK (f.get<gc::gui::LevelMeter> ("meter").isVisible());

    f.audio.tunerUpdates = { { gc::studio::DetectedPitch { 110, 0.95 }, 1.0f } };
    f.studio->poll();
    CHECK (f.get<gc::gui::LevelMeter> ("meter").isClipping());
    CHECK (f.get<gc::gui::LevelMeter> ("meter").caption() == "Clipping");

    click (input);
    CHECK_FALSE (f.studio->isInputOn());
    CHECK_FALSE (f.get<juce::Label> ("latency").isVisible());
}

TEST_CASE ("GuitarPanel: tones apply presets and the active one is marked", "[gui][studio][panel]")
{
    PanelFixture f;
    auto& clean = f.get<juce::Button> ("tone.clean");
    auto& crunch = f.get<juce::Button> ("tone.crunch");
    // Swift: plain buttons with a tinted (selected) or grey rounded fill and a check mark
    // glyph, like the practice preset row.
    CHECK (dynamic_cast<gc::gui::practice::ChoiceButton*> (&clean) != nullptr);
    CHECK (clean.getToggleState()); // the default settings are the Clean preset
    CHECK (clean.getButtonText() == "Clean");
    CHECK (crunch.getButtonText() == "Crunch");

    click (crunch);
    CHECK (f.studio->settings().activeTone() == std::optional<gc::RigSettings::Preset> (gc::RigSettings::Preset::crunch));
    CHECK (crunch.getToggleState());
    CHECK_FALSE (clean.getToggleState());

    // An edit leaves every preset.
    f.get<juce::Slider> ("knob.reverb").setValue (0.77, juce::sendNotificationSync);
    CHECK_FALSE (crunch.getToggleState());
}

TEST_CASE ("GuitarPanel: knobs edit the settings and show their values", "[gui][studio][panel]")
{
    PanelFixture f;
    auto& gain = f.get<juce::Slider> ("knob.gain");
    CHECK (gain.getMinimum() == -24);
    CHECK (gain.getMaximum() == 24);
    // A plain macOS slider: the LookAndFeel's white knob and tint track, no custom thumb.
    CHECK_FALSE (gain.isColourSpecified (juce::Slider::thumbColourId));
    gain.setValue (6, juce::sendNotificationSync);
    CHECK (f.studio->settings().inputGainDB == Approx (6));
    CHECK (f.get<juce::Label> ("value.gain").getText() == "+6 dB");

    f.get<juce::Slider> ("knob.reverb").setValue (0.25, juce::sendNotificationSync);
    CHECK (f.studio->settings().reverbMix == Approx (0.25));
    CHECK (f.get<juce::Label> ("value.reverb").getText() == "25%");

    CHECK (f.get<juce::Slider> ("knob.bass").getMinimum() == -12);
    CHECK (f.get<juce::Slider> ("knob.feedback").getMaximum() == Approx (0.9));
    CHECK (f.get<juce::Label> ("knob.volume.title").getText() == "Volume");
}

TEST_CASE ("GuitarPanel: delay time and feedback appear only with some delay", "[gui][studio][panel]")
{
    PanelFixture f;
    CHECK_FALSE (f.get<juce::Slider> ("delayTime").isVisible());
    CHECK_FALSE (f.get<juce::Slider> ("knob.feedback").isVisible());
    const auto before = f.panel.preferredHeight();

    f.get<juce::Slider> ("knob.delay").setValue (0.3, juce::sendNotificationSync);
    CHECK (f.get<juce::Slider> ("delayTime").isVisible());
    CHECK (f.get<juce::Slider> ("knob.feedback").isVisible());
    CHECK (f.panel.preferredHeight() > before);
    CHECK (f.get<juce::Label> ("value.delayTime").getText() == "350 ms");

    f.get<juce::Slider> ("delayTime").setValue (0.5, juce::sendNotificationSync);
    CHECK (f.studio->settings().delayTime == Approx (0.5));
    CHECK (f.get<juce::Slider> ("delayTime").getMinimum() == Approx (0.05));
}

TEST_CASE ("GuitarPanel: the monitor switch turns monitoring off and on", "[gui][studio][panel]")
{
    PanelFixture f;
    auto& monitor = f.get<juce::ToggleButton> ("monitor");
    CHECK (monitor.getToggleState());
    click (monitor);
    CHECK_FALSE (f.studio->settings().monitoring);
}

TEST_CASE ("GuitarPanel: device, channel and buffer pickers", "[gui][studio][panel]")
{
    PanelFixture f;
    auto& disclosure = f.get<juce::Button> ("deviceDisclosure");
    auto& device = f.get<juce::ComboBox> ("device");
    CHECK_FALSE (device.isVisible());
    click (disclosure);
    CHECK (device.isVisible());

    REQUIRE (device.getNumItems() == 3);
    CHECK (device.getItemText (0) == "System Default");
    CHECK (device.getItemText (1) == "GC Test Input");
    CHECK (device.getItemText (2) == "GC Test Mic");
    CHECK (device.getSelectedItemIndex() == 0);

    auto& channel = f.get<juce::ComboBox> ("channel");
    CHECK (channel.getNumItems() == 2);
    CHECK (channel.getItemText (1) == "Input 2");
    channel.setSelectedItemIndex (1, juce::sendNotificationSync);
    CHECK (f.studio->settings().inputChannel == 1);

    device.setSelectedItemIndex (2, juce::sendNotificationSync);
    CHECK (f.studio->settings().inputDeviceName == std::optional<std::string> ("GC Test Mic"));
    CHECK (channel.getNumItems() == 1);

    auto& buffer = f.get<juce::ComboBox> ("buffer");
    REQUIRE (buffer.getNumItems() == 5);
    CHECK (buffer.getItemText (0) == "64");
    CHECK (buffer.getItemText (4) == "1024");
    CHECK (buffer.getText() == "128");
    buffer.setSelectedItemIndex (2, juce::sendNotificationSync);
    CHECK (f.studio->settings().bufferFrames == 256);
}

TEST_CASE ("GuitarPanel: the effect plug-in picker, editor button and scan", "[gui][studio][panel][plugin]")
{
    PanelFixture f;
    const gc::PluginReference gain { "VST3", "gain" };
    f.audio.scanResult = { { gain, "GC Test Gain", "Guitar Companion" } };
    int editors = 0;
    f.panel.onShowPluginEditor = [&] { ++editors; };

    click (f.get<juce::Button> ("pluginDisclosure"));
    auto& picker = f.get<juce::ComboBox> ("plugin");
    auto& show = f.get<juce::TextButton> ("showPlugin");
    auto& scan = f.get<juce::TextButton> ("scanPlugins");
    CHECK (picker.getNumItems() == 1);
    CHECK (picker.getItemText (0) == "None");
    CHECK_FALSE (show.isEnabled());
    CHECK (show.getButtonText() == "Show Effect Interface");

    click (scan);
    CHECK_FALSE (scan.isEnabled()); // scanning
    f.executor.drain();
    CHECK (scan.isEnabled());
    REQUIRE (picker.getNumItems() == 2);
    CHECK (picker.getItemText (1) == juce::String::fromUTF8 ("Guitar Companion \xe2\x80\x93 GC Test Gain"));

    click (f.get<juce::ToggleButton> ("guitarInput"));
    picker.setSelectedItemIndex (1, juce::sendNotificationSync);
    CHECK (f.studio->settings().pluginID == std::optional<gc::PluginReference> (gain));
    CHECK (show.isEnabled());
    click (show);
    CHECK (editors == 1);

    picker.setSelectedItemIndex (0, juce::sendNotificationSync);
    CHECK_FALSE (f.studio->settings().pluginID.has_value());
    CHECK_FALSE (show.isEnabled());
}

TEST_CASE ("GuitarPanel: the latency correction steps by 1 ms within ±200 ms", "[gui][studio][panel]")
{
    PanelFixture f;
    click (f.get<juce::Button> ("recordingDisclosure"));
    auto& value = f.get<juce::Label> ("nudge");
    CHECK (value.getText() == "+0 ms");
    click (f.get<juce::Button> ("nudgeUp"));
    CHECK (f.studio->settings().latencyNudgeMS == 1);
    CHECK (value.getText() == "+1 ms");
    auto s = f.studio->settings();
    s.latencyNudgeMS = -200;
    f.studio->setSettings (s);
    CHECK_FALSE (f.get<juce::Button> ("nudgeDown").isEnabled()); // the stepper stops at its bounds
    CHECK (f.get<juce::Button> ("nudgeUp").isEnabled());
    CHECK (dynamic_cast<gc::gui::practice::Stepper*> (f.get<juce::Button> ("nudgeUp").getParentComponent()) != nullptr);
    CHECK (value.getText() == "-200 ms");
}

TEST_CASE ("GuitarPanel: labels follow the app language", "[gui][studio][panel]")
{
    PanelFixture f;
    {
        const gc::test::ScopedLanguage greek ("el");
        CHECK (f.get<juce::ToggleButton> ("guitarInput").getButtonText() == juce::String::fromUTF8 ("Είσοδος κιθάρας"));
        CHECK (f.get<juce::Button> ("tone.clean").getButtonText() == juce::String::fromUTF8 ("Καθαρός"));
    }
    CHECK (f.get<juce::ToggleButton> ("guitarInput").getButtonText() == "Guitar Input");
}

TEST_CASE ("TunerView: a hint without a reading, the note with one, and the reference stepper", "[gui][studio][tuner]")
{
    gc::test::StudioFixture f;
    gc::gui::TunerView tuner (*f.studio);
    tuner.setSize (360, tuner.preferredHeight());
    CHECK (child<juce::Label> (tuner, "tunerMessage").getText() == "Turn on the guitar input to tune");

    f.studio->setInput (true);
    CHECK (child<juce::Label> (tuner, "tunerMessage").getText() == "Play a single string");
    CHECK_FALSE (child<juce::Label> (tuner, "note").isVisible());

    f.audio.tunerUpdates = { { gc::studio::DetectedPitch { 111, 0.95 }, 0.3f } };
    f.studio->poll();
    CHECK (child<juce::Label> (tuner, "note").isVisible());
    CHECK (child<juce::Label> (tuner, "note").getText() == "A");
    CHECK (child<juce::Label> (tuner, "octave").getText() == "2");
    CHECK (child<juce::Label> (tuner, "cents").getText() == juce::String::fromUTF8 ("+16 \xc2\xa2"));
    CHECK (child<juce::Label> (tuner, "frequency").getText() == "111.0 Hz");
    CHECK (child<juce::Label> (tuner, "string").getText() == "String 5");
    CHECK_FALSE (child<juce::Label> (tuner, "tunerMessage").isVisible());

    CHECK (child<juce::Label> (tuner, "reference").getText() == "A4 = 440 Hz");
    // Stepper(...) { Text("A4 = … Hz").font(.caption) }: the macOS stacked stepper.
    auto& up = child<juce::Button> (tuner, "referenceUp");
    auto& down = child<juce::Button> (tuner, "referenceDown");
    CHECK (up.getParentComponent() == down.getParentComponent());
    CHECK (dynamic_cast<gc::gui::practice::Stepper*> (up.getParentComponent()) != nullptr);
    click (up);
    CHECK (f.studio->reference() == 441.0);
    CHECK (child<juce::Label> (tuner, "reference").getText() == "A4 = 441 Hz");
    f.studio->setReference (430);
    CHECK_FALSE (child<juce::Button> (tuner, "referenceDown").isEnabled()); // 430–450 Hz
    CHECK (child<juce::Button> (tuner, "referenceUp").isEnabled());
}

TEST_CASE ("LevelMeter and CentsGauge", "[gui][studio][meter]")
{
    gc::gui::LevelMeter meter;
    CHECK (meter.caption() == "Level");
    meter.setLevel (1.4f, true);
    CHECK (meter.peak() == 1.4f);
    CHECK (meter.caption() == "Clipping");

    gc::gui::CentsGauge gauge;
    gauge.setSize (200, 22);
    CHECK (gauge.needleX() == Approx (100));
    gauge.setCents (25);
    CHECK (gauge.needleX() == Approx (150));
    gauge.setCents (-80); // clamped to −50
    CHECK (gauge.needleX() == Approx (0));
}

namespace
{
/** Pixels of `colour` inside `area` of a rendered component: their count and bounding box. */
struct Ink
{
    int count = 0;
    juce::Rectangle<int> box;
};

Ink inkIn (juce::Component& component, juce::Rectangle<int> area, juce::Colour colour)
{
    auto image = component.createComponentSnapshot (component.getLocalBounds(), true, 1.0f);
    Ink ink;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            const auto p = image.getPixelAt (x, y);
            if (std::abs (p.getRed() - colour.getRed()) + std::abs (p.getGreen() - colour.getGreen())
                    + std::abs (p.getBlue() - colour.getBlue()) < 60)
            {
                ++ink.count;
                ink.box = ink.box.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : ink.box.getUnion ({ x, y, 1, 1 });
            }
        }
    return ink;
}
} // namespace

TEST_CASE ("GuitarPanel: the card icons are the SF Symbols outlines", "[gui][studio][panel]")
{
    PanelFixture f;
    const auto ink = gc::gui::Theme::colour (f.panel, gc::gui::inkColourId);
    // Image(systemName: "guitars"): three guitars side by side, wider than tall.
    const auto guitars = inkIn (f.panel, { 30, 28, 30, 36 }, ink);
    REQUIRE (guitars.count > 0);
    CHECK (guitars.box.getWidth() >= guitars.box.getHeight());

    // Image(systemName: "tuningfork"): a fork tilted to the upper right.
    auto& tuner = f.get<gc::gui::TunerView> ("tuner");
    const auto fork = inkIn (tuner, { tuner.getWidth() / 2 - 30, 0, 60, 44 }, ink);
    REQUIRE (fork.count > 0);
    CHECK (fork.box.getWidth() >= fork.box.getHeight() * 7 / 10);
}

TEST_CASE ("TunerView uses the Swift point sizes", "[gui][studio][tuner]")
{
    gc::test::StudioFixture f;
    gc::gui::TunerView tuner (*f.studio);
    // Text(note).font(.system(size: 60, weight: .semibold)); Text(octave).font(.title3);
    // the readings and A4 caption .font(.caption); the hint in the body style.
    CHECK (child<juce::Label> (tuner, "note").getFont().getHeightInPoints() == Approx (60.0f).margin (0.5f));
    CHECK (child<juce::Label> (tuner, "octave").getFont().getHeightInPoints() == Approx (15.0f).margin (0.5f));
    CHECK (child<juce::Label> (tuner, "reference").getFont().getHeightInPoints() == Approx (10.0f).margin (0.5f));
    CHECK (child<juce::Label> (tuner, "tunerMessage").getFont().getHeightInPoints() == Approx (13.0f).margin (0.5f));
}

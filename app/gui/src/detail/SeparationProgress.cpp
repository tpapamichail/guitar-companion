#include "gc/gui/DisplayNames.h"
#include "gc/gui/Typography.h"
#include "gc/gui/Theme.h"
#include "gc/gui/detail/DetailViews.h"
#include "gc/library/TimeFormatting.h"

namespace gc::gui
{
namespace
{
    juce::String clock (double seconds) { return juce::String (TimeFormatting::clock (seconds)); }
} // namespace

SeparationProgressText separationProgressText (const app::SeparationJobState& job, double elapsed, const std::string& device)
{
    SeparationProgressText text;
    const auto stage = job.stage.value_or (worker::SeparationStage::loadingModel);
    text.stage = displayName (stage, device);
    if (job.fraction && job.stage == worker::SeparationStage::downloadingModel)
        text.download = *job.fraction >= 0.999 ? gc::tr ("· preparing for the GPU (first use only)…")
                                                : juce::String (static_cast<int> (*job.fraction * 100)) + "%";
    text.elapsed = gc::tr ("Elapsed {1}", clock (elapsed));
    if (job.fraction && *job.fraction >= 0.15 && *job.fraction < 1 && job.stage == worker::SeparationStage::separating)
        text.remaining = gc::tr ("· about {1} left", clock (elapsed * (1 - *job.fraction) / *job.fraction));
    return text;
}

SeparationProgress::SeparationProgress (app::AppController& controller) : app (controller)
{
    setName ("SeparationProgress");
    title.setFont (Typography::font (TextStyle::title2, FontWeight::semibold));
    for (auto* label : { &modelName, &stage, &timing })
        label->setFont (Typography::font (TextStyle::body));
    timing.setJustificationType (juce::Justification::centredRight);
    cancel.setComponentID ("progress.cancel");
    cancel.onClick = [this] { app.cancelSeparation(); };
    bar.setPercentageDisplay (false);
    for (auto* child : std::initializer_list<juce::Component*> { &title, &modelName, &bar, &stage, &timing, &cancel })
        addAndMakeVisible (child);
    languageChanged();
    lookAndFeelChanged();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    startTimer (500);
    setSize (600, preferredHeight);
}

SeparationProgress::~SeparationProgress()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

void SeparationProgress::languageChanged()
{
    title.setText (gc::tr ("Separating"), juce::dontSendNotification);
    cancel.setButtonText (gc::tr ("Cancel"));
    update();
}

void SeparationProgress::update()
{
    const auto& job = app.job();
    if (! job)
        return;
    const auto& status = app.workerStatus();
    const auto device = status.state == app::WorkerStatus::State::ready ? status.info.device : std::string();
    const auto text = separationProgressText (*job, juce::jmax (0.0, Date::now().secondsSince (job->started)), device);
    modelName.setText (juce::String::fromUTF8 (job->modelName.c_str()), juce::dontSendNotification);
    stage.setText (text.download.isEmpty() ? text.stage : text.stage + " " + text.download, juce::dontSendNotification);
    timing.setText (text.remaining.isEmpty() ? text.elapsed : text.elapsed + " " + text.remaining, juce::dontSendNotification);
    progress = job->fraction ? *job->fraction : -1.0;
}

void SeparationProgress::paint (juce::Graphics& g)
{
    g.setColour (Theme::colour (*this, panelBackgroundColourId));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::corner);
    // "cpu" symbol before the title: a chip with pins.
    auto chip = juce::Rectangle<float> (20.0f, 24.0f, 18.0f, 18.0f);
    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.drawRoundedRectangle (chip.reduced (3.0f), 2.0f, 1.6f);
    for (int i = 0; i < 3; ++i)
    {
        const auto o = 5.5f + static_cast<float> (i) * 3.5f;
        g.fillRect (chip.getX() + o, chip.getY(), 1.2f, 3.0f);
        g.fillRect (chip.getX() + o, chip.getBottom() - 3.0f, 1.2f, 3.0f);
        g.fillRect (chip.getX(), chip.getY() + o, 3.0f, 1.2f);
        g.fillRect (chip.getRight() - 3.0f, chip.getY() + o, 3.0f, 1.2f);
    }
}

void SeparationProgress::lookAndFeelChanged()
{
    title.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
    for (auto* label : { &modelName, &stage, &timing })
        label->setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    bar.setColour (juce::ProgressBar::foregroundColourId, Theme::colour (*this, accentColourId));
    bar.setColour (juce::ProgressBar::backgroundColourId, Theme::colour (*this, controlBackgroundColourId));
}

void SeparationProgress::resized()
{
    auto bounds = getLocalBounds().reduced (20);
    title.setBounds (bounds.removeFromTop (28).withTrimmedLeft (26));
    bounds.removeFromTop (6);
    modelName.setBounds (bounds.removeFromTop (20));
    bounds.removeFromTop (10);
    bar.setBounds (bounds.removeFromTop (8));
    bounds.removeFromTop (8);
    auto line = bounds.removeFromTop (20);
    timing.setBounds (line.removeFromRight (line.getWidth() / 2));
    stage.setBounds (line);
    bounds.removeFromTop (10);
    const auto cancelWidth = juce::GlyphArrangement::getStringWidthInt (Typography::font (TextStyle::body), cancel.getButtonText()) + 40;
    cancel.setBounds (bounds.removeFromTop (32).withWidth (juce::jmax (110, cancelWidth)));
}
} // namespace gc::gui

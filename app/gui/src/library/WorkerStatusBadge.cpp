#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/library/LibraryViews.h"

namespace gc::gui
{
WorkerStatusBadge::WorkerStatusBadge (app::AppController& controller) : app (controller)
{
    setName ("WorkerStatusBadge");
    label.setFont (Typography::font (TextStyle::caption));
    label.setBorderSize ({});
    label.setMinimumHorizontalScale (0.8f);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);

    retry.setComponentID ("worker.retry");
    retry.setButtonText (juce::String::fromUTF8 ("↻"));
    retry.onClick = [this] { app.connectWorker(); };
    addChildComponent (retry);

    app.addListener (this);
    gc::Localization::shared().addListener (this);
    update();
    setSize (180, 20);
}

WorkerStatusBadge::~WorkerStatusBadge()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

void WorkerStatusBadge::appControllerChanged() { update(); }

void WorkerStatusBadge::update()
{
    const auto& status = app.workerStatus();
    juce::String text;
    switch (status.state)
    {
        case app::WorkerStatus::State::connecting:
            text = gc::tr ("AI engine starting…");
            dot = Theme::colour (*this, secondaryTextColourId);
            break;
        case app::WorkerStatus::State::ready:
            text = gc::tr ("AI engine ready · {1}", juce::String (status.info.device).toUpperCase());
            dot = Theme::accent();
            break;
        case app::WorkerStatus::State::unavailable:
            text = gc::tr ("AI engine unavailable");
            dot = juce::Colours::orange;
            break;
    }
    const auto unavailable = status.state == app::WorkerStatus::State::unavailable;
    label.setText (text, juce::dontSendNotification);
    label.setTooltip (unavailable ? juce::String::fromUTF8 (status.message.c_str()) : juce::String());
    retry.setTooltip (gc::tr ("Retry"));
    retry.setVisible (unavailable);
    resized();
    repaint();
}

void WorkerStatusBadge::paint (juce::Graphics& g)
{
    const auto y = static_cast<float> (getHeight()) * 0.5f;
    g.setColour (dot);
    g.fillEllipse (0.0f, y - 3.5f, 7.0f, 7.0f);
}

void WorkerStatusBadge::resized()
{
    auto bounds = getLocalBounds();
    bounds.removeFromLeft (13); // dot 7 + spacing 6
    if (retry.isVisible())
        retry.setBounds (bounds.removeFromRight (22).withSizeKeepingCentre (22, 20));
    label.setBounds (bounds);
}

void WorkerStatusBadge::lookAndFeelChanged()
{
    label.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    Theme::setStyle (retry, Theme::sidebarStyle);
    update();
}
} // namespace gc::gui

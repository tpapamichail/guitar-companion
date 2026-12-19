#include "gc/gui/studio/StudioWidgets.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Accessibility.h"
#include "gc/gui/Theme.h"
#include "gc/support/Localization.h"

#include <algorithm>
#include <cmath>

namespace gc::gui
{
namespace
{
const juce::Colour clipRed (0xffe5484d);
const juce::Colour tunerOrange (0xfff2994a);

constexpr float switchWidth (bool small) { return small ? 30.0f : 38.0f; }
constexpr float switchHeight (bool small) { return small ? 18.0f : 22.0f; }
constexpr int switchGap = 10;
} // namespace

// MARK: - SwitchButton

SwitchButton::SwitchButton (bool small) : isSmall (small) { setClickingTogglesState (true); }

juce::Font SwitchButton::font() const
{
    return isSmall ? Typography::font (TextStyle::callout) : Typography::font (TextStyle::body, FontWeight::semibold);
}

int SwitchButton::idealWidth() const
{
    return juce::roundToInt (juce::GlyphArrangement::getStringWidth (font(), getButtonText()) + switchGap
                             + switchWidth (isSmall) + 2);
}

void SwitchButton::paintButton (juce::Graphics& g, bool isMouseOver, bool)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto w = switchWidth (isSmall), h = switchHeight (isSmall);
    const auto textWidth = juce::GlyphArrangement::getStringWidth (font(), getButtonText());
    const auto alpha = isEnabled() ? 1.0f : 0.5f;

    g.setFont (font());
    g.setColour (Theme::colour (*this, primaryTextColourId).withMultipliedAlpha (alpha));
    g.drawText (getButtonText(), bounds.withWidth (textWidth + 2), juce::Justification::centredLeft, false);

    const auto x = std::min (bounds.getRight() - w, textWidth + switchGap);
    const juce::Rectangle<float> track (x, bounds.getCentreY() - h / 2, w, h);
    const bool on = getToggleState();
    auto fill = on ? Theme::colour (*this, accentColourId) : Theme::colour (*this, secondaryTextColourId).withMultipliedAlpha (0.35f);
    if (isMouseOver)
        fill = fill.brighter (0.05f);
    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (track, h / 2);
    const auto knob = juce::Rectangle<float> (h - 4, h - 4).withCentre (
        { on ? track.getRight() - h / 2 : track.getX() + h / 2, track.getCentreY() });
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillEllipse (knob.translated (0, 0.7f));
    g.setColour (juce::Colours::white.withMultipliedAlpha (alpha));
    g.fillEllipse (knob);
}

// MARK: - LevelMeter

LevelMeter::LevelMeter() { setComponentID ("meter"); }

void LevelMeter::setLevel (float newPeak, bool clipping)
{
    if (juce::exactlyEqual (newPeak, level) && clipping == clips)
        return;
    const auto announced = juce::roundToInt (std::clamp (level, 0.0f, 1.0f) * 100);
    level = newPeak;
    clips = clipping;
    if (announced != juce::roundToInt (std::clamp (level, 0.0f, 1.0f) * 100))
        accessibility::notifyValueChanged (*this);
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> LevelMeter::createAccessibilityHandler()
{
    return accessibility::valueHandler (
        *this, juce::AccessibilityRole::progressBar,
        [this] { return juce::String (juce::roundToInt (std::clamp (level, 0.0f, 1.0f) * 100)) + "%"; },
        [this] { return caption(); });
}

juce::String LevelMeter::caption() const { return clips ? gc::tr ("Clipping") : gc::tr ("Level"); }

void LevelMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const juce::Font captionFont (Typography::font (TextStyle::caption));
    const auto captionArea = area.removeFromRight (std::max (60.0f, juce::GlyphArrangement::getStringWidth (captionFont, caption()) + 2));
    area.removeFromRight (8);
    const auto bar = area.withSizeKeepingCentre (area.getWidth(), 6);
    g.setColour (Theme::colour (*this, secondaryTextColourId).withMultipliedAlpha (0.22f));
    g.fillRoundedRectangle (bar, 3);
    g.setColour (clips ? clipRed : Theme::colour (*this, accentColourId));
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * std::clamp (level, 0.0f, 1.0f)), 3);

    g.setFont (captionFont);
    g.setColour (clips ? clipRed : Theme::colour (*this, secondaryTextColourId));
    g.drawText (caption(), captionArea, juce::Justification::centredRight, false);
}

// MARK: - CentsGauge

void CentsGauge::setCents (double cents)
{
    if (juce::exactlyEqual (cents, value))
        return;
    const auto announced = juce::roundToInt (value);
    value = cents;
    if (announced != juce::roundToInt (value))
        accessibility::notifyValueChanged (*this);
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> CentsGauge::createAccessibilityHandler()
{
    return accessibility::valueHandler (
        *this, juce::AccessibilityRole::progressBar,
        [this] { return gc::tr ("{1} cents", juce::String::formatted ("%+.0f", value)); },
        [] { return gc::tr ("Tuner"); });
}

float CentsGauge::needleX() const
{
    const auto w = static_cast<float> (getWidth());
    return w / 2 + static_cast<float> (std::clamp (value, -50.0, 50.0) / 50.0) * w / 2;
}

void CentsGauge::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto midY = bounds.getCentreY();
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    for (int tick = 0; tick <= 20; ++tick)
    {
        const auto x = juce::jmap (static_cast<float> (tick), 0.0f, 20.0f, 0.5f, bounds.getWidth() - 0.5f);
        const auto h = tick % 5 == 0 ? 18.0f : 8.0f;
        g.setColour (tick == 10 ? Theme::colour (*this, inkColourId) : secondary.withMultipliedAlpha (0.5f));
        g.fillRect (juce::Rectangle<float> (x - 0.5f, midY - h / 2, 1.0f, h));
    }
    g.setColour (secondary.withMultipliedAlpha (0.22f));
    g.fillRoundedRectangle (bounds.withSizeKeepingCentre (bounds.getWidth(), 4), 2);
    g.setColour (secondary);
    g.fillRect (juce::Rectangle<float> (bounds.getCentreX() - 0.5f, 0, 1, bounds.getHeight()));
    g.setColour (std::abs (value) < 5 ? Theme::colour (*this, accentColourId) : tunerOrange);
    g.fillRoundedRectangle (juce::Rectangle<float> (4, bounds.getHeight()).withCentre ({ needleX(), midY }), 2);
}

// MARK: - DisclosureButton

DisclosureButton::DisclosureButton (float fontHeight) : juce::Button ({}), height (fontHeight) { setClickingTogglesState (true); }

void DisclosureButton::paintButton (juce::Graphics& g, bool isMouseOver, bool)
{
    auto area = getLocalBounds().toFloat();
    const auto chevronArea = area.removeFromLeft (16).withSizeKeepingCentre (8, 8);
    juce::Path chevron;
    if (getToggleState())
    {
        chevron.startNewSubPath (chevronArea.getX(), chevronArea.getY() + 2);
        chevron.lineTo (chevronArea.getCentreX(), chevronArea.getBottom() - 1);
        chevron.lineTo (chevronArea.getRight(), chevronArea.getY() + 2);
    }
    else
    {
        chevron.startNewSubPath (chevronArea.getX() + 2, chevronArea.getY());
        chevron.lineTo (chevronArea.getRight() - 1, chevronArea.getCentreY());
        chevron.lineTo (chevronArea.getX() + 2, chevronArea.getBottom());
    }
    const auto text = Theme::colour (*this, primaryTextColourId).withMultipliedAlpha (isMouseOver ? 0.85f : 1.0f);
    g.setColour (Theme::colour (*this, secondaryTextColourId));
    g.strokePath (chevron, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (text);
    g.setFont (Typography::font (height, height >= 15.0f ? FontWeight::semibold : FontWeight::regular)); // points
    g.drawText (getButtonText(), area.withTrimmedLeft (4), juce::Justification::centredLeft, true);
}

// MARK: - Cards

void paintCard (juce::Graphics& g, const juce::Component& owner, juce::Rectangle<int> area, bool accentTint)
{
    const auto box = area.toFloat();
    if (accentTint)
    {
        g.setColour (Theme::colour (owner, accentColourId).withAlpha (0.08f));
        g.fillRoundedRectangle (box, Theme::corner);
        return;
    }
    g.setColour (Theme::colour (owner, panelBackgroundColourId));
    g.fillRoundedRectangle (box, Theme::corner);
    g.setColour (Theme::colour (owner, separatorColourId).withAlpha (0.6f));
    g.drawRoundedRectangle (box.reduced (0.5f), Theme::corner, 1.0f);
}
} // namespace gc::gui

#include "gc/gui/ArtworkComponent.h"

#include "gc/gui/Icons.h"
#include "gc/gui/Theme.h"

namespace gc::gui
{
ArtworkComponent::ArtworkComponent() { setInterceptsMouseClicks (false, false); }

void ArtworkComponent::setImageFile (const juce::File& file)
{
    setImage (file.existsAsFile() ? juce::ImageFileFormat::loadFrom (file) : juce::Image());
}

void ArtworkComponent::setImage (const juce::Image& image)
{
    artwork = image;
    repaint();
}

void ArtworkComponent::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    juce::Path clip;
    clip.addRoundedRectangle (bounds, size * 0.14f);
    g.reduceClipRegion (clip);

    if (artwork.isValid())
    {
        g.drawImage (artwork, bounds, juce::RectanglePlacement::fillDestination);
        return;
    }

    // Placeholder: Swift's accent → black gradient, composed over the panel
    // colour so it is opaque in light and dark.
    const auto base = Theme::colour (*this, panelBackgroundColourId);
    g.setGradientFill (juce::ColourGradient (base.overlaidWith (Theme::colour (*this, accentColourId).withAlpha (0.55f)),
                                             bounds.getTopLeft(),
                                             base.overlaidWith (juce::Colours::black.withAlpha (0.6f)),
                                             bounds.getBottomRight(),
                                             false));
    g.fillRect (bounds);

    g.setColour (juce::Colours::white.withAlpha (0.85f));
    // Image(systemName: "guitars").font(.system(size: size * 0.4)).
    drawIcon (g, Icon::guitars, bounds.withSizeKeepingCentre (size * 0.5f, size * 0.5f), juce::jmax (1.0f, size * 0.03f));
}
} // namespace gc::gui

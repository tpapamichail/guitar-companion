#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
/** Album artwork, or a neutral placeholder (the Swift ArtworkView):
    rounded corners at 14% of the size, image fills the square. */
class ArtworkComponent final : public juce::Component
{
public:
    ArtworkComponent();

    /** Loads the image; a missing or unreadable file shows the placeholder. */
    void setImageFile (const juce::File& file);
    void setImage (const juce::Image& image);
    bool hasArtwork() const { return artwork.isValid(); }

    void paint (juce::Graphics&) override;

private:
    juce::Image artwork;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ArtworkComponent)
};
} // namespace gc::gui

#include "gc/gui/MainComponent.h"

namespace gc::gui
{
MainComponent::MainComponent()
{
    setName ("MainComponent");
    setSize (defaultWidth, defaultHeight);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}
} // namespace gc::gui

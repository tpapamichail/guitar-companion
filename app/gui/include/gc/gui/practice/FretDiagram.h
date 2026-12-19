#pragma once

#include "gc/analysis/GuitarShape.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>
#include <vector>

namespace gc::gui
{
/** Where FretDiagram draws everything for a shape in a given area (Swift
    `FretDiagram` canvas maths), so the drawing can be tested without pixels. */
struct FretDiagramGeometry
{
    struct Dot
    {
        juce::Point<float> centre;
        int finger = 1;
        int string = 0;
    };

    /** Column spacing (strings) and row spacing (frets). */
    float dx = 0, dy = 0;
    float left = 0, top = 0;
    float radius = 0;
    /** Five string gaps × four frets. */
    juce::Rectangle<float> grid;
    /** x of each string, low E first. */
    std::vector<float> stringX;
    /** Height of the × / ○ markers above the nut. */
    float markerY = 0;
    std::vector<int> mutedStrings;
    std::vector<int> openStrings;
    /** Thick nut for shapes starting at fret 1, otherwise the starting fret number. */
    bool showsNut = true;
    std::optional<int> fretNumber;
    std::optional<juce::Rectangle<float>> barre;
    /** Finger dots, except the index finger when it plays the barre. */
    std::vector<Dot> dots;

    static FretDiagramGeometry make (const GuitarShape& shape, juce::Rectangle<float> bounds);
};

/** Four frets, with a nut or a starting fret number. Dots use both colour and
    finger numbers so the fingering also works in monochrome. */
class FretDiagram final : public juce::Component, public juce::SettableTooltipClient
{
public:
    FretDiagram();

    void setShape (const GuitarShape& shape);
    const GuitarShape& shape() const { return currentShape; }

    /** Finger colours from the Swift diagram (index, middle, ring, little). */
    static juce::Colour fingerColour (int finger);

    /** "0, 3, 2, 0, 1, 0" with "muted" for muted strings (accessibility value). */
    static juce::String fretsDescription (const GuitarShape& shape);

    void paint (juce::Graphics&) override;
    /** An image valued with the frets (Swift accessibilityValue). */
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void updateAccessibility();

    GuitarShape currentShape;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FretDiagram)
};
} // namespace gc::gui

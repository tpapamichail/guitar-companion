#pragma once

#include "gc/gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>

/* Small building blocks shared by the practice view, the mixer and the
   transport bar: SF Symbol stand-ins drawn as paths, an icon button and the
   fixed signal colours the Swift views used (.orange, .yellow, .red). */
namespace gc::gui::practice
{
/** Glyphs fitted into `area`, ready to fill. */
namespace glyphs
{
    juce::Path play (juce::Rectangle<float> area);
    juce::Path pause (juce::Rectangle<float> area);
    juce::Path stop (juce::Rectangle<float> area);
    /** "record.circle": a ring with a dot; `filled` for the recording state. */
    juce::Path record (juce::Rectangle<float> area, bool filled);
    juce::Path bookmark (juce::Rectangle<float> area);
    juce::Path clear (juce::Rectangle<float> area);
    juce::Path repeat (juce::Rectangle<float> area);
    juce::Path pencil (juce::Rectangle<float> area);
    juce::Path trash (juce::Rectangle<float> area);
    juce::Path chevron (juce::Rectangle<float> area, bool down);
    juce::Path checkmark (juce::Rectangle<float> area);
    juce::Path speaker (juce::Rectangle<float> area);
    juce::Path metronome (juce::Rectangle<float> area);
    juce::Path sliders (juce::Rectangle<float> area);
    juce::Path note (juce::Rectangle<float> area);
    juce::Path microphone (juce::Rectangle<float> area);
    juce::Path dial (juce::Rectangle<float> area);
    /** "square.and.arrow.up" (Export). */
    juce::Path share (juce::Rectangle<float> area);
    /** "ellipsis.circle" (song options). */
    juce::Path ellipsisCircle (juce::Rectangle<float> area);
    /** "arrow.up.left.and.arrow.down.right" (Focus Mode). */
    juce::Path expand (juce::Rectangle<float> area);
    /** "sidebar.left" (Show Library). */
    juce::Path sidebar (juce::Rectangle<float> area);
    /** "music.quarternote.3" (the key). */
    juce::Path notes (juce::Rectangle<float> area);
    /** "wand.and.stars" (Separate). */
    juce::Path wand (juce::Rectangle<float> area);
    /** "slider.vertical.3" (Mixer). */
    juce::Path mixerSliders (juce::Rectangle<float> area);
} // namespace glyphs

/** System colours of the Swift views that do not change with the theme. */
juce::Colour orange();
juce::Colour yellow();
juce::Colour red();

/** A glyph (and optional text) button. `bordered` paints the SwiftUI
    `.bordered` background through the LookAndFeel; otherwise it is borderless.
    Not toggled by clicks: owners set the toggle state from the model. */
class IconButton : public juce::Button
{
public:
    using Glyph = std::function<juce::Path (juce::Rectangle<float>)>;

    /** What a menu button shows after its content: nothing, the small chevron
        of `.menuStyle(.borderlessButton)`, or the tinted chevron badge of a
        bordered pull-down (`Menu` with `.bordered`). */
    enum class MenuIndicator
    {
        none,
        chevron,
        badge
    };

    IconButton (const juce::String& componentID, Glyph glyph);

    void setGlyph (Glyph glyph);
    /** The text after the glyph (the button text). */
    void setText (const juce::String& text) { setButtonText (text); }
    juce::String text() const { return getButtonText(); }
    void setBordered (bool bordered);
    /** Theme colour of the glyph (default: primary text). */
    void setTint (ThemeColourIds colourId);
    ThemeColourIds tintId() const { return tint; }
    void setMenuIndicator (MenuIndicator indicator);
    MenuIndicator menuIndicator() const { return indicator; }
    /** A fixed glyph colour (overrides the theme tint). */
    void setFixedTint (std::optional<juce::Colour> colour);
    void setGlyphSize (float size);
    /** Draw the glyph after the text (a menu's chevron). */
    void setGlyphTrailing (bool trailing);
    void setFont (juce::Font font);
    /** Width that fits the glyph and the text. */
    int idealWidth() const;
    /** Also names a glyph-only button for screen readers (SwiftUI reads an
        icon button's help), unless the owner gave it a title of its own. */
    void setTooltip (const juce::String& newTooltip) override;

    void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

private:
    Glyph glyph;
    bool isBordered = false;
    ThemeColourIds tint = primaryTextColourId;
    std::optional<juce::Colour> fixedTint;
    float glyphSize = 14.0f;
    bool glyphTrailing = false;
    MenuIndicator indicator = MenuIndicator::none;
    juce::Font font { juce::FontOptions (13.0f) };
};

/** A macOS stepper (NSStepper, SwiftUI `Stepper`): a narrow capsule with an
    up arrow over a down arrow. The arrows are buttons `<id>Up` / `<id>Down`
    that call `onStep (+1 / -1)`. */
class Stepper final : public juce::Component
{
public:
    static constexpr int preferredWidth = 13;
    static constexpr int preferredHeight = 22;

    explicit Stepper (const juce::String& idPrefix);

    std::function<void (int)> onStep;
    juce::Button& upButton() { return *up; }
    juce::Button& downButton() { return *down; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    std::unique_ptr<juce::Button> up, down;
};

/** A choice of a row (the practice preset row, the guitar tones): SwiftUI
    `.buttonStyle(.plain)` on a rounded fill, the tint at 18 % when selected
    (ink text after a check mark), grey otherwise. Owners set the toggle state. */
class ChoiceButton : public juce::Button
{
public:
    explicit ChoiceButton (const juce::String& componentID);
    /** The label font (default: body semibold). */
    void setFont (const juce::Font& newFont);
    const juce::Font& font() const { return labelFont; }
    void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

private:
    juce::Font labelFont;
};

/** Text width in whole points. */
int textWidth (const juce::Font& font, const juce::String& text);
} // namespace gc::gui::practice

#include "gc/gui/focus/FocusMode.h"

#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/practice/PracticeWidgets.h"

namespace gc::gui
{
FocusMetrics FocusMetrics::forMode (bool focusMode)
{
    if (! focusMode)
        return {};
    FocusMetrics m;
    m.detailMaxWidth = 1250;
    m.waveformHeight = 170;
    m.chordLaneHeight = 36;
    m.quickMixHeight = 42;
    m.lyricsHeight = 380;
    m.lyricsFontSize = 32;
    m.songbookFontSize = 23;
    return m;
}

bool showsFocusToggle (const app::AppController& controller, const Uuid& songID)
{
    return controller.focusMode() || controller.loadedSongID() == songID;
}

FocusModeButton::FocusModeButton (app::AppController& c, Uuid id) : controller (c), songID (id)
{
    setComponentID ("focusMode");
    controller.addListener (this);
    gc::Localization::shared().addListener (this);
    update();
}

FocusModeButton::~FocusModeButton()
{
    gc::Localization::shared().removeListener (this);
    controller.removeListener (this);
}

void FocusModeButton::clicked() { controller.setFocusMode (! controller.focusMode()); }

namespace
{
    constexpr float iconSize = 14.0f;
    constexpr float iconGap = 6.0f;
} // namespace

int FocusModeButton::preferredWidth() const
{
    const auto font = Typography::font (TextStyle::body);
    return juce::GlyphArrangement::getStringWidthInt (font, getButtonText()) + static_cast<int> (iconSize + iconGap) + 22;
}

void FocusModeButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), isMouseOverButton,
                                           isButtonDown);
    const auto font = Typography::font (TextStyle::body);
    const auto text = getButtonText();
    const auto textWidth = juce::GlyphArrangement::getStringWidth (font, text);
    auto content = getLocalBounds().toFloat().withSizeKeepingCentre (iconSize + iconGap + textWidth, (float) getHeight());
    g.setColour (Theme::colour (*this, primaryTextColourId).withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f));
    const auto icon = content.removeFromLeft (iconSize).withSizeKeepingCentre (iconSize, iconSize);
    g.fillPath (controller.focusMode() ? practice::glyphs::sidebar (icon) : practice::glyphs::expand (icon.reduced (1.0f)));
    content.removeFromLeft (iconGap);
    g.setFont (font);
    g.drawText (text, content.expanded (2.0f, 0.0f), juce::Justification::centredLeft, false);
}

void FocusModeButton::appControllerChanged() { update(); }
void FocusModeButton::languageChanged() { update(); }

void FocusModeButton::update()
{
    setButtonText (controller.focusMode() ? gc::tr ("Show Library") : gc::tr ("Focus Mode"));
    // The platform's own spelling of the shortcut (⇧⌘F on macOS, Ctrl+Shift+F elsewhere).
    const auto shortcut = juce::KeyPress ('F', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)
                              .getTextDescriptionWithIcons();
    setTooltip (gc::tr ("Toggle focus ({1})", shortcut));
    setVisible (showsFocusToggle (controller, songID));
}
} // namespace gc::gui

#include "gc/gui/focus/FocusMode.h"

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

int FocusModeButton::preferredWidth() const
{
    const auto font = juce::Font (juce::FontOptions (14.0f));
    return juce::GlyphArrangement::getStringWidthInt (font, getButtonText()) + 28;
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

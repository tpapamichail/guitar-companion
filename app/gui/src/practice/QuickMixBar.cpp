#include "gc/gui/practice/QuickMixBar.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Theme.h"
#include "gc/gui/practice/PracticeFormat.h"
#include "gc/gui/practice/PracticeWidgets.h"

namespace gc::gui
{
namespace
{
const juce::Font presetFont() { return Typography::font (TextStyle::body, FontWeight::semibold); }
} // namespace

class QuickMixBar::PresetButton final : public practice::ChoiceButton
{
public:
    explicit PresetButton (PracticePreset p)
        : practice::ChoiceButton ("quickMix." + juce::String (std::string (toString (p)))), preset (p)
    {
        setFont (presetFont());
    }

    const PracticePreset preset;
};

QuickMixBar::QuickMixBar (app::AppController& controller) : app (controller)
{
    setComponentID ("quickMixBar");
    refresh();
}

QuickMixBar::~QuickMixBar() = default;

int QuickMixBar::preferredHeight() const
{
    if (! app.mixer())
        return 0;
    return app.focusMode() ? 42 : 34;
}

juce::Button* QuickMixBar::button (PracticePreset preset) const
{
    for (const auto& b : buttons)
        if (b->preset == preset)
            return b.get();
    return nullptr;
}

void QuickMixBar::refresh()
{
    const auto& mixer = app.mixer();
    const auto wanted = mixer ? quickMixes (mixer->stems()) : std::vector<PracticePreset> {};
    if (wanted != shown)
    {
        // Buttons are only replaced when the set of presets changes (another song),
        // never from inside their own click.
        shown = wanted;
        buttons.clear();
        for (auto preset : shown)
        {
            auto button = std::make_unique<PresetButton> (preset);
            button->onClick = [this, preset] { app.applyPreset (preset); };
            addAndMakeVisible (*button);
            buttons.push_back (std::move (button));
        }
        resized();
    }
    const auto matching = mixer ? matchingPreset (*mixer) : std::nullopt;
    for (auto& b : buttons)
    {
        b->setButtonText (practice::quickMixTitle (b->preset));
        b->setToggleState (matching == b->preset, juce::dontSendNotification);
    }
}

void QuickMixBar::resized()
{
    if (buttons.empty())
        return;
    constexpr int spacing = 6;
    const auto count = static_cast<int> (buttons.size());
    const auto width = (getWidth() - spacing * (count - 1)) / count;
    auto bounds = getLocalBounds();
    for (auto& b : buttons)
    {
        b->setBounds (bounds.removeFromLeft (width));
        bounds.removeFromLeft (spacing);
    }
}
} // namespace gc::gui

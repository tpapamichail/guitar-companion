#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/mixer/ChannelStrip.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace gc::gui
{
/** The loaded song's mixer (Swift `MixerView`): a collapsible panel with the
    mix menu (presets, My Mixes: save, rename, delete), the vocal leveling and
    backing stabilizer switches, and one `ChannelStrip` per stem in practice
    order (guitar first). Collapsed when created in focus mode.

    Mount it under the `PracticeView`. It watches the controller and the
    language and polls the stem meters at 20 Hz. */
class Mixer final : public juce::Component,
                    private app::AppController::Listener,
                    private gc::Localization::Listener,
                    private juce::Timer
{
public:
    explicit Mixer (app::AppController& controller);
    ~Mixer() override;

    int preferredHeight (int width) const;
    std::function<void()> onPreferredHeightChanged;

    void refresh();
    bool isExpanded() const { return expanded; }
    void setExpanded (bool shouldExpand);

    /** Strips in display order. */
    std::vector<StemKind> stripOrder() const;
    ChannelStrip* strip (StemKind kind) const;
    /** The mix menu (presets and My Mixes). */
    juce::PopupMenu mixMenu();
    /** Opens the "Rename Mix" dialog. */
    void renameMix (const SavedMix& mix);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void appControllerChanged() override;
    void languageChanged() override;
    void timerCallback() override;
    std::optional<Song> currentSong() const;
    bool levelingInOneRow (int width) const;
    int levelingHeight (int width) const;

    app::AppController& app;
    bool expanded = true;
    practice::IconButton header, mixButton;
    juce::ToggleButton stabilize, leveling;
    std::vector<std::unique_ptr<ChannelStrip>> strips;
    std::vector<StemKind> order;
    juce::Rectangle<int> stabilizeSpinner, levelingSpinner;
    int lastPreferredHeight = -1;
    std::unique_ptr<juce::AlertWindow> renameDialog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mixer)
};
} // namespace gc::gui

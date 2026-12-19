#pragma once

#include "gc/app/AppController.h"
#include "gc/app/StudioController.h"
#include "gc/gui/studio/StudioWidgets.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace gc::gui
{
/** Record / Stop Recording (Swift RecordButton): red, disabled while recording
    is blocked, with the reason as its tooltip. */
class RecordButton final : public juce::TextButton,
                           private app::StudioController::Listener,
                           private gc::Localization::Listener
{
public:
    explicit RecordButton (app::StudioController& studio);
    ~RecordButton() override;

    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;
    /** Width that fits the icon and the longer of the two titles. */
    int idealWidth() const;

private:
    void studioChanged() override;
    void languageChanged() override;
    void refresh();

    app::StudioController& studio;
};

/** The recorded takes of a song (Swift TakesView): a collapsible card with the
    take count, a progress hint while a take is saved and the record button;
    each take has mute, name and details, volume (0–150 %), Rename… and
    Delete…. Expands by itself when a take is added. For WP14's song detail. */
class TakesView final : public juce::Component,
                        private app::AppController::Listener,
                        private app::StudioController::Listener,
                        private gc::Localization::Listener
{
public:
    TakesView (app::AppController& app, app::StudioController& studio, Uuid songID);
    ~TakesView() override;

    void setSong (const Uuid& songID);
    bool isExpanded() const { return expanded; }
    void setExpanded (bool shouldExpand);

    /** Height for the current state (put it in a layout or Viewport). */
    int preferredHeight() const;

    /** The dialogs' actions: rename (trimmed; empty names are ignored) and delete. */
    void rename (const Uuid& takeID, const juce::String& name);
    void remove (const Uuid& takeID);
    /** Opens the rename dialog / the delete confirmation (asynchronous). */
    void showRename (const Uuid& takeID);
    void showDelete (const Uuid& takeID);

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

    /** Called when preferredHeight() changes. */
    std::function<void()> onHeightChanged;

private:
    class Row;

    void appControllerChanged() override;
    void studioChanged() override;
    void languageChanged() override;
    void refresh();
    std::optional<Take> take (const Uuid& takeID) const;
    void update (const Uuid& takeID, const std::function<void (Take&)>& change);

    app::AppController& app;
    app::StudioController& studio;
    Uuid song;
    bool expanded = false;
    std::size_t lastCount = 0;

    DisclosureButton header { 15.0f }; // .font(.title3.weight(.semibold))
    juce::Label count, savingLabel, emptyLabel;
    RecordButton recordButton;
    std::vector<std::unique_ptr<Row>> rows;
    std::unique_ptr<juce::AlertWindow> dialog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TakesView)
};
} // namespace gc::gui

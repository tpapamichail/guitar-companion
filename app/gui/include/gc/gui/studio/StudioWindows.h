#pragma once

#include "gc/gui/studio/GuitarPanel.h"
#include "gc/support/Localization.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace gc::gui
{
/** The "Guitar" window (Swift `Window(id: "guitar")`): the GuitarPanel in a
    vertical scroll view; 400 × 780 by default, at least 380 × 560. */
class GuitarWindow final : public juce::DocumentWindow, private gc::Localization::Listener
{
public:
    GuitarWindow (app::StudioController& studio, std::function<void()> onClose);
    ~GuitarWindow() override;

    GuitarPanel& panel() { return *guitarPanel; }
    /** The scrolling content (the snapshot target). */
    juce::Component& content() { return *getContentComponent(); }

    void closeButtonPressed() override;
    void lookAndFeelChanged() override;

private:
    class Content;
    void languageChanged() override;

    GuitarPanel* guitarPanel = nullptr;
    std::function<void()> onCloseRequested;
};

/** A plug-in's own editor (or JUCE's generic one when it has none) in a window
    titled with the plug-in's name. Must close before the plug-in instance is
    replaced (StudioRuntime does this). */
class PluginEditorWindow final : public juce::DocumentWindow
{
public:
    PluginEditorWindow (juce::AudioPluginInstance& instance, std::function<void()> onClose);
    ~PluginEditorWindow() override;

    void closeButtonPressed() override;
    juce::AudioProcessorEditor* editor() const;

private:
    std::function<void()> onCloseRequested;
};
} // namespace gc::gui

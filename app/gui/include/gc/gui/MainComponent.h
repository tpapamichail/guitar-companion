#pragma once

#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace gc::gui
{
/** Root component of the main window: the sidebar and the empty library
    (Views/RootView.swift). WP14 replaces the placeholders with the library
    views; the layout, colours and relabelling are the shell's. */
class MainComponent final : public juce::Component, private gc::Localization::Listener
{
public:
    static constexpr int defaultWidth = 1100;
    static constexpr int defaultHeight = 720;
    static constexpr int sidebarWidth = 220;

    MainComponent();
    ~MainComponent() override;

    /** Called by the import buttons (wired to the commands by the app). */
    std::function<void()> onImportAudio, onImportFromWeb;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void languageChanged() override;
    void relabel();

    juce::Label librarySection, studioSection, emptyTitle, emptyText;
    juce::TextButton allSongs, favorites, recent, statistics;
    juce::TextButton sidebarImport, sidebarWeb, importButton, webButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
} // namespace gc::gui

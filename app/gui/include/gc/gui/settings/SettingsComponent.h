#pragma once

#include "gc/app/AppController.h"
#include "gc/app/GpuSupport.h"
#include "gc/hosting/AudioHost.h"
#include "gc/persist/AppearanceSettings.h"
#include "gc/persist/LanguageSettings.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace gc::gui
{
/** What the settings window shows. Sections without their source are left out:
    no app → no AI engine and library sections, no audio host → no audio section. */
struct SettingsContext
{
    gc::persist::LanguageSettings& language;
    gc::persist::AppearanceSettings& appearance;
    app::AppController* app = nullptr;
    hosting::AudioHost* audioHost = nullptr;
    /** Shows a folder or file in the file browser (default juce::File::revealToUser). */
    std::function<void (const juce::File&)> reveal;
    /** "Install GPU support" (Windows/Linux packages); nullptr hides it. */
    app::GpuSupport* gpu = nullptr;
    /** Opens a folder in the file browser (default juce::File::startAsProcess). */
    std::function<void (const juce::File&)> open;
};

/** Port of the Swift SettingsView (a grouped form): app language and
    appearance; Audio (the output device; the guitar input lives in the guitar
    window); AI Engine (status with retry, engine and processor choice with the
    CPU option, models folder, models and whether they are installed); Library
    (folder, worker log); Privacy. Changes apply immediately; labels follow the
    language. Its height follows the content (the window scrolls it). */
class SettingsComponent final : public juce::Component,
                                private gc::Localization::Listener,
                                private app::AppController::Listener,
                                private juce::ChangeListener
{
public:
    explicit SettingsComponent (SettingsContext context, gc::Localization& localization = gc::Localization::shared());
    /** General and privacy sections only (WP12). */
    SettingsComponent (gc::persist::LanguageSettings& language, gc::persist::AppearanceSettings& appearance,
                       gc::Localization& localization = gc::Localization::shared());
    ~SettingsComponent() override;

    int preferredHeight() const;

    /** Asks before the GPU download (default: an OK/Cancel alert); calls `proceed` to start it. */
    std::function<void (std::function<void()> proceed)> confirmGpuInstall;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    struct ModelRow
    {
        std::unique_ptr<juce::Label> name, state;
    };

    void languageChanged() override;
    void appControllerChanged() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void relabel();
    void refresh();
    juce::String tr (const char* key) const;
    juce::Label& addLabel (juce::Label& label, const juce::String& id, bool secondary = false);
    int layout (bool apply);
    static int wrappedLineCount (const juce::Label& label, int maxWidth);
    void reveal (const juce::File& file);
    void openFolder (const juce::File& folder);
    void refreshGpu();
    void startGpuInstall();

    SettingsContext context;
    gc::Localization& localization;

    // General
    juce::Label languageLabel, appearanceLabel;
    juce::ComboBox languageBox;
    std::array<juce::TextButton, 3> appearanceButtons;

    // Audio
    juce::Label audioTitle, audioSystemLabel, outputLabel, audioInfo;
    juce::ComboBox audioSystemBox, outputBox;

    // AI engine
    juce::Label engineTitle, workerStatus, backendLabel, deviceLabel, deviceHelp, modelsLabel;
    juce::TextButton retryButton;
    juce::ComboBox backendBox, deviceBox;
    juce::HyperlinkButton modelsFolder;
    std::vector<ModelRow> modelRows;
    juce::Label gpuLabel, gpuText;
    juce::TextButton gpuInstall, gpuCancel;

    // Library
    juce::Label libraryTitle, libraryLabel;
    juce::HyperlinkButton libraryFolder;
    juce::TextButton workerLogButton;

    // Privacy
    juce::Label privacyTitle, privacyText;

    std::vector<juce::Rectangle<int>> sections;
    bool updating = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsComponent)
};
} // namespace gc::gui

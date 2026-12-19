#pragma once

#include "gc/app/AppControllerSupport.h"
#include "gc/app/StudioController.h"
#include "gc/hosting/AudioHost.h"
#include "gc/hosting/PluginCatalog.h"

namespace gc::gui
{
/** The studio's StudioAudio and the app's AudioOutput on top of the audio
    host and the plug-in catalog (WP9). Message thread, except scanPlugins(),
    which the StudioController runs in the background. */
class HostStudioAudio final : public app::StudioAudio, public app::AudioOutput
{
public:
    HostStudioAudio (hosting::AudioHost& host, hosting::PluginCatalog& catalog);

    // StudioAudio
    std::vector<app::StudioInputDevice> inputDevices() override;
    std::string defaultInputName() override;
    void apply (const RigSettings& settings) override;
    std::shared_ptr<studio::SessionInput> makeInput() override;
    double monitoringLatency() override;
    std::vector<studio::TunerStream::Update> pollTuner() override;
    double captureSampleRate() override;
    std::optional<studio::TakeAlignment> takeAlignment (double userCorrectionSeconds) override;
    void attachRecorder (std::shared_ptr<studio::TakeRecorder> recorder) override;
    void detachRecorder() override;
    std::vector<app::StudioPlugin> plugins() override;
    void scanPlugins() override;
    void loadPlugin (const std::optional<PluginReference>& reference) override;
    bool hasPlugin() override;

    // AudioOutput: the device runs at the song's rate (unity playback stays bit-exact).
    void songLoaded (double sampleRate) override;
    void songUnloaded() override;

    /** Called before the inserted plug-in is replaced or removed (its editor must close first). */
    std::function<void()> beforePluginChange;

    /** The inserted plug-in, for its editor; nullptr when the slot is empty. */
    juce::AudioPluginInstance* pluginInstance() const;

    hosting::AudioHost& audioHost() { return host; }
    hosting::PluginCatalog& pluginCatalog() { return catalog; }

private:
    hosting::AudioHost& host;
    hosting::PluginCatalog& catalog;
};
} // namespace gc::gui

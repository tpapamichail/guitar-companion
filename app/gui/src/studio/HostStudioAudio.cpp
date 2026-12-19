#include "gc/gui/studio/HostStudioAudio.h"

#include "gc/hosting/DeviceList.h"
#include "gc/support/Localization.h"

#include <stdexcept>

namespace gc::gui
{
HostStudioAudio::HostStudioAudio (hosting::AudioHost& audioHost, hosting::PluginCatalog& pluginCatalog)
    : host (audioHost), catalog (pluginCatalog)
{
}

std::vector<app::StudioInputDevice> HostStudioAudio::inputDevices()
{
    // The input must belong to the device type the output uses.
    const auto type = host.deviceManager().getCurrentAudioDeviceType().toStdString();
    std::vector<app::StudioInputDevice> result;
    for (const auto& device : hosting::DeviceList::inputs (host.deviceManager()))
        if (type.empty() || device.typeName == type)
            result.push_back ({ device.name, device.inputChannels });
    return result;
}

std::string HostStudioAudio::defaultInputName() { return hosting::DeviceList::defaultInputName (host.deviceManager()); }

void HostStudioAudio::apply (const RigSettings& settings)
{
    // An input that cannot open now reports its error when the session starts it.
    host.applyRigSettings (settings);
}

std::shared_ptr<studio::SessionInput> HostStudioAudio::makeInput() { return host.makeSessionInput(); }

double HostStudioAudio::monitoringLatency() { return host.latency().monitoringSeconds(); }

std::vector<studio::TunerStream::Update> HostStudioAudio::pollTuner() { return host.pollTuner(); }

double HostStudioAudio::captureSampleRate() { return host.status().sampleRate; }

std::optional<studio::TakeAlignment> HostStudioAudio::takeAlignment (double userCorrectionSeconds)
{
    return host.takeAlignment (userCorrectionSeconds);
}

void HostStudioAudio::attachRecorder (std::shared_ptr<studio::TakeRecorder> recorder)
{
    host.attachRecorder (std::move (recorder));
}

void HostStudioAudio::detachRecorder() { host.detachRecorder(); }

std::vector<app::StudioPlugin> HostStudioAudio::plugins()
{
    std::vector<app::StudioPlugin> result;
    for (const auto& description : catalog.effects())
        result.push_back ({ hosting::PluginCatalog::reference (description), description.name.toStdString(),
                            description.manufacturerName.toStdString() });
    return result;
}

void HostStudioAudio::scanPlugins() { catalog.scan(); }

void HostStudioAudio::loadPlugin (const std::optional<PluginReference>& reference)
{
    if (! reference)
    {
        if (beforePluginChange)
            beforePluginChange();
        host.pluginSlot().clear();
        return;
    }
    const auto description = catalog.find (*reference);
    if (! description)
        throw std::runtime_error (gc::tr ("The plug-in is not installed or was not found by the last scan.").toStdString());
    const auto status = host.status();
    juce::String error;
    auto instance = catalog.createInstance (*description, status.sampleRate > 0 ? status.sampleRate : 48000.0,
                                            status.bufferFrames > 0 ? status.bufferFrames : 512, error);
    if (instance == nullptr)
        throw std::runtime_error (gc::tr ("The plug-in could not be loaded: {1}", error).toStdString());
    if (beforePluginChange)
        beforePluginChange();
    if (! host.pluginSlot().load (std::move (instance)))
        throw std::runtime_error (gc::tr ("The plug-in has no mono or stereo layout the guitar rig can use.").toStdString());
}

bool HostStudioAudio::hasPlugin() { return ! host.pluginSlot().isEmpty(); }

void HostStudioAudio::songLoaded (double sampleRate)
{
    if (sampleRate > 0)
        host.setSampleRate (sampleRate);
}

void HostStudioAudio::songUnloaded() {}

juce::AudioPluginInstance* HostStudioAudio::pluginInstance() const { return host.pluginSlot().instance(); }
} // namespace gc::gui

#include "gc/hosting/DeviceList.h"

#include <algorithm>
#include <memory>

namespace gc::hosting
{
std::vector<std::string> InputDevice::channelLabels() const
{
    std::vector<std::string> labels;
    for (int channel = 1; channel <= std::max (1, inputChannels); ++channel)
        labels.push_back ("Input " + std::to_string (channel));
    return labels;
}

namespace DeviceList
{
    namespace
    {
        std::vector<InputDevice> inputsOf (juce::AudioIODeviceType& type)
        {
            type.scanForDevices();
            std::vector<InputDevice> result;
            for (const auto& name : type.getDeviceNames (true))
            {
                // Types without separate inputs name full-duplex devices; ask for both ends.
                const auto output = type.hasSeparateInputsAndOutputs() ? juce::String() : name;
                std::unique_ptr<juce::AudioIODevice> device (type.createDevice (output, name));
                const int channels = device != nullptr ? device->getInputChannelNames().size() : 0;
                if (channels > 0)
                    result.push_back ({ type.getTypeName().toStdString(), name.toStdString(), channels });
            }
            return result;
        }
    } // namespace

    std::vector<InputDevice> inputs (juce::AudioDeviceManager& manager)
    {
        std::vector<InputDevice> result;
        for (auto* type : manager.getAvailableDeviceTypes())
            for (auto& device : inputsOf (*type))
                result.push_back (std::move (device));
        return result;
    }

    std::optional<InputDevice> input (juce::AudioDeviceManager& manager, const std::string& name)
    {
        const auto all = inputs (manager);
        const auto current = manager.getCurrentAudioDeviceType().toStdString();
        const auto matches = [&] (const InputDevice& d, bool sameType)
        { return d.name == name && (! sameType || d.typeName == current); };
        for (const bool sameType : { true, false })
            for (const auto& device : all)
                if (matches (device, sameType))
                    return device;
        return std::nullopt;
    }

    std::string defaultInputName (juce::AudioDeviceManager& manager)
    {
        auto* type = manager.getCurrentDeviceTypeObject();
        if (type == nullptr && ! manager.getAvailableDeviceTypes().isEmpty())
            type = manager.getAvailableDeviceTypes().getFirst();
        if (type == nullptr)
            return {};
        type->scanForDevices();
        const auto names = type->getDeviceNames (true);
        const auto index = type->getDefaultDeviceIndex (true);
        return juce::isPositiveAndBelow (index, names.size()) ? names[index].toStdString() : std::string();
    }
} // namespace DeviceList
} // namespace gc::hosting

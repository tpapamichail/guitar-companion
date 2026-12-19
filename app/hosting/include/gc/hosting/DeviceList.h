#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

#include <optional>
#include <string>
#include <vector>

namespace gc::hosting
{
/** An audio input device (port of AudioDevices.swift's AudioDevice). JUCE
    names devices per device type; the name is what RigSettings stores
    (`inputDeviceName`). */
struct InputDevice
{
    std::string typeName;
    std::string name;
    int inputChannels = 0;

    /** "Input 1" … "Input n" (at least one label). */
    std::vector<std::string> channelLabels() const;

    friend bool operator== (const InputDevice&, const InputDevice&) = default;
};

/** Read-only queries of the audio devices a juce::AudioDeviceManager knows.
    Message thread. */
namespace DeviceList
{
    /** Every device with at least one input, for each device type of `manager`
        (devices are created briefly to count their channels). */
    std::vector<InputDevice> inputs (juce::AudioDeviceManager& manager);
    /** The input named `name` (in the current device type first), or nullopt. */
    std::optional<InputDevice> input (juce::AudioDeviceManager& manager, const std::string& name);
    /** The default input device name of the current device type (empty if none). */
    std::string defaultInputName (juce::AudioDeviceManager& manager);
} // namespace DeviceList
} // namespace gc::hosting

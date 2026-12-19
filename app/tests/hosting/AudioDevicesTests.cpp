// Port of AudioDevicesTests.swift against DeviceList (JUCE device types), plus
// deterministic checks with the manual test device type.
#include <catch2/catch_test_macros.hpp>

#include "TestAudioDevice.h"

#include "gc/hosting/DeviceList.h"

#include <set>
#include <utility>

using gc::hosting::InputDevice;
namespace DeviceList = gc::hosting::DeviceList;

TEST_CASE ("AudioDevices: lists input devices with channels", "[hosting][devices]")
{
    juce::AudioDeviceManager manager;
    const auto inputs = DeviceList::inputs (manager);
    // The Swift test assumes a built-in microphone; CI machines may have no input.
    if (inputs.empty())
        SKIP ("this machine has no audio input device");
    std::set<std::pair<std::string, std::string>> keys;
    for (const auto& device : inputs)
    {
        CHECK (device.inputChannels > 0);
        CHECK_FALSE (device.name.empty());
        CHECK_FALSE (device.typeName.empty());
        keys.insert ({ device.typeName, device.name });
    }
    CHECK (keys.size() == inputs.size());
    const auto& first = inputs.front();
    const auto found = DeviceList::input (manager, first.name);
    REQUIRE (found.has_value());
    CHECK (found->name == first.name);
    CHECK_FALSE (DeviceList::input (manager, "no-such-device").has_value());
}

TEST_CASE ("AudioDevices: channel labels are one-based", "[hosting][devices]")
{
    const InputDevice device { "CoreAudio", "Interface", 2 };
    CHECK (device.channelLabels() == std::vector<std::string> { "Input 1", "Input 2" });
    const InputDevice none { "CoreAudio", "Odd", 0 };
    CHECK (none.channelLabels() == std::vector<std::string> { "Input 1" });
}

TEST_CASE ("AudioDevices: inputs of a device type with separate inputs", "[hosting][devices]")
{
    juce::AudioDeviceManager manager;
    manager.addAudioDeviceType (std::make_unique<gc::test::ManualDeviceType>());
    const auto inputs = DeviceList::inputs (manager);
    REQUIRE (inputs.size() == 2);
    CHECK (inputs[0] == InputDevice { "GC Test", "GC Test Input", 2 });
    CHECK (inputs[1] == InputDevice { "GC Test", "GC Test Mic", 1 });
    CHECK (DeviceList::input (manager, "GC Test Mic")->inputChannels == 1);
    CHECK_FALSE (DeviceList::input (manager, "GC Test Output").has_value());
    CHECK (DeviceList::defaultInputName (manager) == "GC Test Input");
}

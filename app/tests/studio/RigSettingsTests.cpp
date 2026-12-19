// Port of RigSettingsTests (GuitarRigTests.swift) and the rig tone test of
// StudioExperienceTests, plus the Swift-written rig fixtures.
#include <catch2/catch_test_macros.hpp>

#include "persist/GoldenFiles.h"

#include "gc/persist/JsonFields.h"
#include "gc/persist/JsonNumbers.h"
#include "gc/studio/RigSettings.h"

#include <limits>

using gc::RigSettings;
using nlohmann::json;

TEST_CASE ("RigSettings: presets differ", "[studio][rig]")
{
    CHECK (RigSettings::preset (RigSettings::Preset::clean).drive == 0);
    CHECK (RigSettings::preset (RigSettings::Preset::crunch).drive > 0);
    CHECK (RigSettings::preset (RigSettings::Preset::lead).drive > RigSettings::preset (RigSettings::Preset::crunch).drive);
    CHECK (RigSettings::preset (RigSettings::Preset::lead).delayMix > 0);
}

TEST_CASE ("RigSettings: decodes older documents", "[studio][rig]")
{
    const auto s = gc::decodeRigSettings (json::parse (R"({"drive":0.4})"));
    CHECK (s.drive == 0.4f);
    CHECK (s.monitoring == RigSettings().monitoring);
    const auto lead = RigSettings::preset (RigSettings::Preset::lead);
    CHECK (gc::decodeRigSettings (json::parse (gc::encodeRigSettings (lead).dump())) == lead);
}

TEST_CASE ("RigSettings: clamps values", "[studio][rig]")
{
    RigSettings s;
    s.drive = 3;
    s.inputGainDB = 100;
    s.treble = -40;
    s.bufferFrames = 4;
    s.latencyNudgeMS = 900;
    s.inputChannel = -2;
    s.delayTime = 9;
    const auto c = s.clamped();
    CHECK (c.drive == 1);
    CHECK (c.inputGainDB == RigSettings::gainMax);
    CHECK (c.treble == RigSettings::toneMin);
    CHECK (c.bufferFrames == 32);
    CHECK (c.latencyNudgeMS == 200);
    CHECK (c.inputChannel == 0);
    CHECK (c.delayTime == RigSettings::delayTimeMax);
}

TEST_CASE ("StudioExperience: preset tracks edits and keeps input and listening level", "[studio][rig]")
{
    RigSettings rig;
    rig.inputDeviceUID = "USB";
    rig.inputDeviceName = "USB Interface";
    rig.pluginID = gc::PluginReference { "VST3", "VST3-Gain-1234" };
    rig.inputChannel = 2;
    rig.bufferFrames = 256;
    rig.latencyNudgeMS = 12;
    rig.monitoring = false;
    rig.outputVolume = 0.24f;
    for (auto preset : RigSettings::allPresets)
    {
        auto changed = rig.applyingTone (preset);
        CHECK (changed.activeTone() == preset);
        CHECK (changed.inputDeviceUID == "USB");
        CHECK (changed.inputDeviceName == "USB Interface");
        CHECK (changed.pluginID == rig.pluginID);
        CHECK (changed.inputChannel == 2);
        CHECK (changed.bufferFrames == 256);
        CHECK (changed.latencyNudgeMS == 12);
        CHECK_FALSE (changed.monitoring);
        CHECK (changed.outputVolume == 0.24f);
        changed.treble = -10;
        CHECK_FALSE (changed.activeTone().has_value());
    }
}

namespace
{
RigSettings fullRig()
{
    auto rig = RigSettings::preset (RigSettings::Preset::crunch);
    rig.inputGainDB = -3.5f;
    rig.latencyNudgeMS = 12.25;
    rig.inputChannel = 1;
    rig.inputDeviceUID = "AppleUSBAudioEngine:Focusrite:1";
    rig.bufferFrames = 256;
    rig.monitoring = false;
    rig.plugin = gc::AudioUnitTriple { 0x61756678, 0x61626364, 0x44656D6F };
    return rig;
}
} // namespace

TEST_CASE ("RigSettings: reads and writes the Swift documents", "[studio][rig][persist]")
{
    const auto lead = json::parse (gc::test::readGolden ("rig-lead.json"));
    CHECK (gc::decodeRigSettings (lead) == RigSettings::preset (RigSettings::Preset::lead));
    CHECK (gc::encodeRigSettings (RigSettings::preset (RigSettings::Preset::lead)) == lead);

    const auto full = json::parse (gc::test::readGolden ("rig-full.json"));
    CHECK (gc::decodeRigSettings (full) == fullRig());
    CHECK (gc::encodeRigSettings (fullRig()) == full);
}

TEST_CASE ("RigSettings: JUCE-only keys are written only when set", "[studio][rig][persist]")
{
    auto rig = fullRig();
    CHECK_FALSE (gc::encodeRigSettings (rig).contains ("pluginID"));
    CHECK_FALSE (gc::encodeRigSettings (RigSettings()).contains ("plugin"));
    CHECK_FALSE (gc::encodeRigSettings (RigSettings()).contains ("inputDeviceUID"));
    rig.inputDeviceName = "Scarlett 2i2";
    rig.pluginID = gc::PluginReference { "VST3", "VST3-Gain-abc" };
    const auto document = gc::encodeRigSettings (rig);
    CHECK (document.at ("inputDeviceName") == "Scarlett 2i2");
    CHECK (document.at ("pluginID") == json::parse (R"({"format":"VST3","identifier":"VST3-Gain-abc"})"));
    CHECK (gc::decodeRigSettings (document) == rig);
}

TEST_CASE ("RigSettings: C++-written golden files are current", "[studio][rig][persist][golden]")
{
    auto rig = fullRig();
    rig.inputDeviceName = "Scarlett 2i2";
    rig.pluginID = gc::PluginReference { "AudioUnit", "AudioUnit:Effects/aufx,abcd,Demo" };
    const std::vector<std::pair<std::string, RigSettings>> files {
        { "cpp/rig-lead.json", RigSettings::preset (RigSettings::Preset::lead) },
        { "cpp/rig-full.json", rig },
    };
    for (const auto& [name, settings] : files)
    {
        const auto written = gc::encodeRigSettings (settings).dump (2);
        if (gc::test::updatingGolden())
            gc::test::writeGolden (name, written + "\n");
        CHECK (gc::test::readGolden (name) == written + "\n");
    }
}

TEST_CASE ("RigSettings: strict types like Swift", "[studio][rig][persist]")
{
    CHECK_THROWS_AS (gc::decodeRigSettings (json::parse (R"({"plugin":{"type":4294967296,"subtype":1,"manufacturer":1}})")),
                     gc::persist::DecodeError);
    CHECK_THROWS_AS (gc::decodeRigSettings (json::parse (R"({"plugin":{"type":-1,"subtype":1,"manufacturer":1}})")),
                     gc::persist::DecodeError);
    CHECK_THROWS_AS (gc::decodeRigSettings (json::parse (R"({"plugin":{"type":1,"subtype":1}})")), gc::persist::DecodeError);
    CHECK_THROWS_AS (gc::decodeRigSettings (json::parse (R"({"monitoring":1})")), gc::persist::DecodeError);
    CHECK_THROWS_AS (gc::decodeRigSettings (json::parse (R"({"pluginID":{"format":"VST3"}})")), gc::persist::DecodeError);
    CHECK_THROWS_AS (gc::decodeRigSettings (json::parse ("[]")), gc::persist::DecodeError);
    CHECK (gc::decodeRigSettings (json::parse (R"({"plugin":null,"futureKey":1})")) == RigSettings());
    RigSettings bad;
    bad.drive = std::numeric_limits<float>::quiet_NaN();
    CHECK_THROWS_AS (gc::encodeRigSettings (bad), gc::persist::EncodeError);
}

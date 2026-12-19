#include "gc/studio/RigSettings.h"

#include "gc/persist/JsonFields.h"
#include "gc/persist/JsonNumbers.h"

#include <algorithm>

namespace gc
{
namespace
{
    template <typename T>
    T clampedValue (T value, T low, T high)
    {
        return std::min (std::max (value, low), high);
    }
} // namespace

RigSettings RigSettings::preset (Preset preset)
{
    RigSettings s;
    switch (preset)
    {
        case Preset::clean:
            s.mid = 1;
            s.treble = 2;
            s.reverbMix = 0.15f;
            break;
        case Preset::crunch:
            s.drive = 0.45f;
            s.bass = 1;
            s.mid = 3;
            s.reverbMix = 0.12f;
            break;
        case Preset::lead:
            s.drive = 0.8f;
            s.mid = 4;
            s.treble = 1;
            s.delayMix = 0.25f;
            s.delayTime = 0.38;
            s.delayFeedback = 0.35f;
            s.reverbMix = 0.2f;
            break;
    }
    return s;
}

RigSettings RigSettings::applyingTone (Preset tone) const
{
    auto result = preset (tone);
    result.inputDeviceUID = inputDeviceUID;
    result.inputDeviceName = inputDeviceName;
    result.inputChannel = inputChannel;
    result.bufferFrames = bufferFrames;
    result.latencyNudgeMS = latencyNudgeMS;
    result.monitoring = monitoring;
    result.outputVolume = outputVolume;
    result.plugin = plugin;
    result.pluginID = pluginID;
    return result;
}

std::optional<RigSettings::Preset> RigSettings::activeTone() const
{
    for (auto tone : allPresets)
        if (applyingTone (tone) == *this)
            return tone;
    return std::nullopt;
}

RigSettings RigSettings::clamped() const
{
    auto s = *this;
    s.inputGainDB = clampedValue (s.inputGainDB, gainMin, gainMax);
    s.bass = clampedValue (s.bass, toneMin, toneMax);
    s.mid = clampedValue (s.mid, toneMin, toneMax);
    s.treble = clampedValue (s.treble, toneMin, toneMax);
    s.drive = clampedValue (s.drive, 0.0f, 1.0f);
    s.delayMix = clampedValue (s.delayMix, 0.0f, 1.0f);
    s.delayTime = clampedValue (s.delayTime, delayTimeMin, delayTimeMax);
    s.delayFeedback = clampedValue (s.delayFeedback, 0.0f, 0.9f);
    s.reverbMix = clampedValue (s.reverbMix, 0.0f, 1.0f);
    s.outputVolume = clampedValue (s.outputVolume, 0.0f, 1.0f);
    s.latencyNudgeMS = clampedValue (s.latencyNudgeMS, -200.0, 200.0);
    s.inputChannel = std::max (0, s.inputChannel);
    s.bufferFrames = clampedValue (s.bufferFrames, 32, 2048);
    return s;
}

std::string toString (RigSettings::Preset preset)
{
    switch (preset)
    {
        case RigSettings::Preset::clean: return "clean";
        case RigSettings::Preset::crunch: return "crunch";
        case RigSettings::Preset::lead: return "lead";
    }
    return "";
}

nlohmann::json encodeRigSettings (const RigSettings& s)
{
    using persist::jsonNumber;
    nlohmann::json object { { "inputGainDB", jsonNumber (s.inputGainDB) },
                            { "bass", jsonNumber (s.bass) },
                            { "mid", jsonNumber (s.mid) },
                            { "treble", jsonNumber (s.treble) },
                            { "drive", jsonNumber (s.drive) },
                            { "delayMix", jsonNumber (s.delayMix) },
                            { "delayTime", jsonNumber (s.delayTime) },
                            { "delayFeedback", jsonNumber (s.delayFeedback) },
                            { "reverbMix", jsonNumber (s.reverbMix) },
                            { "outputVolume", jsonNumber (s.outputVolume) },
                            { "monitoring", s.monitoring },
                            { "latencyNudgeMS", jsonNumber (s.latencyNudgeMS) },
                            { "inputChannel", s.inputChannel },
                            { "bufferFrames", s.bufferFrames } };
    if (s.inputDeviceUID)
        object["inputDeviceUID"] = *s.inputDeviceUID;
    if (s.plugin)
        object["plugin"] = { { "type", s.plugin->type }, { "subtype", s.plugin->subtype }, { "manufacturer", s.plugin->manufacturer } };
    if (s.inputDeviceName)
        object["inputDeviceName"] = *s.inputDeviceName;
    if (s.pluginID)
        object["pluginID"] = { { "format", s.pluginID->format }, { "identifier", s.pluginID->identifier } };
    return object;
}

RigSettings decodeRigSettings (const nlohmann::json& value)
{
    using namespace persist;
    const Fields f (value, "rigSettings");
    const RigSettings d;
    RigSettings s;
    s.inputGainDB = f.optional ("inputGainDB", readFloat).value_or (d.inputGainDB);
    s.bass = f.optional ("bass", readFloat).value_or (d.bass);
    s.mid = f.optional ("mid", readFloat).value_or (d.mid);
    s.treble = f.optional ("treble", readFloat).value_or (d.treble);
    s.drive = f.optional ("drive", readFloat).value_or (d.drive);
    s.delayMix = f.optional ("delayMix", readFloat).value_or (d.delayMix);
    s.delayTime = f.optional ("delayTime", readDouble).value_or (d.delayTime);
    s.delayFeedback = f.optional ("delayFeedback", readFloat).value_or (d.delayFeedback);
    s.reverbMix = f.optional ("reverbMix", readFloat).value_or (d.reverbMix);
    s.outputVolume = f.optional ("outputVolume", readFloat).value_or (d.outputVolume);
    s.monitoring = f.optional ("monitoring", readBool).value_or (d.monitoring);
    s.latencyNudgeMS = f.optional ("latencyNudgeMS", readDouble).value_or (d.latencyNudgeMS);
    s.inputChannel = f.optional ("inputChannel", readInt).value_or (d.inputChannel);
    s.inputDeviceUID = f.optional ("inputDeviceUID", readString);
    s.bufferFrames = f.optional ("bufferFrames", readInt).value_or (d.bufferFrames);
    s.plugin = f.optional ("plugin", [] (const nlohmann::json& v, const std::string& path)
                           {
                               const Fields p (v, path);
                               return AudioUnitTriple { p.required ("type", readUInt32), p.required ("subtype", readUInt32),
                                                        p.required ("manufacturer", readUInt32) };
                           });
    s.inputDeviceName = f.optional ("inputDeviceName", readString);
    s.pluginID = f.optional ("pluginID", [] (const nlohmann::json& v, const std::string& path)
                             {
                                 const Fields p (v, path);
                                 return PluginReference { p.required ("format", readString), p.required ("identifier", readString) };
                             });
    return s;
}
} // namespace gc

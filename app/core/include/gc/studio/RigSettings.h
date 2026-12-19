#pragma once

#include "gc/support/Warnings.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
/** The Swift app's Audio Unit reference (`AudioComponentDescription` triple),
    kept so macOS settings stay interchangeable. Persisted as `plugin`. */
struct AudioUnitTriple
{
    std::uint32_t type = 0;
    std::uint32_t subtype = 0;
    std::uint32_t manufacturer = 0;

    friend bool operator== (const AudioUnitTriple&, const AudioUnitTriple&) = default;
};

/** A plug-in on any OS: format ("VST3", "AudioUnit", "LV2") and
    `PluginDescription::createIdentifierString()`. Persisted as `pluginID`
    (JUCE app only; the Swift decoder ignores it). */
struct PluginReference
{
    std::string format;
    std::string identifier;

    friend bool operator== (const PluginReference&, const PluginReference&) = default;
};

/** Guitar input and effect settings. Persisted per user, not per song
    (`rigSettings` in settings.json, plan §4.7). */
struct RigSettings
{
    enum class Preset
    {
        clean,
        crunch,
        lead
    };
    static constexpr std::array<Preset, 3> allPresets { Preset::clean, Preset::crunch, Preset::lead };

    static constexpr float gainMin = -24, gainMax = 24;
    static constexpr float toneMin = -12, toneMax = 12;
    static constexpr double delayTimeMin = 0.05, delayTimeMax = 1.5;

    /** Input gain in dB, before the effects. */
    float inputGainDB = 0;
    /** Tone controls in dB. */
    float bass = 0;
    float mid = 0;
    float treble = 0;
    /** Distortion amount 0…1 (0 bypasses it). */
    float drive = 0;
    /** Delay wet mix 0…1 (0 bypasses it), time in seconds, feedback 0…0.9. */
    float delayMix = 0;
    double delayTime = 0.35;
    float delayFeedback = 0.3f;
    /** Reverb wet mix 0…1 (0 bypasses it). */
    float reverbMix = 0;
    /** Monitoring volume 0…1. */
    float outputVolume = 0.8f;
    /** Hear the processed guitar. Recording works either way. */
    bool monitoring = true;
    /** Extra recording offset in milliseconds, added to the measured latency. */
    double latencyNudgeMS = 0;
    /** Device input channel (0-based) used as the guitar input. */
    int inputChannel = 0;
    /** Swift: Core Audio UID of the input device (nil = system default). */
    std::optional<std::string> inputDeviceUID;
    /** Preferred I/O buffer size in frames (smaller = lower latency). */
    int bufferFrames = 128;
    /** Swift's optional Audio Unit inserted after the built-in effects. */
    std::optional<AudioUnitTriple> plugin;
    /** JUCE app: input device name as JUCE reports it. */
    std::optional<std::string> inputDeviceName;
    /** JUCE app: optional plug-in inserted after the built-in effects. */
    std::optional<PluginReference> pluginID;

    static RigSettings preset (Preset preset);
    /** Change the tone without changing interface, plug-in or monitoring volume. */
    RigSettings applyingTone (Preset preset) const;
    std::optional<Preset> activeTone() const;
    /** Every value limited to its valid range. */
    RigSettings clamped() const;

    friend bool operator== (const RigSettings&, const RigSettings&) = default;
};

/** Raw values "clean", "crunch", "lead". */
std::string toString (RigSettings::Preset preset);

/** Keys as Swift's synthesized encoder writes them, plus `inputDeviceName` and
    `pluginID` when set. @throws gc::persist::EncodeError for non-finite values. */
nlohmann::json encodeRigSettings (const RigSettings& settings);
/** Every key optional (defaults above), types strict like Swift.
    @throws gc::persist::DecodeError */
RigSettings decodeRigSettings (const nlohmann::json& value);
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE

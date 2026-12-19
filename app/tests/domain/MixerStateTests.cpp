// Port of MixerStateTests.swift (+ StudioExperienceTests practice order).
#include <catch2/catch_test_macros.hpp>

#include "gc/domain/MixerState.h"
#include "gc/domain/PracticeData.h"

using gc::MixerState;
using gc::StemKind;

namespace
{
const std::vector<StemKind> stems { StemKind::vocals, StemKind::instrumental };
}

TEST_CASE ("MixerState: default gain is unity for every stem", "[domain][mixer]")
{
    const MixerState mixer (stems);
    CHECK (mixer.effectiveGain (StemKind::vocals) == 1);
    CHECK (mixer.effectiveGain (StemKind::instrumental) == 1);
}

TEST_CASE ("MixerState: volume scales gain", "[domain][mixer]")
{
    MixerState mixer (stems);
    mixer[StemKind::vocals].volume = 0.25f;
    CHECK (mixer.effectiveGain (StemKind::vocals) == 0.25f);
}

TEST_CASE ("MixerState: muted stem is silent", "[domain][mixer]")
{
    MixerState mixer (stems);
    mixer[StemKind::vocals].isMuted = true;
    CHECK (mixer.effectiveGain (StemKind::vocals) == 0);
    CHECK (mixer.effectiveGain (StemKind::instrumental) == 1);
}

TEST_CASE ("MixerState: solo silences non-soloed stems", "[domain][mixer]")
{
    MixerState mixer (stems);
    mixer[StemKind::vocals].isSoloed = true;
    CHECK (mixer.effectiveGain (StemKind::vocals) == 1);
    CHECK (mixer.effectiveGain (StemKind::instrumental) == 0);
}

TEST_CASE ("MixerState: mute wins over solo", "[domain][mixer]")
{
    MixerState mixer (stems);
    mixer[StemKind::vocals].isSoloed = true;
    mixer[StemKind::vocals].isMuted = true;
    CHECK (mixer.effectiveGain (StemKind::vocals) == 0);
}

TEST_CASE ("MixerState: volume is clamped to a safe range", "[domain][mixer]")
{
    MixerState mixer (stems);
    mixer[StemKind::vocals].volume = 7;
    CHECK (mixer.effectiveGain (StemKind::vocals) == MixerState::maxVolume);
    mixer[StemKind::vocals].volume = -1;
    CHECK (mixer.effectiveGain (StemKind::vocals) == 0);
}

TEST_CASE ("MixerState: saved mixes carry leveling and stabilisation", "[domain][mixer]")
{
    // The Swift test also checks ExportSelection (ported with the export work package).
    MixerState mixer (stems);
    mixer[StemKind::vocals].volume = 0.5f;
    mixer[StemKind::instrumental].isMuted = true;
    mixer.masterVolume = 0.8f;
    mixer.stabilizeBacking = true;
    mixer.vocalLeveling = true;
    const auto saved = gc::SavedMix::make ("Backing", mixer);
    CHECK (MixerState (stems).applying (saved).vocalLeveling);
    CHECK (MixerState (stems).applying (saved).stabilizeBacking);
}

TEST_CASE ("MixerState: reading a missing stem does not add it", "[domain][mixer]")
{
    const MixerState mixer (stems);
    CHECK (mixer[StemKind::guitar] == gc::ChannelState());
    CHECK (mixer.isRouted (StemKind::guitar));
    CHECK (mixer.stems() == stems);
    MixerState editable (stems);
    editable[StemKind::guitar].isMuted = true;
    CHECK (editable.stems() == std::vector<StemKind> { StemKind::vocals, StemKind::instrumental, StemKind::guitar });
}

TEST_CASE ("StudioExperience: guitar is first in the mixer without changing export order", "[domain][mixer]")
{
    const MixerState mixer ({ StemKind::drums, StemKind::guitar, StemKind::vocals, StemKind::bass });
    CHECK (mixer.practiceOrder()
           == std::vector<StemKind> { StemKind::guitar, StemKind::vocals, StemKind::drums, StemKind::bass });
    CHECK (mixer.stems() == std::vector<StemKind> { StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar });
    const MixerState two (stems);
    CHECK (two.practiceOrder() == two.stems());
}

#include "gc/persist/SongCodec.h"

TEST_CASE ("MixerState: round-trips through JSON", "[domain][mixer][persist]")
{
    MixerState mixer (stems);
    mixer[StemKind::vocals].volume = 0.5f;
    mixer[StemKind::instrumental].isMuted = true;
    mixer.masterVolume = 0.8f;
    mixer.stabilizeBacking = true;
    mixer.vocalLeveling = true;
    const auto data = gc::persist::encodeMixerState (mixer).dump();
    CHECK (gc::persist::decodeMixerState (nlohmann::json::parse (data)) == mixer);
}

TEST_CASE ("MixerState: vocal leveling is off by default and round-trips", "[domain][mixer][persist]")
{
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    CHECK_FALSE (mixer.vocalLeveling);
    mixer.vocalLeveling = true;
    const auto data = gc::persist::encodeMixerState (mixer).dump();
    CHECK (gc::persist::decodeMixerState (nlohmann::json::parse (data)).vocalLeveling);
}

TEST_CASE ("MixerState: mixes saved before vocal leveling still decode", "[domain][mixer][persist]")
{
    const auto old = nlohmann::json::parse (
        R"({"masterVolume":1,"channels":{"vocals":{"volume":0.9,"isMuted":false,"pan":0,"isSoloed":true}}})");
    const auto mixer = gc::persist::decodeMixerState (old);
    CHECK_FALSE (mixer.vocalLeveling);
    CHECK_FALSE (mixer.stabilizeBacking);
    CHECK (mixer[StemKind::vocals].volume == 0.9f);
    CHECK (mixer[StemKind::vocals].isSoloed);
}

// Port of SavedMixTests.swift (`ExportSelectionTests` suite) and the ExportSelection
// lines of MixerStateTests.swift `roundTripsThroughJSON` (deferred by WP1).
#include <catch2/catch_test_macros.hpp>

#include "gc/domain/PracticeData.h"
#include "gc/export/ExportSelection.h"
#include "gc/persist/SongCodec.h"

#include <vector>

using gc::ExportFormat;
using gc::ExportSelection;
using gc::MixerState;
using gc::StemKind;

namespace
{
MixerState six()
{
    return MixerState ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano,
                         StemKind::other });
}

std::vector<StemKind> audible (const MixerState& mixer)
{
    std::vector<StemKind> result;
    for (auto kind : mixer.stems())
        if (mixer.effectiveGain (kind) > 0)
            result.push_back (kind);
    return result;
}
} // namespace

TEST_CASE ("ExportSelection: vocals only and backing ignore solo", "[export][selection]")
{
    auto mixer = six();
    mixer[StemKind::drums].isSoloed = true;
    const auto vocals = ExportSelection::vocalsOnly().mixer (mixer);
    CHECK (audible (vocals) == std::vector { StemKind::vocals });
    const auto backing = ExportSelection::withoutVocals().mixer (mixer);
    CHECK (audible (backing)
           == std::vector { StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other });
}

TEST_CASE ("ExportSelection: current mix is unchanged and a stem is isolated", "[export][selection]")
{
    auto mixer = six();
    mixer[StemKind::guitar].volume = 0.3f;
    CHECK (ExportSelection::currentMix().mixer (mixer) == mixer);
    const auto guitar = ExportSelection::stem (StemKind::guitar).mixer (mixer);
    CHECK (audible (guitar) == std::vector { StemKind::guitar });
    CHECK (guitar.effectiveGain (StemKind::guitar) == 1);
}

TEST_CASE ("ExportSelection: file names describe the selection", "[export][selection]")
{
    CHECK (ExportSelection::vocalsOnly().fileName ("Song", ExportFormat::flac, 1) == "Song - Vocals.flac");
    CHECK (ExportSelection::stem (StemKind::bass).fileName ("Song", ExportFormat::wav, 1) == "Song - bass.wav");
    CHECK (ExportSelection::currentMix().fileName ("Song", ExportFormat::mp3, 0.75f) == "Song - Mix (75%).mp3");
    CHECK (ExportSelection::withoutVocals().fileName ("Song", ExportFormat::wav, 1.25f) == "Song - Backing (125%).wav");
}

TEST_CASE ("ExportSelection: backing stabilization survives only the backing export", "[export][selection]")
{
    // MixerStateTests.roundTripsThroughJSON (the ExportSelection lines).
    const std::vector stems { StemKind::vocals, StemKind::instrumental };
    MixerState mixer (stems);
    mixer[StemKind::vocals].volume = 0.5f;
    mixer[StemKind::instrumental].isMuted = true;
    mixer.masterVolume = 0.8f;
    mixer.stabilizeBacking = true;
    mixer.vocalLeveling = true;
    CHECK (ExportSelection::withoutVocals().mixer (mixer).stabilizeBacking);
    CHECK_FALSE (ExportSelection::stem (StemKind::instrumental).mixer (mixer).stabilizeBacking);
    CHECK_FALSE (ExportSelection::vocalsOnly().mixer (mixer).stabilizeBacking);
    CHECK (gc::persist::decodeMixerState (gc::persist::encodeMixerState (mixer)) == mixer);
}

TEST_CASE ("ExportSelection: equality ignores the stem except for stem exports", "[export][selection]")
{
    CHECK (ExportSelection::stem (StemKind::bass) == ExportSelection::stem (StemKind::bass));
    CHECK_FALSE (ExportSelection::stem (StemKind::bass) == ExportSelection::stem (StemKind::drums));
    CHECK (ExportSelection::currentMix() == ExportSelection { ExportSelection::Kind::currentMix, StemKind::drums });
}

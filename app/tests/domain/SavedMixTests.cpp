// Port of SavedMixTests (SavedMixTests.swift). Persistence is covered in SongCodecTests.
#include <catch2/catch_test_macros.hpp>

#include "SampleSong.h"
#include "gc/domain/PracticeData.h"

using gc::MixerState;
using gc::StemKind;

TEST_CASE ("SavedMix: restores channels and master", "[domain][savedmix]")
{
    MixerState mixer ({ StemKind::vocals, StemKind::drums, StemKind::guitar });
    mixer[StemKind::guitar].isMuted = true;
    mixer[StemKind::drums].volume = 1.4f;
    mixer[StemKind::vocals].pan = -0.3f;
    mixer.masterVolume = 0.8f;
    const auto saved = gc::SavedMix::make ("No guitar, loud drums", mixer);
    const auto restored = MixerState ({ StemKind::vocals, StemKind::drums, StemKind::guitar }).applying (saved);
    CHECK (restored == mixer);
}

TEST_CASE ("SavedMix: applying keeps the song's stem set", "[domain][savedmix]")
{
    // A mix saved with 6 stems applied after re-separating with 2 stems.
    MixerState six ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other });
    six[StemKind::vocals].volume = 0.5f;
    const auto restored = MixerState ({ StemKind::vocals, StemKind::instrumental }).applying (gc::SavedMix::make ("x", six));
    CHECK (restored.stems() == std::vector<StemKind> { StemKind::vocals, StemKind::instrumental });
    CHECK (restored[StemKind::vocals].volume == 0.5f);
    CHECK (restored[StemKind::instrumental] == gc::ChannelState());
}

TEST_CASE ("SavedMix: older mixes without flags apply as off", "[domain][savedmix]")
{
    gc::SavedMix old;
    old.name = "Old";
    old.masterVolume = 0.5f;
    MixerState current ({ StemKind::vocals });
    current.stabilizeBacking = true;
    current.vocalLeveling = true;
    const auto restored = current.applying (old);
    CHECK_FALSE (restored.stabilizeBacking);
    CHECK_FALSE (restored.vocalLeveling);
    CHECK (restored.masterVolume == 0.5f);
}

TEST_CASE ("SavedMix: mix names are numbered sequentially", "[domain][savedmix]")
{
    auto song = gc::test::sampleSong();
    CHECK (song.nextMixName ("Mix") == "Mix 1");
    song.mixes = { gc::SavedMix::make ("Mix 1", MixerState (std::vector<StemKind> {})) };
    CHECK (song.nextMixName ("Mix") == "Mix 2");
}

TEST_CASE ("SavedMix: isolating a stem soloes it at unity", "[domain][savedmix]")
{
    MixerState mixer ({ StemKind::vocals, StemKind::drums, StemKind::bass });
    mixer[StemKind::bass].volume = 0.2f;
    mixer[StemKind::bass].isMuted = true;
    const auto only = mixer.isolating (StemKind::bass);
    CHECK (only.stems() == std::vector<StemKind> { StemKind::vocals, StemKind::drums, StemKind::bass });
    CHECK (only.effectiveGain (StemKind::bass) == 1);
    CHECK (only.effectiveGain (StemKind::vocals) == 0);
    CHECK (only.effectiveGain (StemKind::drums) == 0);
    CHECK (only.masterVolume == 1);
}

#include "gc/persist/SongCodec.h"

TEST_CASE ("SavedMix: mixes persist with the song and old songs decode", "[domain][savedmix][persist]")
{
    auto song = gc::test::sampleSong();
    song.mixes = { gc::SavedMix::make ("Practice", MixerState ({ StemKind::vocals })) };
    CHECK (gc::persist::decodeSongDocument (gc::persist::encodeSongDocument (song)).mixes == song.mixes);

    const auto legacy = R"({"id":"6F1C2D3E-0000-4000-8000-000000000001","title":"Old","artist":"","album":"","durationSeconds":3,"sampleRate":44100,"sourceFileName":"source.wav","originalPath":"/x.wav","stems":{},"isFavorite":false,"dateImported":0})";
    CHECK (gc::persist::decodeSongDocument (legacy).mixes.empty());
}

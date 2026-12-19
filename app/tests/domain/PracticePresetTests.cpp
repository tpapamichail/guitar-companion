// Port of PracticePresetTests.swift (+ PracticeExperienceTests quick mixes).
#include <catch2/catch_test_macros.hpp>

#include "gc/domain/PracticePreset.h"

#include <set>

using gc::MixerState;
using gc::PracticePreset;
using gc::StemKind;

namespace
{
const std::vector<StemKind> six { StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other };
const std::vector<StemKind> two { StemKind::vocals, StemKind::instrumental };

std::set<StemKind> audible (const MixerState& mixer)
{
    std::set<StemKind> result;
    for (auto kind : mixer.stems())
        if (mixer.effectiveGain (kind) > 0)
            result.insert (kind);
    return result;
}
} // namespace

TEST_CASE ("PracticePreset: guitar practice removes only the guitar", "[domain][preset]")
{
    const auto mixer = gc::apply (PracticePreset::guitarPractice, MixerState (six));
    CHECK (audible (mixer) == std::set<StemKind> { StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::piano, StemKind::other });
}

TEST_CASE ("PracticePreset: rhythm section keeps drums and bass", "[domain][preset]")
{
    CHECK (audible (gc::apply (PracticePreset::rhythmSection, MixerState (six))) == std::set<StemKind> { StemKind::drums, StemKind::bass });
}

TEST_CASE ("PracticePreset: guitar solo keeps only guitar", "[domain][preset]")
{
    CHECK (audible (gc::apply (PracticePreset::guitarSolo, MixerState (six))) == std::set<StemKind> { StemKind::guitar });
}

TEST_CASE ("PracticePreset: vocals only and original mix", "[domain][preset]")
{
    MixerState muted (six);
    muted[StemKind::drums].isMuted = true;
    muted[StemKind::bass].isSoloed = true;
    CHECK (audible (gc::apply (PracticePreset::vocalsOnly, muted)) == std::set<StemKind> { StemKind::vocals });
    CHECK (audible (gc::apply (PracticePreset::originalMix, muted)) == std::set<StemKind> (six.begin(), six.end()));
}

TEST_CASE ("PracticePreset: presets keep the user's volumes and pans", "[domain][preset]")
{
    MixerState mixer (six);
    mixer[StemKind::vocals].volume = 0.4f;
    mixer[StemKind::vocals].pan = -0.3f;
    const auto applied = gc::apply (PracticePreset::guitarPractice, mixer);
    CHECK (applied[StemKind::vocals].volume == 0.4f);
    CHECK (applied[StemKind::vocals].pan == -0.3f);
}

TEST_CASE ("PracticePreset: availability depends on the stems", "[domain][preset]")
{
    for (auto preset : gc::allPracticePresets)
        CHECK (gc::missingStems (preset, six).empty());
    CHECK (gc::missingStems (PracticePreset::originalMix, two).empty());
    CHECK (gc::missingStems (PracticePreset::vocalsOnly, two).empty());
    CHECK (gc::missingStems (PracticePreset::guitarPractice, two) == std::vector<StemKind> { StemKind::guitar });
    CHECK (gc::missingStems (PracticePreset::rhythmSection, two) == std::vector<StemKind> { StemKind::drums, StemKind::bass });
    CHECK (gc::missingStems (PracticePreset::guitarSolo, two) == std::vector<StemKind> { StemKind::guitar });
}

TEST_CASE ("PracticePreset: recognises which preset the mixer matches", "[domain][preset]")
{
    const MixerState mixer (six);
    CHECK (gc::matchingPreset (mixer) == PracticePreset::originalMix);
    CHECK (gc::matchingPreset (gc::apply (PracticePreset::guitarPractice, mixer)) == PracticePreset::guitarPractice);
    auto custom = mixer;
    custom[StemKind::piano].isMuted = true;
    CHECK_FALSE (gc::matchingPreset (custom).has_value()); // a custom mix
}

TEST_CASE ("PracticeExperience: quick mix choices respect available tracks", "[domain][preset]")
{
    using P = PracticePreset;
    CHECK (gc::quickMixes ({ StemKind::vocals, StemKind::guitar, StemKind::drums }) == std::vector<P> { P::originalMix, P::guitarPractice, P::guitarSolo });
    CHECK (gc::quickMixes ({ StemKind::vocals, StemKind::instrumental }) == std::vector<P> { P::originalMix, P::withoutVocals, P::vocalsOnly });
    CHECK (gc::quickMixes ({ StemKind::vocals, StemKind::bass, StemKind::drums, StemKind::other }) == std::vector<P> { P::originalMix, P::rhythmSection, P::vocalsOnly });
}

TEST_CASE ("PracticePreset: raw values", "[domain][preset]")
{
    const std::vector<std::string> raw { "originalMix", "vocalsOnly", "guitarPractice", "rhythmSection", "guitarSolo", "withoutVocals" };
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        CHECK (gc::toString (gc::allPracticePresets[i]) == raw[i]);
        CHECK (gc::parsePracticePreset (raw[i]) == gc::allPracticePresets[i]);
    }
}

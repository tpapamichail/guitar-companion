// AppController mixing flows (port of AppModel+VocalLeveling.swift and the
// export part of AppModel.swift): vocal leveling, steady backing, exports.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "AppControllerTestSupport.h"
#include "gc/audio/BackingStabilizer.h"

using namespace gc;
using namespace gc::test;

TEST_CASE ("AppController mix: vocal leveling renders the leveled copy and plays it", "[app][mix]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);

    f.app().setVocalLeveling (true);
    CHECK (f.app().mixer()->vocalLeveling);
    CHECK (f.app().isLevelingVocals());
    f.executor.drain();
    CHECK_FALSE (f.app().isLevelingVocals());
    const auto vocals = f.app().manager().stemFiles (song).at (StemKind::vocals);
    CHECK (vocals.getSiblingFile ("vocals.leveled.wav").existsAsFile());
    CHECK_FALSE (f.app().alert().has_value());

    f.executor.advance (400);
    CHECK (f.stored (song.id).mixer->vocalLeveling);

    f.app().setVocalLeveling (false);
    CHECK_FALSE (f.app().mixer()->vocalLeveling);
    CHECK_FALSE (f.app().isLevelingVocals());
}

TEST_CASE ("AppController mix: vocal leveling needs a vocals stem", "[app][mix]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::drums, StemKind::bass });
    f.app().loadPlayer (song);
    REQUIRE (f.app().mixer().has_value());
    f.app().setVocalLeveling (true);
    CHECK_FALSE (f.app().mixer()->vocalLeveling);
    CHECK_FALSE (f.app().isLevelingVocals());
}

TEST_CASE ("AppController mix: a saved leveling setting is applied on load", "[app][mix]")
{
    AppFixture f;
    auto song = f.addSeparatedSong();
    MixerState mixer ({ StemKind::vocals, StemKind::instrumental });
    mixer.vocalLeveling = true;
    song.mixer = mixer;
    f.app().save (song);
    f.app().loadPlayer (song);
    CHECK (f.app().isLevelingVocals());
    f.executor.drain();
    CHECK_FALSE (f.app().isLevelingVocals());
    CHECK (f.app().mixer()->vocalLeveling);
}

TEST_CASE ("AppController mix: a failed leveling turns the setting off and alerts", "[app][mix]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    f.app().loadPlayer (song);
    const auto vocals = f.app().manager().stemFiles (song).at (StemKind::vocals);
    REQUIRE (vocals.replaceWithText ("broken"));
    f.app().setVocalLeveling (true);
    f.executor.drain();
    CHECK_FALSE (f.app().mixer()->vocalLeveling);
    CHECK (f.app().alert().has_value());
}

TEST_CASE ("AppController mix: steady backing processes the backing in the background", "[app][mix]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::other });
    f.app().loadPlayer (song);
    f.app().togglePlayback();
    f.app().seek (1);

    f.app().updateMixer ([] (MixerState& m) { m.stabilizeBacking = true; });
    CHECK (f.app().backingInProgress());
    f.executor.drain();
    CHECK_FALSE (f.app().backingInProgress());
    CHECK (f.app().mixer()->stabilizeBacking);
    CHECK (f.app().isPlaying());
    CHECK_FALSE (f.app().alert().has_value());

    f.app().updateMixer ([] (MixerState& m) { m.stabilizeBacking = false; });
    f.executor.drain();
    CHECK_FALSE (f.app().backingInProgress());
}

TEST_CASE ("AppController mix: a superseded backing request is dropped", "[app][mix]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::drums });
    f.app().loadPlayer (song);
    f.app().updateMixer ([] (MixerState& m) { m.stabilizeBacking = true; });
    REQUIRE (f.app().backingInProgress());
    REQUIRE (f.executor.pendingBackground() > 0);
    f.app().updateMixer ([] (MixerState& m) { m.stabilizeBacking = false; });
    f.executor.drain();
    CHECK_FALSE (f.app().backingInProgress());
    CHECK_FALSE (f.app().mixer()->stabilizeBacking);
    CHECK_FALSE (f.app().alert().has_value());
}

TEST_CASE ("AppController mix: mismatched stems turn steady backing off with an alert", "[app][mix]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::drums });
    f.app().loadPlayer (song);
    const auto vocals = f.app().manager().stemFiles (song).at (StemKind::vocals);
    writeSignal (vocals, 1, stemSignal (StemKind::vocals)); // shorter than the drums
    f.app().updateMixer ([] (MixerState& m) { m.stabilizeBacking = true; });
    f.executor.drain();
    CHECK_FALSE (f.app().mixer()->stabilizeBacking);
    CHECK (f.app().alert().has_value());
}

TEST_CASE ("AppController export: one selection is exported and revealed", "[app][export]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong();
    std::vector<juce::File> revealed;
    f.app().onReveal = [&] (const juce::File& file) { revealed.push_back (file); };
    TempDir out;
    const auto destination = out.child ("Mix.wav");

    f.app().exportSong (song, ExportSelection::vocalsOnly(), ExportFormat::wav, destination);
    CHECK (f.app().exportInProgress());
    f.executor.drain();

    CHECK_FALSE (f.app().exportInProgress());
    CHECK (destination.existsAsFile());
    CHECK (revealed == std::vector<juce::File> { destination });
    CHECK_FALSE (f.app().alert().has_value());
}

TEST_CASE ("AppController export: a mix that would clip reports the gain reduction", "[app][export]")
{
    AppFixture f;
    auto song = f.addSeparatedSong();
    MixerState loud ({ StemKind::vocals, StemKind::instrumental });
    loud[StemKind::vocals].volume = 2;
    loud[StemKind::instrumental].volume = 2;
    song.mixer = loud;
    f.app().save (song);
    TempDir out;

    f.app().exportSong (song, ExportSelection::currentMix(), ExportFormat::wav, out.child ("Loud.wav"));
    f.executor.drain();

    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->title == "Export complete");
    CHECK (f.app().alert()->message.starts_with ("The mix would have clipped, so it was lowered by "));
    CHECK (f.app().alert()->message.ends_with (" dB."));
}

TEST_CASE ("AppController export: all stems go into a new folder, never an existing one", "[app][export]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Tune");
    TempDir out;
    REQUIRE (out.child ("Tune - Stems").createDirectory());
    std::vector<juce::File> revealed;
    f.app().onReveal = [&] (const juce::File& file) { revealed.push_back (file); };

    f.app().exportAllStems (song, ExportFormat::wav, out.file());
    f.executor.drain();

    const auto folder = out.child ("Tune - Stems 2");
    CHECK (revealed == std::vector<juce::File> { folder });
    CHECK (folder.getNumberOfChildFiles (juce::File::findFiles) == 2);
    CHECK (out.child ("Tune - Stems").getNumberOfChildFiles (juce::File::findFiles) == 0);
}

TEST_CASE ("AppController export: practice speed is used only when asked", "[app][export]")
{
    AppFixture f;
    const auto song = f.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Tune", 2);
    f.app().loadPlayer (song);
    f.app().setRate (0.5f);
    TempDir out;

    f.app().exportSong (song, ExportSelection::currentMix(), ExportFormat::wav, out.child ("unity.wav"));
    f.app().exportWithPracticeSettings = true;
    f.app().exportSong (song, ExportSelection::currentMix(), ExportFormat::wav, out.child ("slow.wav"));
    f.executor.drain();

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> unity (formats.createReaderFor (out.child ("unity.wav")));
    std::unique_ptr<juce::AudioFormatReader> slow (formats.createReaderFor (out.child ("slow.wav")));
    REQUIRE (unity != nullptr);
    REQUIRE (slow != nullptr);
    CHECK (unity->lengthInSamples == 88200);
    CHECK (slow->lengthInSamples == 176400);
}

TEST_CASE ("AppController export: MP3 needs FFmpeg", "[app][export]")
{
    AppFixture without;
    CHECK_FALSE (without.app().mp3Available());
    AppFixture with ([] (app::AppController::Options& options) {
        options.ffmpeg = [] { return std::optional<std::vector<std::string>> (std::vector<std::string> { "/opt/ffmpeg" }); };
    });
    CHECK (with.app().mp3Available());
}

#include "gc/gui/DebugWalkthrough.h"

#include "gc/gui/Snapshot.h"
#include "gc/analysis/Lyrics.h"
#include "gc/domain/PracticePreset.h"
#include "gc/gui/detail/DetailViews.h"

#include <cmath>
#include <iostream>

namespace gc::gui
{
DebugWalkthrough::DebugWalkthrough (app::AppController& controller, ThemeController& themeController,
                                    juce::Component& mainWindow, DebugFlags debugFlags, std::function<void()> quitApp,
                                    Windows otherWindows)
    : app (controller),
      theme (themeController),
      window (mainWindow),
      flags (std::move (debugFlags)),
      quit (std::move (quitApp)),
      windows (std::move (otherWindows))
{
    started = juce::Time::getMillisecondCounterHiRes();
    buildSteps();
    startTimer (100);
}

DebugWalkthrough::~DebugWalkthrough() { stopTimer(); }

void DebugWalkthrough::report (const juce::String& text)
{
    std::cout << "[automation] " << text.toStdString() << std::endl;
}

void DebugWalkthrough::snapshot (const juce::String& name)
{
    if (flags.snapshotDir)
        writeThemedSnapshots (window, theme, *flags.snapshotDir, name);
}

void DebugWalkthrough::snapshotIn (AppearanceMode mode, const juce::String& name)
{
    if (! flags.snapshotDir)
        return;
    const auto previous = theme.mode();
    theme.apply (mode);
    writePng (renderSnapshot (window), flags.snapshotDir->getChildFile (name + ".png"));
    theme.apply (previous);
}

juce::String DebugWalkthrough::yesNo (bool value, const char* yes, const char* no)
{
    return value ? yes : no;
}

void DebugWalkthrough::snapshotOf (juce::Component* component, const juce::String& name)
{
    if (component == nullptr)
    {
        report ("FAIL no window for " + name);
        return;
    }
    if (flags.snapshotDir)
        writeThemedSnapshots (*component, theme, *flags.snapshotDir, name);
}

namespace
{
SongDetail* findDetail (juce::Component& root)
{
    if (auto* detail = dynamic_cast<SongDetail*> (&root))
        return detail;
    for (auto* child : root.getChildren())
        if (auto* found = findDetail (*child))
            return found;
    return nullptr;
}
} // namespace

void DebugWalkthrough::scrollDetail (bool toEnd)
{
    if (auto* detail = findDetail (window))
        detail->viewport().setViewPosition (0, toEnd ? 1 << 20 : 0);
}

void DebugWalkthrough::buildSteps()
{
    const auto always = [] { return true; };
    steps.push_back ({ always, [this] { snapshot ("0-empty"); }, 1500 });
    if (! flags.importAudio)
    {
        steps.push_back ({ always, [this] { quit(); }, 0 });
        return;
    }
    steps.push_back ({ [this] { return app.workerStatus().state != app::WorkerStatus::State::connecting; },
                       [this] {
                           const auto& status = app.workerStatus();
                           report ("worker: " + juce::String (status.state == app::WorkerStatus::State::ready
                                                                  ? "ready " + status.info.device
                                                                  : "unavailable " + status.message));
                           app.importFiles ({ *flags.importAudio });
                       },
                       0 });
    steps.push_back ({ [this] { return ! app.importInProgress() && app.selectedSong().has_value(); },
                       [this] {
                           snapshot ("1-imported");
                           const auto song = app.selectedSong();
                           report ("imported " + juce::String::fromUTF8 (song->title.c_str()) + " "
                                   + juce::String (song->durationSeconds, 2) + "s");
                           app.setEditingInfoID (song->id);
                       },
                       800 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("1b-edit-info");
                           app.setEditingInfoID (std::nullopt);
                           if (const auto song = app.selectedSong())
                               app.updateInfo (*song, "Funk Practice", "Test Band", "Loops");
                       },
                       800 });
    steps.push_back ({ always,
                       [this] {
                           const auto song = app.selectedSong();
                           report ("info: " + juce::String::fromUTF8 (song->title.c_str()) + " / "
                                   + juce::String::fromUTF8 (song->artist.c_str()) + " / "
                                   + juce::String::fromUTF8 (song->album.c_str()));
                           snapshot ("1c-renamed");
                           if (flags.mode)
                               if (const auto mode = parseSeparationMode (flags.mode->toStdString()))
                               {
                                   app.setMode (*mode);
                                   if (const auto tier = app.selection().defaultTier (*mode))
                                       app.setQuality (*tier);
                               }
                           if (flags.quality)
                               if (const auto tier = parseQualityTier (flags.quality->toStdString()))
                                   app.setQuality (*tier);
                       },
                       500 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("1d-setup");
                           if (const auto song = app.selectedSong())
                               app.startSeparation (*song);
                           if (! app.job())
                               report ("FAIL separation did not start");
                       },
                       500 });
    // While separating: one snapshot once the model runs.
    steps.push_back ({ [this] {
                          const auto& job = app.job();
                          if (job && ! capturedSeparating
                              && (job->stage == worker::SeparationStage::separating || job->fraction.value_or (0) > 0))
                          {
                              capturedSeparating = true;
                              snapshot ("2-separating");
                          }
                          return ! job.has_value();
                      },
                       [this] {
                           if (! capturedSeparating)
                               snapshot ("2-separating-missed");
                       },
                       0 });
    steps.push_back ({ always,
                       [this] {
                           const auto song = app.selectedSong();
                           if (! song || ! song->hasStems() || app.loadedSongID() != song->id)
                           {
                               report ("FAIL separation: "
                                       + juce::String::fromUTF8 (app.alert() ? app.alert()->message.c_str() : "no stems"));
                               snapshot ("FAIL");
                               quit();
                               return;
                           }
                           juce::StringArray stems;
                           for (const auto& [kind, file] : song->stems)
                               stems.add (juce::String (std::string (toString (kind))));
                           report ("stems: " + stems.joinIntoString (", ") + " model "
                                   + juce::String::fromUTF8 (song->separation ? song->separation->modelName.c_str() : "-"));
                           snapshot ("3-loaded");
                       },
                       800 });
    buildPracticeSteps();
    if (flags.lyrics)
        buildLyricsSteps();
    buildTourSteps();
}

void DebugWalkthrough::buildPracticeSteps()
{
    const auto always = [] { return true; };
    // Playing: practice settings with a guitar stem, else steady backing and vocal leveling.
    steps.push_back ({ always, [this] { app.togglePlayback(); }, 0 });
    steps.push_back ({ always,
                       [this] {
                           const auto song = app.selectedSong();
                           hasGuitar = song && song->stems.count (StemKind::guitar) > 0;
                           if (hasGuitar)
                           {
                               app.applyPreset (PracticePreset::guitarPractice);
                               app.setRate (0.75f);
                               app.setPitch (-2);
                               app.setLoop (LoopRegion::make (8, 16));
                               app.saveCurrentLoop();
                               app.seek (9);
                               return;
                           }
                           app.updateMixer ([] (MixerState& mixer) {
                               mixer[StemKind::instrumental].isMuted = true;
                               mixer[StemKind::vocals].volume = 0.7f;
                           });
                           timeBefore = app.currentTime();
                           app.updateMixer ([] (MixerState& mixer) { mixer.stabilizeBacking = true; });
                       },
                       1500 });
    steps.push_back ({ [this] { return hasGuitar || ! app.backingInProgress(); },
                       [this] {
                           if (hasGuitar)
                               return;
                           report ("steady backing on=" + yesNo (app.mixer() && app.mixer()->stabilizeBacking, "true", "false")
                                   + " playing=" + yesNo (app.isPlaying(), "true", "false"));
                           app.setVocalLeveling (true);
                       },
                       100, 10'000 });
    steps.push_back ({ always, [this] { levelingSeen = app.isLevelingVocals(); }, 100 });
    steps.push_back ({ [this] { return hasGuitar || ! app.isLevelingVocals(); },
                       [this] {
                           if (hasGuitar)
                               return;
                           const auto song = app.selectedSong();
                           const auto vocals = song && song->stems.count (StemKind::vocals) > 0
                                                   ? app.paths().songDirectory (song->id).getChildFile (
                                                         juce::String::fromUTF8 (song->stems.at (StemKind::vocals).c_str()))
                                                   : juce::File();
                           const auto leveled = vocals.getSiblingFile ("vocals.leveled.wav");
                           report ("vocal leveling on=" + yesNo (app.mixer() && app.mixer()->vocalLeveling)
                                   + " busySeen=" + yesNo (levelingSeen)
                                   + " file=" + yesNo (vocals != juce::File() && leveled.existsAsFile())
                                   + " playing=" + yesNo (app.isPlaying()) + " t " + juce::String (timeBefore, 2)
                                   + "→" + juce::String (app.currentTime(), 2));
                           snapshot ("3b-vocal-leveling");
                       },
                       0, 10'000 });
    steps.push_back ({ always,
                       [this] {
                           report ("playing=" + yesNo (app.isPlaying()) + " t=" + juce::String (app.currentTime(), 2));
                       },
                       1200 });
    // Analysis, then the metronome with a one-bar count-in.
    steps.push_back ({ [this] { return app.analysis().has_value(); },
                       [this] {
                           const auto& a = app.analysis();
                           if (! a)
                           {
                               report ("FAIL analysis did not finish");
                               return;
                           }
                           juce::StringArray chords;
                           for (const auto& segment : a->chords)
                               if (segment.chord && chords.size() < 12)
                                   chords.add (juce::String::fromUTF8 (segment.chord->name().c_str()));
                           int chordCount = 0;
                           for (const auto& segment : a->chords)
                               chordCount += segment.chord ? 1 : 0;
                           const auto key = a->key();
                           report ("analysis bpm=" + juce::String (a->bpm(), 1) + " (conf " + juce::String (a->bpmConfidence, 2)
                                   + ") firstBeat=" + juce::String (a->firstBeat(), 3) + " key="
                                   + (key ? juce::String::fromUTF8 (key->name().c_str()) : juce::String ("-")) + " (conf "
                                   + juce::String (a->keyConfidence, 2) + ") chords=" + juce::String (chordCount) + ": "
                                   + chords.joinIntoString (" "));
                           app.setMetronome (true);
                           app.setCountIn (1);
                       },
                       0, 30'000 });
    steps.push_back ({ always,
                       [this] {
                           report ("metronome=" + yesNo (app.practice().metronome, "true", "false")
                                   + " countIn=" + juce::String (app.practice().countInBars));
                       },
                       1500 });
}

void DebugWalkthrough::buildLyricsSteps()
{
    const auto always = [] { return true; };
    steps.push_back ({ always,
                       [this] {
                           app.stopPlayback();
                           lyricsLoop = app.loop();
                           app.setLoop (std::nullopt);
                           auto track = app.selectedSong();
                           if (! track)
                               return;
                           try
                           {
                               track->lyrics = Lyrics::read (*flags.lyrics);
                           }
                           catch (const std::exception& error)
                           {
                               report ("FAIL lyrics: " + juce::String::fromUTF8 (error.what()));
                           }
                           app.save (*track);
                           app.seek (9);
                           app.setPracticeDisplay (app::PracticeDisplay::lyrics);
                       },
                       0 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("lyrics");
                           app.setEditingLyrics (true);
                       },
                       700 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("lyrics-editor");
                           app.setEditingLyrics (false);
                           app.setPracticeDisplay (app::PracticeDisplay::songbook);
                           app.setPitch (2);
                       },
                       700 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("songbook");
                           app.setFocusMode (true);
                           app.seek (15);
                       },
                       700 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("songbook-focus");
                           const auto song = app.selectedSong();
                           report ("lyrics: " + yesNo (song && song->lyrics.has_value(), "true", "false"));
                           // The Swift walkthrough quits here; this one goes on with the tour.
                           app.setFocusMode (false);
                           app.setPracticeDisplay (app::PracticeDisplay::diagrams);
                           app.setPitch (hasGuitar ? -2.0f : 0.0f);
                           app.setLoop (lyricsLoop);
                           if (! app.isPlaying()) // the Swift run never paused here
                               app.togglePlayback();
                       },
                       700 });
}

void DebugWalkthrough::buildTakeSteps()
{
    if (! windows.studio)
        return;
    const auto always = [] { return true; };
    // Phase 4: a synthetic take through the real alignment path (Swift debugRecordSynthetic).
    steps.push_back ({ always,
                       [this] {
                           app.setLoop (std::nullopt);
                           app.seek (2.0);
                           auto* studio = windows.studio();
                           takeStart = studio != nullptr ? studio->recordSyntheticTake (3, 1) : std::nullopt;
                           if (! takeStart)
                               report ("FAIL no take: recording could not start");
                       },
                       0 });
    steps.push_back ({ [this] {
                          auto* studio = windows.studio();
                          return ! takeStart || studio == nullptr || ! studio->isProcessingTake();
                      },
                       [this] {
                           if (! takeStart)
                               return;
                           const auto song = app.selectedSong();
                           if (! song || song->takes.empty())
                           {
                               report ("FAIL no take");
                               return;
                           }
                           const auto& take = song->takes.back();
                           const auto file = app.paths().songDirectory (song->id)
                                                 .getChildFile (juce::String::fromUTF8 (take.fileName.c_str()));
                           const auto rate = take.rate;
                           report ("take " + juce::String::fromUTF8 (take.name.c_str()) + " " + juce::String (take.start, 3)
                                   + juce::String::fromUTF8 ("–") + juce::String (take.end, 3) + " s burst at "
                                   + juce::String (firstOnset (file), 3) + " s (expected "
                                   + juce::String (*takeStart + 1.0 * rate, 3) + " s)");
                           // Like the Swift walkthrough, the loop stays cleared after the take.
                       },
                       3000, 15'000 });
}

double DebugWalkthrough::firstOnset (const juce::File& take)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (take));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return -1;
    juce::AudioBuffer<float> buffer (1, static_cast<int> (reader->lengthInSamples));
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, false);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
        if (std::abs (buffer.getSample (0, i)) > 0.05f)
            return i / reader->sampleRate;
    return -1;
}

void DebugWalkthrough::buildTourSteps()
{
    const auto always = [] { return true; };
    steps.push_back ({ always, [this] { scrollDetail (true); }, 0 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("3b-mixer");
                           scrollDetail (false);
                           app.setFocusMode (true);
                       },
                       600 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("3c-focus");
                           app.setFocusMode (false);
                           savedLoop = app.loop();
                           app.setLoop (LoopRegion::make (1.0, 3.0));
                       },
                       800 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("3d-loop");
                           app.setLoop (savedLoop);
                       },
                       800 });
    buildTakeSteps();
    if (windows.guitar)
    {
        steps.push_back ({ always, [this] { guitarWindow = windows.guitar(); }, 0 });
        steps.push_back ({ always,
                           [this] {
                               snapshotOf (guitarWindow, "5-studio");
                               if (windows.closeGuitar)
                                   windows.closeGuitar();
                               guitarWindow = nullptr;
                           },
                           1000 });
    }
    // The practice view and the top of the mixer in each theme, unscrolled
    // like the Swift snapshots (3-mixer-dark, 4-mixer-light); 3b-mixer shows
    // the whole mixer.
    steps.push_back ({ always,
                       [this] {
                           scrollDetail (false);
                           snapshotIn (AppearanceMode::dark, "3-mixer-dark");
                           snapshotIn (AppearanceMode::light, "4-mixer-light");
                           const auto& loop = app.loop();
                           const auto preset = app.mixer() ? matchingPreset (*app.mixer()) : std::nullopt;
                           report ("rate=" + juce::String (app.practice().rate, 2) + " pitch="
                                   + juce::String (app.practice().pitchSemitones, 0) + " loop="
                                   + (loop ? juce::String (loop->start()) + "-" + juce::String (loop->end()) : juce::String ("none"))
                                   + " preset=" + (preset ? juce::String (std::string (toString (*preset))) : juce::String ("custom"))
                                   + " waveform=" + juce::String (static_cast<int> (app.waveform().size())));
                           app.stopPlayback();
                           app.studioHooks().finishSession();
                           app.setShowGuitarPanel (false);
                           app.setSidebarSelection (app::SidebarItem::statistics());
                       },
                       600 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("6-statistics");
                           if (windows.stats)
                               if (const auto* stats = windows.stats())
                                   report ("stats week=" + juce::String (juce::roundToInt (stats->thisWeekSeconds)) + "s streak="
                                           + juce::String (stats->streakDays) + " top="
                                           + juce::String (static_cast<int> (stats->topSongs.size())));
                       },
                       1000 });
    if (windows.settings)
    {
        steps.push_back ({ always, [this] { settingsWindow = windows.settings(); }, 0 });
        steps.push_back ({ always,
                           [this] {
                               snapshotOf (settingsWindow, "7-settings");
                               if (windows.closeSettings)
                                   windows.closeSettings();
                               settingsWindow = nullptr;
                           },
                           1000 });
    }
    steps.push_back ({ always,
                       [this] {
                           report ("done");
                           quit();
                       },
                       600 }); // let the debounced mixer save land
}

void DebugWalkthrough::timerCallback()
{
    if (next >= steps.size())
    {
        stopTimer();
        return;
    }
    auto& step = steps[next];
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (readySince < 0)
    {
        if (waitingSince < 0)
            waitingSince = now;
        const auto gaveUp = step.timeoutMs > 0 && now - waitingSince > step.timeoutMs;
        if (! gaveUp && ! step.ready())
        {
            if (now - started > 30 * 60 * 1000.0)
            {
                report ("FAIL timed out at step " + juce::String (static_cast<int> (next)));
                quit();
            }
            return;
        }
        readySince = now;
        waitingSince = -1;
    }
    if (now - readySince < step.delayMs)
        return;
    readySince = -1;
    ++next;
    step.action();
}
} // namespace gc::gui

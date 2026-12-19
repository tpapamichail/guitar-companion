// AppController: tempo, key and chords; metronome and count-in
// (port of AppModel+Analysis.swift).
#include "gc/app/AppController.h"

#include "gc/analysis/AudioAnalyzer.h"
#include "gc/analysis/CountIn.h"
#include "gc/audio/ClickTrack.h"

#include <algorithm>
#include <cmath>

namespace gc::app
{
void AppController::prepareAnalysis (const Song& song)
{
    const auto generation = ++analysisGeneration;
    const auto folder = song.stemsFolder();
    if (! folder)
        return;
    if (song.analysis && song.analysis->version == SongAnalysis::currentVersion && song.analysis->stemsFolder == *folder)
    {
        songAnalysis = song.analysis;
        applyAnalysisToPlayer();
        changed();
        return;
    }
    songAnalysis.reset();
    analysing = true;
    changed();
    executor.background ([this, stems = libraryManager->stemFiles (song), stemsFolder = *folder, generation, id = song.id,
                          previous = song.analysis, main = mainThread()] {
        std::optional<SongAnalysis> fresh;
        try
        {
            fresh = AudioAnalyzer::analyze (stems, stemsFolder);
        }
        catch (const std::exception& error)
        {
            if (! main.alive.expired())
                DBG ("Analysis failed: " << error.what());
            juce::ignoreUnused (error);
        }
        main ([this, generation, id, previous, fresh] {
            if (generation != analysisGeneration || loadedID != id)
                return;
            analysing = false;
            if (fresh)
            {
                auto result = *fresh;
                if (previous)
                    result.restoreCorrections (*previous);
                storeAnalysis (result, id);
            }
            changed();
        });
    });
}

void AppController::reanalyze()
{
    if (! loadedID)
        return;
    auto song = current (*loadedID);
    if (! song)
        return;
    if (song->analysis)
        song->analysis->version = 0;
    prepareAnalysis (*song);
}

void AppController::storeAnalysis (const SongAnalysis& result, const Uuid& songID)
{
    songAnalysis = result;
    if (auto song = current (songID))
    {
        song->analysis = result;
        save (*song);
    }
    applyAnalysisToPlayer();
    changed();
}

void AppController::updateAnalysis (const std::function<void (SongAnalysis&)>& transform)
{
    if (! songAnalysis || ! loadedID)
        return;
    auto updated = *songAnalysis;
    transform (updated);
    storeAnalysis (updated, *loadedID);
}

// MARK: Corrections

void AppController::setTempo (double bpm)
{
    updateAnalysis ([bpm] (SongAnalysis& analysis) { analysis.setFixedTempo (bpm); });
}

void AppController::adjustTempo (const std::function<double (double)>& transform)
{
    if (! songAnalysis)
        return;
    setTempo (transform (songAnalysis->practiceBPM (1, player.currentTime())));
}

void AppController::followTempoChanges (bool enabled)
{
    if (enabled)
        updateAnalysis ([] (SongAnalysis& analysis) { analysis.bpmOverride.reset(); });
    else
        adjustTempo ([] (double bpm) { return bpm; });
}

void AppController::tap()
{
    if (const auto bpm = tapTempo.tap (config.uptime()))
        setTempo (std::round (*bpm));
}

void AppController::setBeatOneAtPlayhead()
{
    const auto time = player.currentTime();
    updateAnalysis ([time] (SongAnalysis& analysis) { analysis.setBeatOne (time); });
}

void AppController::setKey (const std::optional<MusicalKey>& key)
{
    updateAnalysis ([key] (SongAnalysis& analysis) {
        analysis.keyOverride = key == analysis.detectedKey ? std::nullopt : key;
    });
}

void AppController::resetAnalysisCorrections()
{
    updateAnalysis ([] (SongAnalysis& analysis) { analysis.resetCorrections(); });
}

// MARK: Metronome and count-in

void AppController::setMetronome (bool on)
{
    practiceSettings.metronome = on;
    player.setMetronomeEnabled (on);
    persistPractice();
    changed();
}

void AppController::setCountIn (int bars)
{
    practiceSettings.countInBars = std::clamp (bars, 0, 2);
    applyAnalysisToPlayer();
    persistPractice();
    changed();
}

void AppController::setClickVolume (float volume)
{
    practiceSettings.clickVolume = std::clamp (volume, 0.0f, 1.0f);
    player.setClickVolume (practiceSettings.clickVolume);
    persistPractice();
    changed();
}

void AppController::applyAnalysisToPlayer()
{
    player.setMetronomeEnabled (practiceSettings.metronome);
    player.setClickVolume (practiceSettings.clickVolume);
    if (! songAnalysis || ! loadedID)
    {
        player.setCountIn (std::nullopt);
        return;
    }
    player.setCountIn (practiceSettings.countInBars > 0 ? std::optional<CountIn> (CountIn (practiceSettings.countInBars, *songAnalysis))
                                                       : std::nullopt);

    const auto id = *loadedID;
    const auto directory = appPaths.songDirectory (id);
    const auto file = directory.getChildFile (juce::String::fromUTF8 (songAnalysis->clickTrackFileName().c_str()));
    const auto generation = ++clickGeneration;
    executor.background ([this, directory, file, generation, id, grid = songAnalysis->clickGrid (player.duration()),
                          frames = player.length(), sampleRate = player.sampleRate(), main = mainThread()] {
        bool ready = file.existsAsFile();
        if (! ready)
        {
            try
            {
                const auto partial = file.getSiblingFile (file.getFileName() + ".partial");
                audio::ClickTrack::write (partial, grid.beats, grid.downbeats, grid.groups, frames, sampleRate);
                ready = partial.moveFileTo (file);
                if (! ready)
                    partial.deleteFile();
                // Older click tracks of this song are no longer needed.
                if (ready)
                    for (const auto& entry : juce::RangedDirectoryIterator (directory, false, "click-*", juce::File::findFiles))
                        if (entry.getFile() != file)
                            entry.getFile().deleteFile();
            }
            catch (const std::exception&)
            {
                ready = false;
            }
        }
        main ([this, generation, id, file, ready] {
            if (generation != clickGeneration || ! ready || loadedID != id)
                return;
            try
            {
                player.setClickTrack (file);
            }
            catch (const std::exception& error)
            {
                showError (error);
            }
        });
    });
}

int AppController::transposition() const { return static_cast<int> (std::lround (practiceSettings.pitchSemitones)); }
} // namespace gc::app

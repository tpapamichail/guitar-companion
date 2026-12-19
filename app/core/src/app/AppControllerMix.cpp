// AppController: vocal leveling, steady backing, saved mixes and export
// (port of AppModel+VocalLeveling.swift and the mix/export parts of AppModel.swift).
#include "gc/app/AppController.h"

#include "gc/audio/BackingStabilizer.h"
#include "gc/domain/SongInfo.h"
#include "gc/export/MixdownExporter.h"
#include "gc/library/LeveledVocals.h"
#include "gc/support/Localization.h"

#include <algorithm>
#include <cmath>

namespace gc::app
{
namespace
{
    std::string text (const juce::String& value) { return value.toStdString(); }

    /** A title usable as one path component: separators become "-". */
    std::string safeName (std::string name)
    {
        std::replace_if (name.begin(), name.end(), [] (char c) { return c == '/' || c == '\\' || c == ':'; }, '-');
        return name;
    }

    std::string describe (const std::exception_ptr& error)
    {
        try
        {
            std::rethrow_exception (error);
        }
        catch (const std::exception& e)
        {
            return e.what();
        }
        catch (...)
        {
            return "Unknown error";
        }
    }
} // namespace

// MARK: - Vocal leveling

void AppController::setVocalLeveling (bool on)
{
    if (! loadedID)
        return;
    const auto song = current (*loadedID);
    if (! song || ! song->stems.contains (StemKind::vocals))
        return;
    updateMixer ([on] (MixerState& state) { state.vocalLeveling = on; });
}

void AppController::playVocals (bool leveled, const Song& song)
{
    // Runs when the file is ready; the user may have switched song or setting meanwhile.
    auto finish = [this, leveled, id = song.id] (std::optional<juce::File> file, std::exception_ptr error) {
        if (leveled)
            levelingVocals = false;
        if (! error)
        {
            if (loadedID != id || ! mixerState || mixerState->vocalLeveling != leveled)
            {
                changed();
                return;
            }
            try
            {
                player.replaceStem (StemKind::vocals, *file);
            }
            catch (...)
            {
                error = std::current_exception();
            }
        }
        if (error)
        {
            if (loadedID == id)
                updateMixer ([] (MixerState& state) { state.vocalLeveling = false; });
            showAlert ({ text (gc::tr ("Something went wrong")), describe (error) });
        }
        changed();
    };

    if (! leveled)
    {
        const auto stems = libraryManager->stemFiles (song);
        if (const auto vocals = stems.find (StemKind::vocals); vocals != stems.end())
            finish (vocals->second, nullptr);
        return;
    }
    levelingVocals = true;
    changed();
    executor.background ([library = libraryManager.get(), song, finish, main = mainThread()] {
        try
        {
            const auto file = leveledVocals (*library, song);
            main ([finish, file] { finish (file, nullptr); });
        }
        catch (...)
        {
            main ([finish, error = std::current_exception()] { finish (std::nullopt, error); });
        }
    });
}

// MARK: - Steady backing

void AppController::playBacking (bool stabilized, const Song& song)
{
    if (backingToken)
        backingToken->cancel();
    const auto generation = ++backingGeneration;
    backingToken = process::CancelToken();
    backingBusy = true;
    changed();

    // Swap all backing lanes together, leaving any leveled vocal in place.
    auto finish = [this, generation, stabilized, id = song.id] (std::map<StemKind, juce::File> files, std::exception_ptr error) {
        if (generation != backingGeneration)
            return; // superseded or cancelled
        backingBusy = false;
        backingToken.reset();
        if (! error)
        {
            if (loadedID != id || ! mixerState || mixerState->stabilizeBacking != stabilized)
            {
                changed();
                return;
            }
            files.erase (StemKind::vocals);
            try
            {
                player.replaceStems (files);
            }
            catch (...)
            {
                error = std::current_exception();
            }
        }
        if (error && loadedID == id)
        {
            if (stabilized)
                updateMixer ([] (MixerState& state) { state.stabilizeBacking = false; });
            showAlert ({ text (gc::tr ("Something went wrong")), describe (error) });
        }
        changed();
    };

    auto stems = libraryManager->stemFiles (song);
    if (! stabilized)
    {
        finish (std::move (stems), nullptr);
        return;
    }
    executor.background ([stems, finish, token = *backingToken, main = mainThread()] {
        try
        {
            auto files = audio::BackingStabilizer::processedStems (stems, &token);
            main ([finish, files] { finish (files, nullptr); });
        }
        catch (...)
        {
            main ([finish, error = std::current_exception()] { finish ({}, error); });
        }
    });
}

// MARK: - Saved mixes

void AppController::saveCurrentMix()
{
    if (! mixerState || ! loadedID)
        return;
    auto song = current (*loadedID);
    if (! song)
        return;
    song->mixes.push_back (SavedMix::make (song->nextMixName (text (gc::tr ("Mix"))), *mixerState));
    save (*song);
}

void AppController::apply (const SavedMix& mix)
{
    updateMixer ([mix] (MixerState& state) { state = state.applying (mix); });
}

void AppController::rename (const SavedMix& mix, const std::string& name, const Song& song)
{
    const auto trimmed = trimWhitespaceAndNewlines (name);
    auto stored = current (song.id);
    if (trimmed.empty() || ! stored)
        return;
    for (auto& saved : stored->mixes)
        if (saved.id == mix.id)
        {
            saved.name = trimmed;
            save (*stored);
            return;
        }
}

void AppController::remove (const SavedMix& mix, const Song& song)
{
    auto stored = current (song.id);
    if (! stored)
        return;
    std::erase_if (stored->mixes, [&] (const SavedMix& saved) { return saved.id == mix.id; });
    save (*stored);
}

// MARK: - Export

std::optional<std::vector<std::string>> AppController::ffmpegTool() const { return config.ffmpeg(); }

bool AppController::mp3Available() const { return ffmpegTool().has_value(); }

std::optional<MixerState> AppController::exportMixer (const Song& song) const
{
    const auto& mixer = loadedID == song.id ? mixerState : song.mixer;
    if (mixer)
        return mixer;
    if (! song.hasStems())
        return std::nullopt;
    std::vector<StemKind> kinds;
    for (const auto& [kind, path] : song.stems)
        kinds.push_back (kind);
    return MixerState (kinds);
}

void AppController::exportSong (const Song& song, const ExportSelection& selection, ExportFormat format, const juce::File& destination)
{
    const auto base = exportMixer (song);
    if (! base)
        return;
    runExport (song, { { selection.mixer (*base), destination } }, format, destination);
}

void AppController::exportAllStems (const Song& song, ExportFormat format, const juce::File& parent)
{
    const auto base = exportMixer (song);
    if (! base)
        return;
    const auto title = safeName (song.title);
    const auto speed = exportWithPracticeSettings ? practiceSettings.rate : 1.0f;
    auto folder = parent.getChildFile (juce::String::fromUTF8 ((title + " - Stems").c_str()));
    for (int n = 2; folder.exists(); ++n)
        folder = parent.getChildFile (juce::String::fromUTF8 ((title + " - Stems " + std::to_string (n)).c_str()));
    if (const auto result = folder.createDirectory(); result.failed())
    {
        showAlert ({ text (gc::tr ("Something went wrong")), result.getErrorMessage().toStdString() });
        return;
    }
    std::vector<std::pair<MixerState, juce::File>> jobs;
    for (const auto kind : base->stems())
    {
        const auto selection = ExportSelection::stem (kind);
        jobs.emplace_back (selection.mixer (*base),
                           folder.getChildFile (juce::String::fromUTF8 (selection.fileName (title, format, speed).c_str())));
    }
    runExport (song, std::move (jobs), format, folder);
}

void AppController::runExport (const Song& song, std::vector<std::pair<MixerState, juce::File>> jobs, ExportFormat format,
                               const juce::File& reveal)
{
    ExportOptions exportOptions;
    exportOptions.format = format;
    exportOptions.rate = exportWithPracticeSettings ? practiceSettings.rate : 1.0f;
    exportOptions.pitchSemitones = exportWithPracticeSettings ? practiceSettings.pitchSemitones : 0.0f;
    exportOptions.encoder = ffmpegTool().value_or (std::vector<std::string> {});
    exporting = true;
    changed();
    executor.background ([this, stems = libraryManager->stemFiles (song), exports = std::move (jobs), exportOptions, reveal,
                          main = mainThread()] {
        try
        {
            float lowest = 1;
            for (const auto& [mixer, destination] : exports)
                lowest = std::min (lowest, MixdownExporter::exportMix (stems, mixer, destination, exportOptions).normalizationGain);
            main ([this, lowest, reveal] {
                exporting = false;
                if (lowest < 1)
                    showAlert ({ text (gc::tr ("Export complete")),
                                 text (gc::tr ("The mix would have clipped, so it was lowered by {1} dB.",
                                               juce::String (-20.0 * std::log10 (static_cast<double> (lowest)), 1))) });
                if (onReveal)
                    onReveal (reveal);
                changed();
            });
        }
        catch (...)
        {
            main ([this, error = std::current_exception()] {
                exporting = false;
                showAlert ({ text (gc::tr ("Something went wrong")), describe (error) });
            });
        }
    });
}
} // namespace gc::app

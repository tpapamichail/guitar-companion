#include "gc/worker/SeparationService.h"

#include <atomic>
#include <set>

namespace gc::worker
{
SeparationService::SeparationService (WorkerConnection& workerConnection, LibraryStore& libraryStore, AppPaths appPaths)
    : connection (workerConnection), store (libraryStore), paths (std::move (appPaths))
{
}

namespace
{
    /** "stems/<id>" of "stems/<id>/vocals.wav" (Swift `deletingLastPathComponent`). */
    std::string parentFolder (const std::string& relative)
    {
        const auto slash = relative.find_last_of ('/');
        return slash == std::string::npos ? std::string {} : relative.substr (0, slash);
    }
} // namespace

Song SeparationService::separate (const Song& song, const SeparationModel& model, QualityTier quality,
                                  PracticePreset initialPreset, const UpdateHandler& onUpdate,
                                  const process::CancelToken& cancel) const
{
    const auto songDirectory = paths.songDirectory (song.id);
    const auto jobFolder = "stems/" + Uuid::random().lowerString();
    const auto output = songDirectory.getChildFile (juce::String::fromUTF8 (jobFolder.c_str()));
    if (! output.getParentDirectory().createDirectory())
        throw std::runtime_error ("Cannot create " + output.getParentDirectory().getFullPathName().toStdString());

    const auto input = songDirectory.getChildFile (juce::String::fromUTF8 (song.sourceFileName.c_str()));
    const auto job = connection.separate (input, output, model.id);

    // The handler may outlive this call inside the token: disarm it on return.
    auto armed = std::make_shared<std::atomic<bool>> (true);
    cancel.onCancel ([armed, jobID = job->id(), target = &connection] {
        if (armed->load())
            target->cancel (jobID);
    });
    struct Disarm
    {
        std::shared_ptr<std::atomic<bool>> flag;
        ~Disarm() { flag->store (false); }
    } disarm { armed };

    std::optional<FinishedUpdate> result;
    while (auto update = job->next())
    {
        if (onUpdate)
            onUpdate (*update);
        if (const auto* finished = std::get_if<FinishedUpdate> (&*update))
            result = *finished;
    }
    if (cancel.isCancelled())
        throw WorkerClientError::cancelled();
    if (! result)
        throw WorkerClientError::unexpectedResponse();

    // Edits made while the worker was busy belong to the same song.
    auto updated = song;
    for (const auto& stored : store.allSongs())
        if (stored.id == song.id)
            updated = stored;

    std::set<std::string> previousFolders;
    for (const auto& [kind, path] : song.stems)
        previousFolders.insert (parentFolder (path));

    updated.stems.clear();
    std::vector<StemKind> kinds;
    for (const auto& [kind, file] : result->stems)
    {
        updated.stems[kind] = jobFolder + "/" + file.getFileName().toStdString();
        kinds.push_back (kind);
    }
    updated.separation = SeparationRecord { model.id, model.displayName, quality, Date::now(), result->elapsed };
    const MixerState mixer (kinds);
    updated.mixer = missingStems (initialPreset, mixer.stems()).empty() ? apply (initialPreset, mixer) : mixer;
    if (initialPreset == PracticePreset::withoutVocals && mixer.channels.contains (StemKind::vocals))
        updated.mixer->stabilizeBacking = true;
    store.upsert (updated);

    // Only folders that stay inside this song's stems folder are ever removed.
    const auto stemsRoot = songDirectory.getChildFile ("stems");
    for (const auto& folder : previousFolders)
    {
        if (folder == jobFolder || ! folder.starts_with ("stems/") || folder.find ("..") != std::string::npos
            || folder.find ('\\') != std::string::npos || folder.find (':') != std::string::npos)
            continue;
        const auto target = songDirectory.getChildFile (juce::String::fromUTF8 (folder.c_str()));
        if (target.isAChildOf (stemsRoot) && ! target.isSymbolicLink())
            target.deleteRecursively();
    }
    return updated;
}
} // namespace gc::worker

// AppController: optional import from a web address (port of AppModel+URLImport.swift).
#include "gc/app/AppController.h"

#include "gc/import/Artwork.h"
#include "gc/support/Localization.h"

namespace gc::app
{
std::optional<std::vector<std::string>> AppController::ytDlp() const
{
    if (! ffmpegTool())
        return std::nullopt;
    return config.ytDlp();
}

void AppController::setURLImportPresented (bool on)
{
    urlImportPresented = on;
    changed();
}

void AppController::importFromWeb (const std::string& addressText, DownloadPermission permission)
{
    if (webImportToken)
        return;
    WebAddress address;
    try
    {
        address = URLDownloader::validate (addressText);
    }
    catch (const std::exception& error)
    {
        showError (error);
        return;
    }
    const auto tool = ytDlp();
    if (! tool)
    {
        showError (URLDownloadError::toolMissing());
        return;
    }
    const auto work = config.temporaryDirectory.getChildFile (juce::String ("gc-download-") + Uuid::random().upperString());
    webImportToken = process::CancelToken();
    changed();

    executor.background ([this, download = config.webDownloader, toolArgv = *tool, address, work, permission, token = *webImportToken,
                          songImporter = importer.get(), library = store.get(), manager = libraryManager.get(),
                          main = mainThread()] {
        std::optional<Song> imported;
        bool cancelled = false;
        std::string failure;
        try
        {
            const auto downloaded = download (toolArgv, address, work, permission, token);
            auto song = songImporter->importFile (downloaded.file);
            song.originalPath = address.text;
            // The file is named "download"; use what the page says (editable later).
            if (song.title == "download")
            {
                if (const auto title = downloaded.metadata ? downloaded.metadata->suggestedTitle() : std::nullopt)
                    song.title = *title;
                else if (! address.host.empty())
                    song.title = address.host;
            }
            if (song.artist.empty() && downloaded.metadata)
                if (const auto artist = downloaded.metadata->suggestedArtist())
                    song.artist = *artist;
            library->upsert (song);
            // Cover art is optional: a missing or unreadable thumbnail never fails the import.
            if (! song.artworkFileName && downloaded.thumbnail)
            {
                try
                {
                    juce::MemoryBlock data;
                    if (downloaded.thumbnail->loadFileAsData (data))
                    {
                        const auto* bytes = static_cast<const std::uint8_t*> (data.getData());
                        const auto jpeg = Artwork::squareCrop (std::vector<std::uint8_t> (bytes, bytes + data.getSize()));
                        song = manager->setArtwork (juce::MemoryBlock (jpeg.data(), jpeg.size()), song);
                    }
                }
                catch (const std::exception&)
                {
                }
            }
            imported = song;
        }
        catch (const URLDownloadError& error)
        {
            cancelled = error.kind() == URLDownloadError::Kind::cancelled;
            failure = error.what();
        }
        catch (const std::exception& error)
        {
            failure = error.what();
        }
        work.deleteRecursively();

        main ([this, imported, cancelled, failure] {
            webImportToken.reset();
            if (imported)
            {
                reloadSongs();
                libraryQuery.clearFilters();
                selectedID = imported->id;
            }
            else if (! cancelled)
            {
                urlImportPresented = false; // an alert cannot appear over the sheet
                showAlert ({ gc::tr ("Something went wrong").toStdString(), failure });
            }
            changed();
        });
    });
}

void AppController::cancelWebImport()
{
    if (webImportToken)
        webImportToken->cancel();
}
} // namespace gc::app

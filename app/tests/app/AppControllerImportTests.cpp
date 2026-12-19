// AppController web import (port of AppModel+URLImport.swift) with a fake
// yt-dlp download.
#include <catch2/catch_test_macros.hpp>

#include "AppControllerTestSupport.h"
#include "gc/gui/library/RootComponent.h"

#include <juce_graphics/juce_graphics.h>

using namespace gc;
using namespace gc::test;

namespace
{
using Tool = std::optional<std::vector<std::string>>;

struct FakeDownload
{
    std::optional<WebMetadata> metadata;
    bool thumbnail = false;
    std::optional<URLDownloadError> error;
    bool waitForCancel = false;

    std::vector<juce::File> works;
    std::vector<std::vector<std::string>> tools;
    std::vector<DownloadPermission> permissions;

    URLDownloader::Download operator() (const std::vector<std::string>& tool, const WebAddress&, const juce::File& work,
                                        DownloadPermission permission, const process::CancelToken& cancel)
    {
        works.push_back (work);
        tools.push_back (tool);
        permissions.push_back (permission);
        if (permission != DownloadPermission::confirmedByUser)
            throw URLDownloadError::notConfirmed();
        if (waitForCancel && cancel.isCancelled())
            throw URLDownloadError::cancelled();
        if (error)
            throw *error;
        work.createDirectory();
        URLDownloader::Download download;
        download.file = work.getChildFile ("download.wav");
        writeSignal (download.file, 1, stemSignal (StemKind::other));
        download.metadata = metadata;
        if (thumbnail)
        {
            juce::Image image (juce::Image::RGB, 64, 36, true);
            juce::MemoryOutputStream stream;
            juce::JPEGImageFormat jpeg;
            jpeg.writeImageToStream (image, stream);
            download.thumbnail = work.getChildFile ("download.jpg");
            download.thumbnail->replaceWithData (stream.getData(), stream.getDataSize());
        }
        return download;
    }
};

struct WebFixture
{
    std::shared_ptr<FakeDownload> download = std::make_shared<FakeDownload>();
    std::unique_ptr<AppFixture> fixture;

    explicit WebFixture (bool tools = true)
    {
        fixture = std::make_unique<AppFixture> ([this, tools] (app::AppController::Options& options) {
            if (tools)
            {
                options.ffmpeg = [] { return Tool (std::vector<std::string> { "/x/ffmpeg" }); };
                options.ytDlp = [] { return Tool (std::vector<std::string> { "/x/yt-dlp" }); };
            }
            options.webDownloader = [d = download] (const std::vector<std::string>& tool, const WebAddress& address,
                                                    const juce::File& work, DownloadPermission permission,
                                                    const process::CancelToken& cancel) {
                return (*d) (tool, address, work, permission, cancel);
            };
        });
    }

    app::AppController& app() { return fixture->app(); }
};
} // namespace

TEST_CASE ("AppController web import: yt-dlp is offered only together with FFmpeg", "[app][webimport]")
{
    WebFixture none (false);
    CHECK_FALSE (none.app().ytDlp().has_value());
    AppFixture onlyYtDlp ([] (app::AppController::Options& options) {
        options.ytDlp = [] { return Tool (std::vector<std::string> { "/x/yt-dlp" }); };
    });
    CHECK_FALSE (onlyYtDlp.app().ytDlp().has_value());
    WebFixture both;
    CHECK (both.app().ytDlp() == Tool (std::vector<std::string> { "/x/yt-dlp" }));
}

TEST_CASE ("AppController web import: the page's title and artist name the song and the download is removed", "[app][webimport]")
{
    WebFixture f;
    f.download->metadata = WebMetadata::fromJsonLine (R"json({"title": "Artist X - Song Y (Official Video)", "uploader": "Artist X", "artist": null, "track": null})json");
    auto query = f.app().query();
    query.search = "zzz";
    f.app().setQuery (query);

    f.app().importFromWeb ("  https://example.com/watch?v=1 ", DownloadPermission::confirmedByUser);
    CHECK (f.app().urlImportInProgress());
    f.fixture->executor.drain();

    CHECK_FALSE (f.app().urlImportInProgress());
    REQUIRE (f.app().songs().size() == 1);
    const auto& song = f.app().songs()[0];
    CHECK (song.title == "Song Y");
    CHECK (song.artist == "Artist X");
    CHECK (song.originalPath == "https://example.com/watch?v=1");
    CHECK (f.app().selectedSongID() == song.id);
    CHECK_FALSE (f.app().query().isFiltered());
    REQUIRE (f.download->works.size() == 1);
    CHECK (f.download->works[0].getFileName().startsWith ("gc-download-"));
    CHECK_FALSE (f.download->works[0].exists());
    CHECK (f.download->tools[0] == std::vector<std::string> { "/x/yt-dlp" });
    CHECK_FALSE (f.app().alert().has_value());
}

TEST_CASE ("AppController web import: without metadata the host names the song; a thumbnail becomes the artwork", "[app][webimport]")
{
    WebFixture f;
    f.download->thumbnail = true;
    f.app().importFromWeb ("https://media.example.org/a", DownloadPermission::confirmedByUser);
    f.fixture->executor.drain();
    REQUIRE (f.app().songs().size() == 1);
    const auto song = f.app().songs()[0];
    CHECK (song.title == "media.example.org");
    REQUIRE (song.artworkFileName.has_value());
    CHECK (f.app().artworkFile (song).has_value());
}

TEST_CASE ("AppController web import: errors close the sheet and alert; cancelling is silent", "[app][webimport]")
{
    WebFixture f;
    f.app().setURLImportPresented (true);
    f.download->error = URLDownloadError::failed ("ERROR: unsupported site");
    f.app().importFromWeb ("https://example.com/x", DownloadPermission::confirmedByUser);
    f.fixture->executor.drain();
    CHECK_FALSE (f.app().isURLImportPresented());
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->message == URLDownloadError::failed ("ERROR: unsupported site").what());
    CHECK (f.app().songs().empty());
    CHECK_FALSE (f.download->works.back().exists());

    f.app().dismissAlert();
    f.app().setURLImportPresented (true);
    f.download->error.reset();
    f.download->waitForCancel = true;
    f.app().importFromWeb ("https://example.com/y", DownloadPermission::confirmedByUser);
    f.app().importFromWeb ("https://example.com/z", DownloadPermission::confirmedByUser); // ignored: one at a time
    f.app().cancelWebImport();
    f.fixture->executor.drain();
    CHECK_FALSE (f.app().alert().has_value());
    CHECK (f.app().isURLImportPresented());
    CHECK (f.download->works.size() == 2);
    CHECK_FALSE (f.app().urlImportInProgress());
}

TEST_CASE ("AppController web import: invalid addresses, a missing tool and no confirmation are refused", "[app][webimport]")
{
    WebFixture f;
    f.app().importFromWeb ("file:///etc/passwd", DownloadPermission::confirmedByUser);
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->message == URLDownloadError::invalidAddress().what());
    CHECK_FALSE (f.app().urlImportInProgress());

    WebFixture noTool (false);
    noTool.app().importFromWeb ("https://example.com/x", DownloadPermission::confirmedByUser);
    REQUIRE (noTool.app().alert().has_value());
    CHECK (noTool.app().alert()->message == URLDownloadError::toolMissing().what());

    f.app().dismissAlert();
    f.app().importFromWeb ("https://example.com/x", DownloadPermission::notConfirmed);
    f.fixture->executor.drain();
    REQUIRE (f.app().alert().has_value());
    CHECK (f.app().alert()->message == URLDownloadError::notConfirmed().what());
    CHECK (f.app().songs().empty());
}

TEST_CASE ("AppController web import: the open sheet closes itself after a successful import", "[app][webimport][gui]")
{
    // Swift WebImportSheet: onChange(urlImportInProgress) true → false without an alert → dismiss().
    WebFixture f;
    f.app().setURLImportPresented (true);
    gc::gui::WebImportDialog dialog (f.app());
    f.app().importFromWeb ("https://example.com/watch?v=1", DownloadPermission::confirmedByUser);
    CHECK (f.app().isURLImportPresented()); // stays open while downloading
    f.fixture->executor.drain();
    CHECK (f.app().songs().size() == 1);
    CHECK_FALSE (f.app().alert().has_value());
    CHECK_FALSE (f.app().isURLImportPresented());
}

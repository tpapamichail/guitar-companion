// Port of URLDownloaderTests.swift. The stand-in for yt-dlp is a Python script
// run through the test machine's interpreter (the "platform launcher"), so the
// same tests run on every OS. `findsTheToolOnlyInStandardLocations` is ported in
// tests/process/ToolLocatorTests.cpp (WP3).
#include <catch2/catch_test_macros.hpp>

#include "gc/import/AudioImporter.h"
#include "gc/import/URLDownloader.h"

#include "process/TestPython.h"
#include "support/AudioTestSupport.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <vector>

using gc::DownloadPermission;
using gc::URLDownloadError;
using gc::URLDownloader;

namespace
{
std::optional<URLDownloadError::Kind> validationError (const std::string& text)
{
    try
    {
        URLDownloader::validate (text);
    }
    catch (const URLDownloadError& error)
    {
        return error.kind();
    }
    return std::nullopt;
}

std::vector<std::string> argumentsFor (const std::string& address, const std::string& outputTemplate = "/w/download.%(ext)s")
{
    return URLDownloader::arguments (URLDownloader::validate (address), outputTemplate);
}

/** The path with every symbolic link resolved (macOS temp folders live behind /var). */
std::string resolved (const juce::File& file)
{
    const auto utf8 = file.getFullPathName().toStdString();
    const auto path = std::filesystem::canonical (std::filesystem::path (std::u8string (utf8.begin(), utf8.end())));
    const auto result = path.u8string();
    return std::string (result.begin(), result.end());
}

std::string pythonString (const juce::File& file)
{
    return nlohmann::json (file.getFullPathName().toStdString()).dump();
}

/** A Python script standing in for yt-dlp: logs its arguments (and its
    environment's names), copies a WAV to the `-o` location and prints the
    final path, or runs `body`. */
struct Stub
{
    gc::test::TempDirectory dir;
    std::optional<juce::File> python = gc::test::python();

    std::vector<std::string> tool (const std::optional<std::string>& body = std::nullopt, bool thumbnail = false)
    {
        const auto source = dir / "fixture.wav";
        gc::test::writeTone (source, 1);
        std::string text = "import json, os, shutil, sys, time\n"
                           "args = sys.argv[1:]\n"
                           "open("
                           + pythonString (dir / "args.txt")
                           + ", 'w', encoding='utf-8').write('\\n'.join(args) + '\\n')\n"
                             "open("
                           + pythonString (dir / "env.txt")
                           + ", 'w', encoding='utf-8').write(json.dumps(dict(os.environ)))\n";
        if (body)
        {
            text += *body + "\n";
        }
        else
        {
            text += "out = args[args.index('-o') + 1]\n"
                    "base = out[:-len('.%(ext)s')]\n"
                    "file = base + '.wav'\n"
                    "shutil.copyfile("
                    + pythonString (source) + ", file)\n";
            if (thumbnail)
                text += "open(base + '.jpg', 'wb').write(b'JPEG')\n";
            text += "print('[download] progress line')\n"
                    "print('{\"title\": \"Artist X - Song Y (Official Video)\", \"uploader\": \"Artist X\", "
                    "\"artist\": null, \"track\": null}')\n"
                    "print(file)\n";
        }
        const auto script = dir / "yt-dlp.py";
        script.replaceWithText (juce::String::fromUTF8 (text.c_str()));
        return { python->getFullPathName().toStdString(), "-I", script.getFullPathName().toStdString() };
    }

    std::vector<std::string> loggedArguments() const
    {
        juce::StringArray lines;
        (dir / "args.txt").readLines (lines);
        std::vector<std::string> result;
        for (const auto& line : lines)
            if (line.isNotEmpty())
                result.push_back (line.toStdString());
        return result;
    }

    juce::File work() const { return dir / "work"; }
};

std::optional<URLDownloadError> downloadError (const std::function<void()>& body)
{
    try
    {
        body();
    }
    catch (const URLDownloadError& error)
    {
        return error;
    }
    return std::nullopt;
}

const auto confirmed = DownloadPermission::confirmedByUser;
} // namespace

TEST_CASE ("URLDownloader: accepts web addresses", "[import][urldownloader]")
{
    for (const auto* text : { "https://example.com/watch?v=1", "http://example.org/a/b.mp3", "  https://example.com/x  " })
    {
        INFO (text);
        const auto address = URLDownloader::validate (text);
        CHECK ((address.scheme == "https" || address.scheme == "http"));
    }
    const auto address = URLDownloader::validate (" HTTPS://user@Example.com:8080/x?y=1#z\n");
    CHECK (address.text == "HTTPS://user@Example.com:8080/x?y=1#z");
    CHECK (address.scheme == "https");
    CHECK (address.host == "Example.com");
}

TEST_CASE ("URLDownloader: rejects anything else", "[import][urldownloader]")
{
    for (const auto* text : { "", "ftp://example.com/a", "file:///etc/passwd", "-o /tmp/x", "--exec rm", "https://",
                              "javascript:alert(1)", "example.com/no-scheme", "https://exa mple.com/", "https:example.com",
                              "https://example.com:port/", "https://ex\tample.com/", "https://ex\"ample.com/" })
    {
        INFO (text);
        CHECK (validationError (text) == URLDownloadError::Kind::invalidAddress);
    }
}

TEST_CASE ("URLDownloader: arguments ignore user config and end with the address", "[import][urldownloader]")
{
    const auto args = argumentsFor ("https://example.com/v");
    CHECK (std::find (args.begin(), args.end(), "--ignore-config") != args.end());
    CHECK (std::find (args.begin(), args.end(), "--no-playlist") != args.end());
    REQUIRE (args.size() >= 2);
    CHECK (std::vector<std::string> (args.end() - 2, args.end()) == std::vector<std::string> { "--", "https://example.com/v" });
    // No credentials or browser cookies: only freely accessible media.
    for (const auto& arg : args)
    {
        INFO (arg);
        CHECK (arg.find ("cookies") == std::string::npos);
        CHECK (arg != "--username");
        CHECK (arg != "--password");
        CHECK (arg.rfind ("--exec", 0) != 0);
    }
}

TEST_CASE ("URLDownloader: prints metadata before the file path", "[import][urldownloader]")
{
    const auto args = argumentsFor ("https://example.com/v", "/w/d.%(ext)s");
    std::vector<std::string> prints;
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i] == "--print")
            prints.push_back (args[i + 1]);
    CHECK (prints == std::vector<std::string> { "after_move:%(.{title,uploader,artist,track})j", "after_move:filepath" });
}

TEST_CASE ("URLDownloader: extracts audio to a format the importer accepts", "[import][urldownloader]")
{
    // Sites often serve their best audio as Opus in WebM, which the importer rejects.
    const auto args = argumentsFor ("https://example.com/v");
    const auto format = std::find (args.begin(), args.end(), "--audio-format");
    REQUIRE (format != args.end());
    REQUIRE (format + 1 != args.end());
    CHECK (std::find (args.begin(), args.end(), "--extract-audio") != args.end());
    CHECK (*(format + 1) == "wav");
    const auto& supported = gc::AudioImporter::supportedExtensions();
    CHECK (std::find (supported.begin(), supported.end(), *(format + 1)) != supported.end());
}

TEST_CASE ("URLDownloader: asks for the thumbnail as JPEG", "[import][urldownloader]")
{
    const auto args = argumentsFor ("https://example.com/v", "/w/d.%(ext)s");
    CHECK (std::find (args.begin(), args.end(), "--write-thumbnail") != args.end());
    const auto convert = std::find (args.begin(), args.end(), "--convert-thumbnails");
    REQUIRE (convert != args.end());
    REQUIRE (convert + 1 != args.end());
    CHECK (*(convert + 1) == "jpg");
}

TEST_CASE ("URLDownloader: returns the thumbnail written next to the audio", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const auto result = URLDownloader (stub.tool (std::nullopt, true), stub.work())
                            .download (URLDownloader::validate ("https://example.com/song"), confirmed);
    REQUIRE (result.thumbnail.has_value());
    CHECK (result.thumbnail->getFileName() == "download.jpg");
    CHECK (result.thumbnail->loadFileAsString() == "JPEG");
}

TEST_CASE ("URLDownloader: a missing thumbnail is not an error", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const auto result = URLDownloader (stub.tool(), stub.work()).download (URLDownloader::validate ("https://example.com/song"), confirmed);
    CHECK_FALSE (result.thumbnail.has_value());
}

TEST_CASE ("URLDownloader: downloads into the work folder", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const URLDownloader downloader (stub.tool(), stub.work());
    const auto result = downloader.download (URLDownloader::validate ("https://example.com/song"), confirmed);
    REQUIRE (result.metadata.has_value());
    CHECK (result.metadata->suggestedTitle() == "Song Y");
    CHECK (result.metadata->suggestedArtist() == "Artist X");
    CHECK (result.file.getParentDirectory().getFullPathName().toStdString() == resolved (stub.work()));
    CHECK (result.file.getFileName() == "download.wav");
    CHECK (result.file.existsAsFile());
    const auto args = stub.loggedArguments();
    REQUIRE (args.size() >= 2);
    CHECK (std::vector<std::string> (args.end() - 2, args.end()) == std::vector<std::string> { "--", "https://example.com/song" });
    const auto output = std::find (args.begin(), args.end(), "-o");
    REQUIRE (output != args.end());
    CHECK (*(output + 1) == stub.work().getChildFile ("download.%(ext)s").getFullPathName().toStdString());
}

TEST_CASE ("URLDownloader: the tool gets only a minimal environment", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    gc::test::setEnvironmentVariable ("GC_TEST_SECRET_COOKIE", "should-not-leak");
    URLDownloader (stub.tool(), stub.work()).download (URLDownloader::validate ("https://example.com/song"), confirmed);
    gc::test::setEnvironmentVariable ("GC_TEST_SECRET_COOKIE", nullptr);
    const auto environment = nlohmann::json::parse ((stub.dir / "env.txt").loadFileAsString().toStdString());
    CHECK_FALSE (environment.contains ("GC_TEST_SECRET_COOKIE"));
    REQUIRE (environment.contains ("HOME"));
    CHECK (environment["HOME"] == stub.work().getFullPathName().toStdString());
    CHECK (environment.contains ("PATH"));
}

TEST_CASE ("URLDownloader: nothing runs without the user's confirmation", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const URLDownloader downloader (stub.tool(), stub.work());
    const auto error = downloadError ([&]
                                      { downloader.download (URLDownloader::validate ("https://example.com/song"),
                                                             DownloadPermission::notConfirmed); });
    REQUIRE (error.has_value());
    CHECK (error->kind() == URLDownloadError::Kind::notConfirmed);
    CHECK_FALSE ((stub.dir / "args.txt").exists());
    CHECK_FALSE (stub.work().exists());
}

TEST_CASE ("URLDownloader: a missing tool is reported", "[import][urldownloader]")
{
    gc::test::TempDirectory dir;
    for (const auto& tool : { std::vector<std::string> {}, std::vector<std::string> { (dir / "yt-dlp").getFullPathName().toStdString() } })
    {
        const auto error = downloadError ([&]
                                          { URLDownloader (tool, dir / "work")
                                                .download (URLDownloader::validate ("https://example.com/song"), confirmed); });
        REQUIRE (error.has_value());
        CHECK (error->kind() == URLDownloadError::Kind::toolMissing);
        CHECK (std::string (error->what()) == "yt-dlp and FFmpeg are needed. Install them with Homebrew: brew install yt-dlp ffmpeg");
    }
}

TEST_CASE ("URLDownloader: rejects a reported path outside the work folder", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const auto outside = stub.dir / "outside.wav";
    outside.replaceWithText ("RIFF");
    const auto escaping = stub.work().getFullPathName() + juce::File::getSeparatorString() + ".."
                          + juce::File::getSeparatorString() + "outside.wav";
    for (const auto& body : { "print(" + pythonString (outside) + ")", std::string ("print('relative.wav')"),
                              "print(" + nlohmann::json (escaping.toStdString()).dump() + ")",
                              "print(" + pythonString (stub.work().getChildFile ("missing.wav")) + ")", std::string ("pass") })
    {
        INFO (body);
        const URLDownloader downloader (stub.tool (body), stub.work());
        const auto error = downloadError ([&] { downloader.download (URLDownloader::validate ("https://example.com/song"), confirmed); });
        REQUIRE (error.has_value());
        CHECK (error->kind() == URLDownloadError::Kind::unexpectedOutput);
        CHECK (std::string (error->what()) == "The downloader reported an unexpected file.");
    }
}

#if ! JUCE_WINDOWS
TEST_CASE ("URLDownloader: rejects a symbolic link that leaves the work folder", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const auto outside = stub.dir / "outside.wav";
    outside.replaceWithText ("RIFF");
    const auto link = stub.work().getChildFile ("download.wav");
    const URLDownloader downloader (stub.tool ("import os\nos.symlink(" + pythonString (outside) + ", " + pythonString (link)
                                               + ")\nprint(" + pythonString (link) + ")"),
                                    stub.work());
    const auto error = downloadError ([&] { downloader.download (URLDownloader::validate ("https://example.com/song"), confirmed); });
    REQUIRE (error.has_value());
    CHECK (error->kind() == URLDownloadError::Kind::unexpectedOutput);
}

TEST_CASE ("URLDownloader: ignores a thumbnail that links outside the work folder", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const auto outside = stub.dir / "secret.jpg";
    outside.replaceWithText ("SECRET");
    const auto audio = stub.work().getChildFile ("download.wav");
    const URLDownloader downloader (stub.tool ("import os\nopen(" + pythonString (audio) + ", 'wb').write(b'RIFF')\nos.symlink("
                                               + pythonString (outside) + ", " + pythonString (stub.work().getChildFile ("download.jpg"))
                                               + ")\nprint(" + pythonString (audio) + ")"),
                                    stub.work());
    const auto result = downloader.download (URLDownloader::validate ("https://example.com/song"), confirmed);
    CHECK_FALSE (result.thumbnail.has_value());
}
#endif

TEST_CASE ("URLDownloader: reports the tool's error", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const URLDownloader downloader (
        stub.tool ("sys.stderr.write('WARNING: slow\\nERROR: This video is DRM protected\\nmore\\n')\nsys.exit(1)"), stub.work());
    const auto error = downloadError ([&] { downloader.download (URLDownloader::validate ("https://example.com/song"), confirmed); });
    REQUIRE (error.has_value());
    CHECK (error->kind() == URLDownloadError::Kind::failed);
    CHECK (error->message() == "ERROR: This video is DRM protected");
    CHECK (std::string (error->what()) == "The download failed: ERROR: This video is DRM protected");

    const URLDownloader silent (stub.tool ("sys.exit(3)"), stub.work());
    const auto status = downloadError ([&] { silent.download (URLDownloader::validate ("https://example.com/song"), confirmed); });
    REQUIRE (status.has_value());
    CHECK (status->message() == "exit status 3");
}

TEST_CASE ("URLDownloader: cancelling stops the tool", "[import][urldownloader][python]")
{
    Stub stub;
    if (! stub.python)
        SKIP ("no Python 3 interpreter");
    const URLDownloader downloader (stub.tool ("time.sleep(30)"), stub.work());
    gc::process::CancelToken token;
    std::thread canceller ([token]
                           {
                               std::this_thread::sleep_for (std::chrono::milliseconds (300));
                               token.cancel();
                           });
    const auto started = std::chrono::steady_clock::now();
    const auto error = downloadError ([&] { downloader.download (URLDownloader::validate ("https://example.com/song"), confirmed, &token); });
    canceller.join();
    REQUIRE (error.has_value());
    CHECK (error->kind() == URLDownloadError::Kind::cancelled);
    CHECK (std::chrono::steady_clock::now() - started < std::chrono::seconds (10));
}

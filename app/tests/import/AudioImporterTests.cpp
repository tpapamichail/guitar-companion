// Port of AudioImporterTests.swift, plus the JUCE port's decoder rules.
#include <catch2/catch_test_macros.hpp>

#include "gc/import/AudioImporter.h"
#include "support/AudioTestSupport.h"

#include <cmath>

using gc::AppPaths;
using gc::AudioImporter;
using gc::ImportError;
using gc::test::fixture;
using gc::test::TempDirectory;

namespace
{
std::optional<ImportError> importErrorOf (const std::function<void()>& action)
{
    try
    {
        action();
    }
    catch (const ImportError& e)
    {
        return e;
    }
    return std::nullopt;
}

AppPaths makePaths (const juce::File& root)
{
    AppPaths paths (root);
    paths.createDirectories();
    return paths;
}

int songDirectoryCount (const AppPaths& paths)
{
    return paths.songs().getNumberOfChildFiles (juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles)
           + paths.songs().getNumberOfChildFiles (juce::File::findFilesAndDirectories, ".*");
}

/** M4A decoding on this OS: CoreAudio on macOS, else a real FFmpeg from the
    fixed directories, else nothing (the caller skips). */
std::optional<gc::DecoderOptions> m4aDecoding()
{
    gc::DecoderOptions options;
#if JUCE_MAC
    return options;
#else
    for (const auto* dir : { "/usr/bin", "/usr/local/bin" })
        if (const auto tool = juce::File (dir).getChildFile ("ffmpeg"); tool.existsAsFile())
        {
            options.ffmpeg = { tool.getFullPathName().toStdString() };
            return options;
        }
    return std::nullopt;
#endif
}
} // namespace

TEST_CASE ("AudioImporter: imports WAV into the managed song directory", "[import][importer]")
{
    TempDirectory root;
    const auto source = root / "My Riff.wav";
    gc::test::writeTone (source, 1.5, 48000.0);
    const auto paths = makePaths (root / "lib");

    const auto song = AudioImporter (paths).importFile (source);

    CHECK (song.title == "My Riff");
    CHECK (std::abs (song.durationSeconds - 1.5) < 0.01);
    CHECK (song.sampleRate == 48000.0);
    CHECK (song.originalPath == source.getFullPathName().toStdString());
    CHECK (song.sourceFileName == "source.wav");
    CHECK (song.artist.empty());
    CHECK (song.album.empty());
    CHECK (song.artworkFileName == std::nullopt);
    const auto copy = paths.songDirectory (song.id).getChildFile ("source.wav");
    CHECK (copy.hasIdenticalContentTo (source));
    CHECK (source.existsAsFile()); // the original must remain untouched
}

TEST_CASE ("AudioImporter: reads tags and artwork from M4A", "[import][importer]")
{
    const auto decoding = m4aDecoding();
    if (! decoding)
        SKIP ("no M4A decoder on this machine (FFmpeg not installed)");
    TempDirectory root;
    const auto paths = makePaths (root.file());
    const auto song = AudioImporter (paths, *decoding).importFile (fixture ("tagged.m4a"));
    CHECK (song.title == "Fixture Title");
    CHECK (song.artist == "Fixture Artist");
    CHECK (song.album == "Fixture Album");
    CHECK (std::abs (song.durationSeconds - 2.0) < 0.1);
    CHECK (song.sourceFileName == "source.m4a");
    REQUIRE (song.artworkFileName.has_value());
    CHECK (*song.artworkFileName == "artwork.png");
    CHECK (paths.songDirectory (song.id).getChildFile (juce::String (*song.artworkFileName)).existsAsFile());
}

TEST_CASE ("AudioImporter: imports compressed formats", "[import][importer]")
{
    for (const auto* name : { "plain.mp3", "plain.flac" })
    {
        INFO (name);
        TempDirectory root;
        const auto paths = makePaths (root.file());
        const auto song = AudioImporter (paths).importFile (fixture (name));
        CHECK (std::abs (song.durationSeconds - 2.0) < 0.1);
        CHECK (song.sampleRate > 0);
    }
}

TEST_CASE ("AudioImporter: rejects an unsupported extension", "[import][importer]")
{
    TempDirectory root;
    const auto file = root / "notes.txt";
    REQUIRE (file.replaceWithText ("hello"));
    const auto paths = makePaths (root / "lib");
    const auto error = importErrorOf ([&] { AudioImporter (paths).importFile (file); });
    REQUIRE (error.has_value());
    CHECK (*error == ImportError (ImportError::Kind::unsupportedFormat, "txt"));
    CHECK (std::string (error->what()) == "Unsupported audio format: .txt");
}

TEST_CASE ("AudioImporter: rejects corrupt audio and leaves no debris", "[import][importer]")
{
    TempDirectory root;
    const auto paths = makePaths (root.file());
    const auto error = importErrorOf ([&] { AudioImporter (paths).importFile (fixture ("corrupt.mp3")); });
    REQUIRE (error.has_value());
    CHECK (*error == ImportError (ImportError::Kind::unreadable, "corrupt.mp3"));
    CHECK (std::string (error->what()) == "The file corrupt.mp3 could not be decoded as audio.");
    CHECK (songDirectoryCount (paths) == 0);
}

TEST_CASE ("AudioImporter: rejects a missing file", "[import][importer]")
{
    TempDirectory root;
    const auto paths = makePaths (root.file());
    const auto error = importErrorOf ([&] { AudioImporter (paths).importFile (root / "ghost.wav"); });
    REQUIRE (error.has_value());
    CHECK (*error == ImportError (ImportError::Kind::fileNotFound, "ghost.wav"));
    CHECK (std::string (error->what()) == "File not found: ghost.wav");

    REQUIRE ((root / "folder.wav").createDirectory());
    CHECK (importErrorOf ([&] { AudioImporter (paths).importFile (root / "folder.wav"); })
           == ImportError (ImportError::Kind::fileNotFound, "folder.wav"));
}

TEST_CASE ("AudioImporter: supported extensions match the specification", "[import][importer]")
{
    CHECK (AudioImporter::supportedExtensions() == std::vector<std::string> { "mp3", "wav", "flac", "m4a", "aac", "aif", "aiff" });
}

TEST_CASE ("AudioImporter: M4A without any decoder fails clearly and leaves no debris", "[import][importer]")
{
    TempDirectory root;
    const auto paths = makePaths (root.file());
    gc::DecoderOptions options;
    options.systemDecoders = false;
    const auto error = importErrorOf ([&] { AudioImporter (paths, options).importFile (fixture ("tagged.m4a")); });
    REQUIRE (error.has_value());
    CHECK (*error == ImportError (ImportError::Kind::decoderMissing, "m4a"));
    CHECK (std::string (error->what()) == "Decoding .m4a files needs FFmpeg. Install FFmpeg and try again.");
    CHECK (songDirectoryCount (paths) == 0);
}

TEST_CASE ("AudioImporter: the content, not the extension, picks the decoder", "[import][importer]")
{
    TempDirectory root;
    const auto source = root / "Actually A Wave.MP3";
    gc::test::writeTone (source, 0.75, 22050.0, 1);
    const auto paths = makePaths (root / "lib");
    const auto song = AudioImporter (paths).importFile (source);
    CHECK (song.sourceFileName == "source.mp3"); // lower-cased import extension
    CHECK (song.sampleRate == 22050.0);
    CHECK (std::abs (song.durationSeconds - 0.75) < 0.001);
}

TEST_CASE ("AudioImporter: non-ASCII names import and the original is only read", "[import][importer]")
{
    TempDirectory root;
    const auto source = root.file().getChildFile (juce::CharPointer_UTF8 ("Καλημέρα \xc3\xa9t\xc3\xa9.flac"));
    REQUIRE (fixture ("plain.flac").copyFileTo (source));
    const auto before = source.getLastModificationTime();
    const auto paths = makePaths (root / "lib");

    const auto song = AudioImporter (paths).importFile (source);

    CHECK (song.title == juce::String (juce::CharPointer_UTF8 ("Καλημέρα \xc3\xa9t\xc3\xa9")).toStdString());
    CHECK (source.hasIdenticalContentTo (fixture ("plain.flac")));
    CHECK (source.getLastModificationTime() == before);
    CHECK (paths.songDirectory (song.id).getChildFile ("source.flac").hasIdenticalContentTo (source));
}

#if ! JUCE_WINDOWS
TEST_CASE ("AudioImporter: a symbolic link is resolved to its target", "[import][importer]")
{
    TempDirectory root;
    const auto target = root / "Real Song.wav";
    gc::test::writeTone (target, 0.5);
    const auto link = root / "Link.wav";
    REQUIRE (target.createSymbolicLink (link, true));
    const auto paths = makePaths (root / "lib");

    const auto song = AudioImporter (paths).importFile (link);
    CHECK (song.originalPath == target.getFullPathName().toStdString());
    CHECK (song.title == "Real Song");
    CHECK (link.isSymbolicLink());
}
#endif

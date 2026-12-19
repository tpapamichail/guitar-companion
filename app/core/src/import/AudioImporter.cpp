#include "gc/import/AudioImporter.h"

#include "gc/import/Artwork.h"
#include "gc/import/AudioSniffer.h"
#include "gc/import/MetadataReader.h"

#include <algorithm>

namespace gc
{
namespace
{
std::string describe (ImportError::Kind kind, const std::string& value)
{
    switch (kind)
    {
        case ImportError::Kind::unsupportedFormat: return "Unsupported audio format: ." + value;
        case ImportError::Kind::fileNotFound: return "File not found: " + value;
        case ImportError::Kind::unreadable: return "The file " + value + " could not be decoded as audio.";
        case ImportError::Kind::decoderMissing:
            return "Decoding ." + value + " files needs FFmpeg. Install FFmpeg and try again.";
    }
    return value;
}

juce::File resolvingSymlinks (juce::File file)
{
    for (int depth = 0; depth < 32 && file.isSymbolicLink(); ++depth)
        file = file.getLinkedTarget();
    return file;
}

/** Removes a half-written song directory; only ever `Songs/<UUID>/`. */
class SongDirectoryGuard
{
public:
    explicit SongDirectoryGuard (juce::File dir) : directory (std::move (dir)) {}
    ~SongDirectoryGuard()
    {
        if (! committed)
            directory.deleteRecursively();
    }
    void commit() { committed = true; }

private:
    juce::File directory;
    bool committed = false;
};

void require (bool ok, const juce::String& what)
{
    if (! ok)
        throw std::runtime_error (what.toStdString());
}
} // namespace

ImportError::ImportError (Kind k, std::string v) : std::runtime_error (describe (k, v)), kind (k), value (std::move (v)) {}

const std::vector<std::string>& AudioImporter::supportedExtensions()
{
    static const std::vector<std::string> extensions { "mp3", "wav", "flac", "m4a", "aac", "aif", "aiff" };
    return extensions;
}

AudioImporter::AudioImporter (AppPaths p, DecoderOptions d) : paths (std::move (p)), decoders (std::move (d)) {}

Song AudioImporter::importFile (const juce::File& requested, Date date) const
{
    const auto file = resolvingSymlinks (requested);
    const auto fileName = file.getFileName().toStdString();
    const auto ext = file.getFileExtension().fromFirstOccurrenceOf (".", false, false).toLowerCase().toStdString();
    const auto& supported = supportedExtensions();
    if (std::find (supported.begin(), supported.end(), ext) == supported.end())
        throw ImportError (ImportError::Kind::unsupportedFormat, ext);
    if (! file.existsAsFile())
        throw ImportError (ImportError::Kind::fileNotFound, fileName);

    // Sniffing first: decoders can be permissive with random data (decision 10).
    const auto container = AudioSniffer::container (file);
    if (! container)
        throw ImportError (ImportError::Kind::unreadable, fileName);

    // Decoding proves the file is real audio before anything is copied.
    double sampleRate = 0, duration = 0;
    try
    {
        const auto decoded = AudioDecoders::open (file, *container, decoders);
        const auto& reader = decoded.reader();
        sampleRate = reader.sampleRate;
        if (reader.lengthInSamples <= 0 || sampleRate <= 0)
            throw ImportError (ImportError::Kind::unreadable, fileName);
        duration = static_cast<double> (reader.lengthInSamples) / sampleRate;
    }
    catch (const DecodeError& e)
    {
        if (e.kind == DecodeError::Kind::decoderMissing)
            throw ImportError (ImportError::Kind::decoderMissing, ext);
        throw ImportError (ImportError::Kind::unreadable, fileName);
    }

    const auto metadata = MetadataReader::read (file);
    Song song;
    song.id = Uuid::random();
    const auto directory = paths.songDirectory (song.id);
    SongDirectoryGuard guard (directory);
    require (directory.createDirectory().wasOk(), "Cannot create " + directory.getFullPathName());
    song.sourceFileName = "source." + ext;
    const auto copy = directory.getChildFile (juce::String (song.sourceFileName));
    require (file.copyFileTo (copy), "Cannot copy " + file.getFullPathName() + " into the library");
    if (metadata.artwork)
    {
        const auto name = "artwork." + Artwork::imageExtension (*metadata.artwork);
        require (directory.getChildFile (juce::String (name)).replaceWithData (metadata.artwork->data(), metadata.artwork->size()),
                 "Cannot write the artwork");
        song.artworkFileName = name;
    }
    guard.commit();

    song.title = metadata.title.value_or (file.getFileNameWithoutExtension().toStdString());
    song.artist = metadata.artist.value_or ("");
    song.album = metadata.album.value_or ("");
    song.durationSeconds = duration;
    song.sampleRate = sampleRate;
    song.originalPath = file.getFullPathName().toStdString();
    song.dateImported = date;
    return song;
}
} // namespace gc

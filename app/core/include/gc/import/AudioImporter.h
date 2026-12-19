#pragma once

#include "gc/domain/Song.h"
#include "gc/import/AudioDecoders.h"
#include "gc/library/AppPaths.h"
#include "gc/support/Date.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace gc
{
class ImportError : public std::runtime_error
{
public:
    enum class Kind
    {
        /** value = the lower-cased extension */
        unsupportedFormat,
        /** value = the file name */
        fileNotFound,
        /** value = the file name */
        unreadable,
        /** New in the JUCE port: M4A/AAC on an OS without a decoder and no FFmpeg.
            value = the lower-cased extension */
        decoderMissing
    };

    ImportError (Kind kind, std::string value);

    Kind kind;
    std::string value;

    friend bool operator== (const ImportError& a, const ImportError& b)
    {
        return a.kind == b.kind && a.value == b.value;
    }
};

/** Validates a local audio file, reads its metadata and copies it into the
    library (ARCHITECTURE decision 8: managed copy `Songs/<UUID>/source.<ext>`).
    The user's original file is only read, never moved or modified. */
class AudioImporter
{
public:
    static const std::vector<std::string>& supportedExtensions();

    explicit AudioImporter (AppPaths paths, DecoderOptions decoders = {});

    /** @throws ImportError, or std::runtime_error when the library cannot be written. */
    Song importFile (const juce::File& file, Date date = Date::now()) const;

private:
    AppPaths paths;
    DecoderOptions decoders;
};
} // namespace gc

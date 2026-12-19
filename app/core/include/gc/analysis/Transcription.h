#pragma once

#include "gc/worker/WorkerProtocol.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace gc
{
/** A word with its time in the source, as the worker transcribes it. */
using TranscribedWord = worker::TranscribedWord;

/** Languages the worker can transcribe (`auto` = detect); Swift
    `Lyrics.transcriptionLanguages`. */
using worker::transcriptionLanguages;

/** Swift `TranscriptionError`. */
class TranscriptionError : public std::runtime_error
{
public:
    enum class Kind
    {
        /** No worker, no vocals stem, or the worker cannot transcribe. */
        unavailable,
        /** The worker returned no usable word. */
        noWords
    };

    explicit TranscriptionError (Kind kind);
    Kind kind() const { return errorKind; }

private:
    Kind errorKind;
};

/** Groups aligned words into editable LRC lines (`[mm:ss.xxx]text`) and adds an
    empty line to clear the highlight over gaps of two seconds or more.
    Swift `Lyrics.transcribed(_:duration:)`.
    @throws TranscriptionError (noWords) when no word is usable. */
std::string transcribedLyrics (const std::vector<TranscribedWord>& words, double duration);
} // namespace gc

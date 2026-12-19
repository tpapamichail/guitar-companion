#pragma once

#include "gc/domain/MixerState.h"
#include "gc/domain/StemKind.h"
#include "gc/export/ExportFormat.h"
#include "gc/process/CancelToken.h"

#include <juce_core/juce_core.h>

#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace gc
{
/** Why an export failed (Swift `ExportError`); `what()` is the Swift `errorDescription`. */
class ExportError : public std::runtime_error
{
public:
    enum class Kind
    {
        nothingToExport,
        mismatchedStems,
        encoderMissing,
        encoderFailed,
        cancelled
    };

    explicit ExportError (Kind kind, const std::string& detail = {});
    Kind kind() const { return errorKind; }
    /** The encoder's own message for `encoderFailed`. */
    const std::string& detail() const { return errorDetail; }

private:
    Kind errorKind;
    std::string errorDetail;
};

struct ExportReport
{
    /** Peak of the mix before protection, linear (1.0 = 0 dBFS). */
    float sourcePeak = 0;
    /** Gain applied to keep the file below full scale (1 = untouched). */
    float normalizationGain = 1;
};

struct ExportOptions
{
    ExportFormat format = ExportFormat::wav;
    /** Speed (clamped to the player's 0.5…1.5); 1 = unchanged. */
    float rate = 1;
    /** Transposition in semitones (clamped to the player's ±12); 0 = unchanged. */
    float pitchSemitones = 0;
    /** argv prefix that runs FFmpeg (the executable, plus e.g. an interpreter for a
        stand-in), found with `process::ToolLocator::ffmpeg()` in fixed directories only
        (ARCHITECTURE decision 18). Needed for MP3 only. */
    std::vector<std::string> encoder;
    /** Where intermediate files go; a fresh folder in the system temp folder when unset.
        Never next to the export. */
    juce::File scratchDirectory;
    /** Optional: stops the export (ExportError::cancelled). */
    const process::CancelToken* cancel = nullptr;
};

/** Offline mixdown of stems with the mixer's gains and pans, written as 24-bit WAV or
    FLAC, or MP3 through FFmpeg. Two passes: measure the peak, then write with a single
    static gain if the mix would clip (peak kept at `ceiling`, about −0.18 dBFS) — never a
    limiter, so the export is transparent whenever it fits (ARCHITECTURE decision 11).
    With a speed or pitch change the mix is rendered at unity into float, stretched
    once, and then the same static gain is applied. */
class MixdownExporter
{
public:
    static constexpr float ceiling = 0.98f; // ≈ −0.18 dBFS
    static constexpr int chunkFrames = 32768;

    /** Renders into a hidden `.<name>.partial-<uuid>` file next to `destination` and
        replaces `destination` with it atomically on success; on failure or cancellation only
        that file is removed and an existing destination stays untouched.
        @throws ExportError, or std::runtime_error when a file cannot be read or written. */
    static ExportReport exportMix (const std::map<StemKind, juce::File>& stems, const MixerState& mixer,
                                   const juce::File& destination, const ExportOptions& options = {});
};
} // namespace gc

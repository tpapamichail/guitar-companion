#pragma once

#include "gc/domain/StemKind.h"
#include "gc/process/CancelToken.h"

#include <juce_core/juce_core.h>

#include <map>
#include <stdexcept>
#include <vector>

namespace gc::audio
{
/** The backing and vocals cannot be analysed together (Swift: `PlayerError.mismatchedStems`). */
class MismatchedStemsError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/** The processing was stopped through its cancel token. */
class ProcessingCancelled : public std::runtime_error
{
public:
    ProcessingCancelled() : std::runtime_error ("cancelled") {}
};

/** Reversible compensation for backing that dips as the singer gets louder. All
    instruments and both stereo channels share one gain curve. The analysis uses the
    separated audio before any mute, solo, fader or vocal leveling. */
class BackingStabilizer
{
public:
    static constexpr int hopsPerSecond = 20;
    /** Name of the folder (next to the stems) that holds the processed copies. */
    static constexpr const char* folderName = "stable-backing-v1";

    /** The stems to play: the vocals unchanged, every other stem replaced by a processed
        copy in `<stems>/stable-backing-v1/<kind>.wav` when the backing needs it (else the
        input map). A separation has its own immutable job directory; all copies are
        published with one rename so a simultaneous export never reads a half-written
        lane, and existing copies are reused.
        @throws MismatchedStemsError when the stems differ in format or length,
                ProcessingCancelled when `cancel` fires, std::runtime_error on I/O errors. */
    static std::map<StemKind, juce::File> processedStems (const std::map<StemKind, juce::File>& stems,
                                                          const process::CancelToken* cancel = nullptr);

    /** The gain curve (one linear gain per hop, empty = leave untouched) from per-hop
        vocal power, summed-backing power and backing peaks. */
    static std::vector<float> gains (const std::vector<double>& voice, const std::vector<double>& music,
                                     const std::vector<float>& peaks);
};
} // namespace gc::audio

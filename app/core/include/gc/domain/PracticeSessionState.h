#pragma once

#include "gc/support/Warnings.h"

#include "gc/domain/LoopRegion.h"
#include "gc/support/Uuid.h"

#include <optional>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc
{
struct Song;

/** Transient state retained while replacing the stems of the selected song. */
struct PlaybackBookmark
{
    Uuid songID;
    double position = 0;
    std::optional<LoopRegion> loop;
    bool wasPlaying = false;

    /** @param selection the selected song, or nullptr. */
    bool canRestore (const Song* selection) const;
};

enum class RecordingBlock
{
    noSong,
    loop,
    saving
};

std::optional<RecordingBlock> recordingBlockReason (bool loaded, bool looping, bool saving);
} // namespace gc
GC_END_EXACT_FLOAT_COMPARE

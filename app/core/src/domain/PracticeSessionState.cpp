#include "gc/domain/PracticeSessionState.h"

#include "gc/domain/Song.h"

namespace gc
{
bool PlaybackBookmark::canRestore (const Song* selection) const
{
    return selection != nullptr && selection->id == songID && selection->hasStems();
}

std::optional<RecordingBlock> recordingBlockReason (bool loaded, bool looping, bool saving)
{
    if (! loaded)
        return RecordingBlock::noSong;
    if (looping)
        return RecordingBlock::loop;
    return saving ? std::optional<RecordingBlock> (RecordingBlock::saving) : std::nullopt;
}
} // namespace gc

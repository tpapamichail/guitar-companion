#include "gc/library/LeveledVocals.h"

#include "gc/audio/VocalLeveler.h"

namespace gc
{
juce::File leveledVocals (const LibraryManager& library, const Song& song)
{
    return library.leveledVocals (song, &audio::VocalLeveler::render);
}
} // namespace gc

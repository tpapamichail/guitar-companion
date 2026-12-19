#pragma once

#include "gc/library/LibraryManager.h"

namespace gc
{
/** The song's leveled vocals (`vocals.leveled.wav` next to the vocals stem), rendered
    with `audio::VocalLeveler::render` on first use (ARCHITECTURE decision 30).
    Blocking; call it off the message thread.
    @throws LibraryError (noVocals) without a vocals stem, std::runtime_error when
            rendering fails (no leveled file is left behind). */
juce::File leveledVocals (const LibraryManager& library, const Song& song);
} // namespace gc

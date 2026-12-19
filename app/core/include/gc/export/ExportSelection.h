#pragma once

#include "gc/domain/MixerState.h"
#include "gc/domain/StemKind.h"
#include "gc/export/ExportFormat.h"

#include <string>

namespace gc
{
/** What to export from a song's stems (port of the Swift `ExportSelection` enum). */
struct ExportSelection
{
    enum class Kind
    {
        currentMix,
        vocalsOnly,
        withoutVocals,
        stem
    };

    Kind kind = Kind::currentMix;
    /** Only meaningful for `Kind::stem`. */
    StemKind stemKind = StemKind::vocals;

    static ExportSelection currentMix() { return { Kind::currentMix, StemKind::vocals }; }
    static ExportSelection vocalsOnly() { return { Kind::vocalsOnly, StemKind::vocals }; }
    static ExportSelection withoutVocals() { return { Kind::withoutVocals, StemKind::vocals }; }
    static ExportSelection stem (StemKind kind) { return { Kind::stem, kind }; }

    /** The mixer to render. Vocals/backing ignore solo so the result is what the name says. */
    MixerState mixer (const MixerState& current) const;

    /** Suggested file name, e.g. "Song - Mix (75%).mp3"; the speed is noted when it is not 100 %. */
    std::string fileName (const std::string& song, ExportFormat format, float speed) const;

    friend bool operator== (const ExportSelection& a, const ExportSelection& b)
    {
        return a.kind == b.kind && (a.kind != Kind::stem || a.stemKind == b.stemKind);
    }
};
} // namespace gc

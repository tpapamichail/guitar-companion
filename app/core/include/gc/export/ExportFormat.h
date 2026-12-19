#pragma once

#include <string_view>

namespace gc
{
/** File formats a mixdown can be written in. */
enum class ExportFormat
{
    wav,
    flac,
    mp3
};

/** "wav", "flac" or "mp3" (the Swift raw value). */
constexpr std::string_view fileExtension (ExportFormat format)
{
    switch (format)
    {
        case ExportFormat::wav: return "wav";
        case ExportFormat::flac: return "flac";
        case ExportFormat::mp3: return "mp3";
    }
    return "wav";
}

/** MP3 is encoded by an external tool (FFmpeg with LAME), if installed. */
constexpr bool needsExternalEncoder (ExportFormat format) { return format == ExportFormat::mp3; }
} // namespace gc

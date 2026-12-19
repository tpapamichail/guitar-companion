#include "gc/import/MetadataReader.h"

#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/tvariant.h>

namespace gc
{
namespace
{
std::optional<std::string> trimmedNonEmpty (const TagLib::String& value)
{
    const auto trimmed = juce::String::fromUTF8 (value.toCString (true)).trim();
    if (trimmed.isEmpty())
        return std::nullopt;
    return trimmed.toStdString();
}

TagLib::FileRef open (const juce::File& file)
{
#if JUCE_WINDOWS
    // TagLib opens wide paths on Windows (_wfopen), so non-ASCII names work.
    return TagLib::FileRef (file.getFullPathName().toWideCharPointer(), false);
#else
    return TagLib::FileRef (file.getFullPathName().toRawUTF8(), false);
#endif
}
} // namespace

AudioMetadata MetadataReader::read (const juce::File& file)
{
    AudioMetadata result;
    if (! file.existsAsFile())
        return result;
    const auto ref = open (file);
    if (ref.isNull())
        return result;
    if (const auto* tag = ref.tag())
    {
        result.title = trimmedNonEmpty (tag->title());
        result.artist = trimmedNonEmpty (tag->artist());
        result.album = trimmedNonEmpty (tag->album());
    }
    for (const auto& picture : ref.complexProperties ("PICTURE"))
    {
        const auto data = picture.value ("data").toByteVector();
        if (! data.isEmpty())
        {
            const auto* bytes = reinterpret_cast<const std::uint8_t*> (data.data());
            result.artwork = std::vector<std::uint8_t> (bytes, bytes + data.size());
            break;
        }
    }
    return result;
}
} // namespace gc

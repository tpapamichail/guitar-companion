#include "gc/gui/DebugFlags.h"

namespace gc::gui
{
namespace
{
struct Spelling
{
    const char* swift;
    const char* portable;
};

/** The value of a flag given as `-Swift value`, `--portable value` or `--portable=value`. */
std::optional<juce::String> valueOf (const juce::StringArray& arguments, Spelling spelling)
{
    const juce::String portable (spelling.portable);
    for (int i = 0; i < arguments.size(); ++i)
    {
        const auto& argument = arguments[i];
        if (argument.startsWith (portable + "="))
            return argument.fromFirstOccurrenceOf ("=", false, false);
        if ((argument == spelling.swift || argument == portable) && i + 1 < arguments.size())
            return arguments[i + 1];
    }
    return std::nullopt;
}

std::optional<juce::File> fileOf (const juce::StringArray& arguments, Spelling spelling, const juce::File& cwd)
{
    if (const auto value = valueOf (arguments, spelling); value && value->isNotEmpty())
        return cwd.getChildFile (*value); // absolute paths are kept as they are
    return std::nullopt;
}
} // namespace

bool DebugFlags::isActive() const
{
    return root || importAudio || snapshotDir || shortcutTest || lyrics || mode || quality;
}

DebugFlags DebugFlags::parse (const juce::StringArray& arguments, const juce::File& cwd)
{
    DebugFlags flags;
    flags.root = fileOf (arguments, { "-GCDebugRoot", "--gc-debug-root" }, cwd);
    flags.importAudio = fileOf (arguments, { "-GCDebugImport", "--gc-debug-import" }, cwd);
    flags.snapshotDir = fileOf (arguments, { "-GCDebugSnapshotDir", "--gc-debug-snapshot-dir" }, cwd);
    flags.shortcutTest = fileOf (arguments, { "-GCDebugShortcutTest", "--gc-debug-shortcut-test" }, cwd);
    flags.lyrics = fileOf (arguments, { "-GCDebugLyrics", "--gc-debug-lyrics" }, cwd);
    flags.mode = valueOf (arguments, { "-GCDebugMode", "--gc-debug-mode" });
    flags.quality = valueOf (arguments, { "-GCDebugQuality", "--gc-debug-quality" });
    flags.language = valueOf (arguments, { "-appLanguage", "--app-language" });
    return flags;
}
} // namespace gc::gui

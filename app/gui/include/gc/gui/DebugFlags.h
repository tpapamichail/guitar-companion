#pragma once

#include <juce_core/juce_core.h>

#include <optional>

namespace gc::gui
{
/** Debug automation arguments (DebugAutomation.swift; used by WP19).

    Each flag has the Swift spelling and a portable one, value as the next
    argument or after `=`:
      -GCDebugRoot / --gc-debug-root <dir>             library root for this run
      -GCDebugImport / --gc-debug-import <audio>
      -GCDebugSnapshotDir / --gc-debug-snapshot-dir <dir>
      -GCDebugMode / --gc-debug-mode <mode>             separation mode raw value
      -GCDebugQuality / --gc-debug-quality <tier>
      -GCDebugShortcutTest / --gc-debug-shortcut-test <audio>
      -GCDebugLyrics / --gc-debug-lyrics <file>
      -appLanguage / --app-language <el|en>             language for this run only
    Relative paths resolve against the working directory. */
struct DebugFlags
{
    std::optional<juce::File> root;
    std::optional<juce::File> importAudio;
    std::optional<juce::File> snapshotDir;
    std::optional<juce::File> shortcutTest;
    std::optional<juce::File> lyrics;
    std::optional<juce::String> mode;
    std::optional<juce::String> quality;
    std::optional<juce::String> language;

    /** Whether any GCDebug flag was given (the language override alone is not one). */
    bool isActive() const;

    static DebugFlags parse (const juce::StringArray& arguments,
                             const juce::File& workingDirectory = juce::File::getCurrentWorkingDirectory());
};
} // namespace gc::gui

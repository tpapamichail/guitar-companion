#pragma once

#include "gc/persist/SettingsStore.h"

#include <functional>
#include <optional>
#include <string_view>

namespace gc::persist
{
/** App-wide light/dark preference (port of AppearanceSettings.swift).
    `system` follows the OS and is stored as an absent `appAppearance` key.
    The apply callback runs at construction and on every change. */
class AppearanceSettings
{
public:
    enum class Mode
    {
        system,
        light,
        dark
    };

    AppearanceSettings (SettingsStore& store, std::function<void (Mode)> apply);

    Mode selection() const { return current; }
    void setSelection (Mode mode);

    static std::string_view toString (Mode mode);
    static std::optional<Mode> parse (std::string_view text);

private:
    SettingsStore& store;
    std::function<void (Mode)> apply;
    Mode current = Mode::system;
};
} // namespace gc::persist

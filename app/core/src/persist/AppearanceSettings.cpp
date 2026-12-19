#include "gc/persist/AppearanceSettings.h"

namespace gc::persist
{
namespace
{
constexpr auto key = "appAppearance";
}

AppearanceSettings::AppearanceSettings (SettingsStore& settingsStore, std::function<void (Mode)> applyMode)
    : store (settingsStore), apply (std::move (applyMode))
{
    if (const auto stored = store.getString (key))
        current = parse (stored->toStdString()).value_or (Mode::system);
    if (apply)
        apply (current);
}

void AppearanceSettings::setSelection (Mode mode)
{
    current = mode;
    if (mode == Mode::system)
        store.remove (key);
    else
        store.set (key, std::string (toString (mode)));
    if (apply)
        apply (mode);
}

std::string_view AppearanceSettings::toString (Mode mode)
{
    switch (mode)
    {
        case Mode::system: return "system";
        case Mode::light: return "light";
        case Mode::dark: return "dark";
    }
    return "system";
}

std::optional<AppearanceSettings::Mode> AppearanceSettings::parse (std::string_view text)
{
    for (auto mode : { Mode::system, Mode::light, Mode::dark })
        if (toString (mode) == text)
            return mode;
    return std::nullopt;
}
} // namespace gc::persist

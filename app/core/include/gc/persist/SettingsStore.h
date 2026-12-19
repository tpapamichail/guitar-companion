#pragma once

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

#include <optional>

namespace gc::persist
{
/** App preferences (port of the Swift app's UserDefaults use, plan §4.7).

    One JSON object in `<root>/settings.json` with the Swift keys and value
    shapes (`appLanguage`, `appAppearance`, `tunerReference`, `rigSettings`…).
    Every change is written immediately and atomically. A file that cannot be
    parsed as an object is copied to `settings.invalid.json` next to it and the
    store starts empty, so a damaged file never prevents launch and is not lost.

    Not thread-safe: use it on the message thread. */
class SettingsStore
{
public:
    explicit SettingsStore (juce::File file);

    const juce::File& file() const { return settingsFile; }

    bool contains (const std::string& key) const;
    std::optional<nlohmann::json> get (const std::string& key) const;
    /** The value when it is a string, otherwise nothing. */
    std::optional<juce::String> getString (const std::string& key) const;
    /** The value when it is a number, otherwise nothing. */
    std::optional<double> getDouble (const std::string& key) const;

    /** @throws std::runtime_error when the file cannot be written. */
    void set (const std::string& key, nlohmann::json value);
    /** @throws std::runtime_error when the file cannot be written. */
    void remove (const std::string& key);

private:
    void save() const;

    juce::File settingsFile;
    nlohmann::json values = nlohmann::json::object();
};
} // namespace gc::persist

#include "gc/persist/SettingsStore.h"

#include <stdexcept>

namespace gc::persist
{
SettingsStore::SettingsStore (juce::File file) : settingsFile (std::move (file))
{
    if (! settingsFile.existsAsFile())
        return;

    const auto text = settingsFile.loadFileAsString().toStdString();
    auto parsed = nlohmann::json::parse (text, nullptr, false);
    if (! parsed.is_discarded() && parsed.is_object())
    {
        values = std::move (parsed);
        return;
    }
    // Keep the damaged file for the user (and support) instead of losing it.
    settingsFile.copyFileTo (settingsFile.getSiblingFile (settingsFile.getFileNameWithoutExtension()
                                                          + ".invalid" + settingsFile.getFileExtension()));
}

bool SettingsStore::contains (const std::string& key) const { return values.contains (key); }

std::optional<nlohmann::json> SettingsStore::get (const std::string& key) const
{
    const auto found = values.find (key);
    if (found == values.end())
        return std::nullopt;
    return *found;
}

std::optional<juce::String> SettingsStore::getString (const std::string& key) const
{
    const auto found = values.find (key);
    if (found == values.end() || ! found->is_string())
        return std::nullopt;
    return juce::String::fromUTF8 (found->get_ref<const std::string&>().c_str());
}

std::optional<double> SettingsStore::getDouble (const std::string& key) const
{
    const auto found = values.find (key);
    if (found == values.end() || ! found->is_number())
        return std::nullopt;
    return found->get<double>();
}

void SettingsStore::set (const std::string& key, nlohmann::json value)
{
    values[key] = std::move (value);
    save();
}

void SettingsStore::remove (const std::string& key)
{
    if (values.erase (key) > 0)
        save();
}

void SettingsStore::save() const
{
    if (! settingsFile.getParentDirectory().createDirectory())
        throw std::runtime_error ("Cannot create " + settingsFile.getParentDirectory().getFullPathName().toStdString());

    juce::TemporaryFile temporary (settingsFile);
    const auto text = values.dump (2) + "\n";
    if (! temporary.getFile().replaceWithData (text.data(), text.size())
        || ! temporary.overwriteTargetFileWithTemporary())
        throw std::runtime_error ("Cannot write " + settingsFile.getFullPathName().toStdString());
}
} // namespace gc::persist

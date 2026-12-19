#pragma once

#include "gc/support/Date.h"
#include "gc/support/Uuid.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace gc::persist
{
/** A document the Swift decoder would reject. The message names the key path. */
struct DecodeError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

/** Strict scalar readers with the same acceptance rules as Swift's JSONDecoder:
    numbers only for numbers (integral values such as 1.0 are accepted for ints),
    true/false only for Bool, strings only for strings, no null.
    Each throws DecodeError mentioning `path`. */
double readDouble (const nlohmann::json& value, std::string_view path);
float readFloat (const nlohmann::json& value, std::string_view path);
int readInt (const nlohmann::json& value, std::string_view path);
std::uint32_t readUInt32 (const nlohmann::json& value, std::string_view path);
bool readBool (const nlohmann::json& value, std::string_view path);
std::string readString (const nlohmann::json& value, std::string_view path);
Date readDate (const nlohmann::json& value, std::string_view path);
/** Either case, exact 8-4-4-4-12 form. */
Uuid readUuid (const nlohmann::json& value, std::string_view path);

/** A keyed container: `required` keys must be present and not null; `optional`
    keys may be absent or null (Swift `decodeIfPresent`). Unknown keys are ignored. */
class Fields
{
public:
    /** @throws DecodeError when `object` is not a JSON object. */
    Fields (const nlohmann::json& object, std::string path);

    const std::string& path() const { return objectPath; }
    std::string pathOf (std::string_view key) const;

    /** nullptr when the key is absent or null. */
    const nlohmann::json* find (std::string_view key) const;
    /** @throws DecodeError when the key is absent or null. */
    const nlohmann::json& require (std::string_view key) const;

    template <typename Reader>
    auto required (std::string_view key, Reader&& reader) const
    {
        return reader (require (key), pathOf (key));
    }

    template <typename Reader>
    auto optional (std::string_view key, Reader&& reader) const
        -> std::optional<decltype (reader (std::declval<const nlohmann::json&>(), std::string()))>
    {
        if (const auto* value = find (key))
            return reader (*value, pathOf (key));
        return std::nullopt;
    }

private:
    const nlohmann::json& object;
    std::string objectPath;
};
} // namespace gc::persist

#include "gc/persist/JsonFields.h"

#include <cmath>
#include <limits>

namespace gc::persist
{
namespace
{
    [[noreturn]] void fail (std::string_view path, std::string_view problem)
    {
        throw DecodeError (std::string (path.empty() ? "<document>" : path) + ": " + std::string (problem));
    }

    /** An integral JSON number in [minimum, maximum]; integral floats (1.0) are accepted like Swift. */
    long long readIntegral (const nlohmann::json& value, std::string_view path, long long minimum, long long maximum)
    {
        long long result = 0;
        if (value.is_number_integer() && ! value.is_number_unsigned())
            result = value.get<std::int64_t>();
        else if (value.is_number_unsigned())
        {
            const auto unsignedValue = value.get<std::uint64_t>();
            if (unsignedValue > static_cast<std::uint64_t> (maximum))
                fail (path, "number out of range");
            result = static_cast<long long> (unsignedValue);
        }
        else if (value.is_number_float())
        {
            const auto d = value.get<double>();
            if (! std::isfinite (d) || std::trunc (d) != d || d < static_cast<double> (minimum)
                || d > static_cast<double> (maximum))
                fail (path, "expected an integer");
            result = static_cast<long long> (d);
        }
        else
            fail (path, "expected an integer");

        if (result < minimum || result > maximum)
            fail (path, "number out of range");
        return result;
    }
} // namespace

double readDouble (const nlohmann::json& value, std::string_view path)
{
    if (! value.is_number())
        fail (path, "expected a number");
    const auto d = value.get<double>();
    if (! std::isfinite (d))
        fail (path, "number out of range");
    return d;
}

float readFloat (const nlohmann::json& value, std::string_view path)
{
    const auto d = readDouble (value, path);
    if (std::abs (d) > static_cast<double> (std::numeric_limits<float>::max()))
        fail (path, "number not representable as Float");
    return static_cast<float> (d);
}

int readInt (const nlohmann::json& value, std::string_view path)
{
    return static_cast<int> (readIntegral (value, path, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}

std::uint32_t readUInt32 (const nlohmann::json& value, std::string_view path)
{
    return static_cast<std::uint32_t> (readIntegral (value, path, 0, std::numeric_limits<std::uint32_t>::max()));
}

bool readBool (const nlohmann::json& value, std::string_view path)
{
    if (! value.is_boolean())
        fail (path, "expected a Bool");
    return value.get<bool>();
}

std::string readString (const nlohmann::json& value, std::string_view path)
{
    if (! value.is_string())
        fail (path, "expected a string");
    return value.get<std::string>();
}

Date readDate (const nlohmann::json& value, std::string_view path) { return Date { readDouble (value, path) }; }

Uuid readUuid (const nlohmann::json& value, std::string_view path)
{
    const auto parsed = Uuid::parse (readString (value, path));
    if (! parsed)
        fail (path, "invalid UUID string");
    return *parsed;
}

Fields::Fields (const nlohmann::json& value, std::string path) : object (value), objectPath (std::move (path))
{
    if (! object.is_object())
        fail (objectPath, "expected an object");
}

std::string Fields::pathOf (std::string_view key) const
{
    return objectPath.empty() ? std::string (key) : objectPath + "." + std::string (key);
}

const nlohmann::json* Fields::find (std::string_view key) const
{
    const auto found = object.find (std::string (key));
    if (found == object.end() || found->is_null())
        return nullptr;
    return &*found;
}

const nlohmann::json& Fields::require (std::string_view key) const
{
    const auto* value = find (key);
    if (value == nullptr)
        fail (pathOf (key), "required key missing or null");
    return *value;
}
} // namespace gc::persist

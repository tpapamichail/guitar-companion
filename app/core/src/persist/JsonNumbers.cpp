#include "gc/persist/JsonNumbers.h"

#include <charconv>
#include <cmath>
#include <string>
#include <system_error>

namespace gc::persist
{
double floatAsShortestDouble (float value)
{
    if (! std::isfinite (value))
        throw EncodeError ("Cannot write a non-finite number to a document");
    char text[32] = {};
    // Scientific notation always carries just the shortest round-trip digits
    // (fixed notation would print every integer digit, e.g. 123456792).
    const auto result = std::to_chars (text, text + sizeof (text), value, std::chars_format::scientific);
    if (result.ec != std::errc())
        throw EncodeError ("Cannot format a number");
    // nlohmann's parser is locale-independent and exact (strtod-grade).
    return nlohmann::json::parse (std::string (text, result.ptr)).get<double>();
}

nlohmann::json jsonNumber (double value)
{
    if (! std::isfinite (value))
        throw EncodeError ("Cannot write a non-finite number to a document");
    return value;
}

nlohmann::json jsonNumber (float value) { return floatAsShortestDouble (value); }

nlohmann::json jsonDate (Date date) { return jsonNumber (date.sinceReferenceDate); }
} // namespace gc::persist

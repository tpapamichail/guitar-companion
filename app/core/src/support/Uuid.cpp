#include "gc/support/Uuid.h"

#include <random>

namespace gc
{
namespace
{
    constexpr std::size_t textLength = 36;

    bool isDashPosition (std::size_t i) { return i == 8 || i == 13 || i == 18 || i == 23; }

    int hexValue (char c)
    {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    }

    std::string format (const Uuid::Bytes& bytes, const char* digits)
    {
        std::string text;
        text.reserve (textLength);
        for (std::size_t i = 0; i < bytes.size(); ++i)
        {
            if (i == 4 || i == 6 || i == 8 || i == 10)
                text.push_back ('-');
            text.push_back (digits[bytes[i] >> 4]);
            text.push_back (digits[bytes[i] & 0x0f]);
        }
        return text;
    }
} // namespace

Uuid Uuid::random()
{
    thread_local std::mt19937_64 generator = []
    {
        std::random_device device;
        std::seed_seq seed { device(), device(), device(), device(), device(), device(), device(), device() };
        return std::mt19937_64 (seed);
    }();

    Bytes bytes {};
    for (std::size_t i = 0; i < bytes.size(); i += 8)
    {
        auto value = generator();
        for (std::size_t j = 0; j < 8; ++j, value >>= 8)
            bytes[i + j] = static_cast<std::uint8_t> (value & 0xff);
    }
    bytes[6] = static_cast<std::uint8_t> ((bytes[6] & 0x0f) | 0x40); // version 4
    bytes[8] = static_cast<std::uint8_t> ((bytes[8] & 0x3f) | 0x80); // RFC 4122 variant
    return Uuid (bytes);
}

std::optional<Uuid> Uuid::parse (std::string_view text)
{
    if (text.size() != textLength)
        return std::nullopt;

    Bytes bytes {};
    std::size_t nibble = 0;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (isDashPosition (i))
        {
            if (text[i] != '-')
                return std::nullopt;
            continue;
        }
        const auto value = hexValue (text[i]);
        if (value < 0)
            return std::nullopt;
        auto& byte = bytes[nibble / 2];
        byte = static_cast<std::uint8_t> (nibble % 2 == 0 ? value << 4 : byte | value);
        ++nibble;
    }
    return Uuid (bytes);
}

std::string Uuid::upperString() const { return format (data, "0123456789ABCDEF"); }
std::string Uuid::lowerString() const { return format (data, "0123456789abcdef"); }

bool Uuid::isNil() const
{
    for (auto byte : data)
        if (byte != 0)
            return false;
    return true;
}
} // namespace gc

std::size_t std::hash<gc::Uuid>::operator() (const gc::Uuid& id) const noexcept
{
    std::size_t hash = 1469598103934665603ull;
    for (auto byte : id.bytes())
        hash = (hash ^ byte) * 1099511628211ull;
    return hash;
}

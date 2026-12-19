#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace gc
{
/** A 128-bit identifier, formatted like Foundation's UUID.

    The library writes upper-case strings (`uuidString`); worker request ids are
    lower-case. `parse` accepts either case but only the exact 8-4-4-4-12 form,
    like `UUID(uuidString:)`.
*/
class Uuid
{
public:
    using Bytes = std::array<std::uint8_t, 16>;

    /** The nil UUID (all zero). */
    Uuid() = default;
    explicit Uuid (const Bytes& bytes) : data (bytes) {}

    /** A random version-4 UUID. */
    static Uuid random();
    static std::optional<Uuid> parse (std::string_view text);

    std::string upperString() const;
    std::string lowerString() const;

    bool isNil() const;
    const Bytes& bytes() const { return data; }

    friend auto operator<=> (const Uuid&, const Uuid&) = default;

private:
    Bytes data {};
};
} // namespace gc

namespace std
{
template <>
struct hash<gc::Uuid>
{
    std::size_t operator() (const gc::Uuid& id) const noexcept;
};
} // namespace std

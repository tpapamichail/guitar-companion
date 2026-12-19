#pragma once

#include <stdexcept>

namespace gc::studio
{
/** Swift `TakeError`; what() is its errorDescription. */
class TakeError : public std::runtime_error
{
public:
    enum class Kind
    {
        empty,
        outsideSong,
        conversionFailed
    };

    explicit TakeError (Kind kind);

    Kind kind() const noexcept { return errorKind; }

private:
    Kind errorKind;
};
} // namespace gc::studio

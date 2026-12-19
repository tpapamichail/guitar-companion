#include "gc/studio/TakeError.h"

namespace gc::studio
{
namespace
{
    const char* describe (TakeError::Kind kind)
    {
        switch (kind)
        {
            case TakeError::Kind::empty:
                return "Nothing was recorded.";
            case TakeError::Kind::outsideSong:
                return "The recording does not overlap the song.";
            case TakeError::Kind::conversionFailed:
                return "The recording could not be converted.";
        }
        return "";
    }
} // namespace

TakeError::TakeError (Kind kind) : std::runtime_error (describe (kind)), errorKind (kind) {}
} // namespace gc::studio

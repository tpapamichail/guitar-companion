#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace gc::worker
{
/** Accumulates stdout chunks and yields complete, non-empty lines (without the
    newline). A trailing carriage return is dropped too, because Python writes
    `\r\n` in text mode on Windows. */
class LineBuffer
{
public:
    std::vector<std::string> append (std::string_view chunk);

private:
    std::string pending;
};
} // namespace gc::worker

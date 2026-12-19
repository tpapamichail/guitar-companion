#include "gc/worker/LineBuffer.h"

namespace gc::worker
{
std::vector<std::string> LineBuffer::append (std::string_view chunk)
{
    pending.append (chunk);
    std::vector<std::string> lines;
    std::size_t start = 0;
    for (auto newline = pending.find ('\n', start); newline != std::string::npos; newline = pending.find ('\n', start))
    {
        auto end = newline;
        if (end > start && pending[end - 1] == '\r')
            --end;
        if (end > start)
            lines.emplace_back (pending, start, end - start);
        start = newline + 1;
    }
    pending.erase (0, start);
    return lines;
}
} // namespace gc::worker

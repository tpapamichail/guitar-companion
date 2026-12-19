#include "gc/gui/lyrics/WordFlowLayout.h"

#include <algorithm>

namespace gc::gui
{
WordFlowLayout::Result WordFlowLayout::arrange (const std::vector<juce::Point<float>>& sizes, float width, float spacing)
{
    Result result;
    result.positions.reserve (sizes.size());
    float x = 0, y = 0, rowHeight = 0;
    for (const auto& size : sizes)
    {
        if (x > 0 && x + size.x > width)
        {
            x = 0;
            y += rowHeight + spacing;
            rowHeight = 0;
        }
        result.positions.emplace_back (x, y);
        rowHeight = std::max (rowHeight, size.y);
        result.width = std::max (result.width, x + size.x);
        x += size.x + spacing;
    }
    result.height = y + rowHeight;
    return result;
}
} // namespace gc::gui

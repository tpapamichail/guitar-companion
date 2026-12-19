#include "gc/analysis/Meter.h"

#include <numeric>

namespace gc
{
const std::array<Meter, 15> allMeters { Meter::twoFour,  Meter::threeFour, Meter::fourFour, Meter::five32,
                                        Meter::five23,   Meter::sixEight,  Meter::seven322, Meter::seven223,
                                        Meter::seven232, Meter::nine2223,  Meter::nine2232, Meter::nine2322,
                                        Meter::nine3222, Meter::nine333,   Meter::twelveEight };

std::string_view toString (Meter meter)
{
    switch (meter)
    {
        case Meter::twoFour: return "twoFour";
        case Meter::threeFour: return "threeFour";
        case Meter::fourFour: return "fourFour";
        case Meter::five32: return "five32";
        case Meter::five23: return "five23";
        case Meter::sixEight: return "sixEight";
        case Meter::seven322: return "seven322";
        case Meter::seven223: return "seven223";
        case Meter::seven232: return "seven232";
        case Meter::nine2223: return "nine2223";
        case Meter::nine2232: return "nine2232";
        case Meter::nine2322: return "nine2322";
        case Meter::nine3222: return "nine3222";
        case Meter::nine333: return "nine333";
        case Meter::twelveEight: return "twelveEight";
    }
    return "";
}

std::optional<Meter> parseMeter (std::string_view text)
{
    for (auto meter : allMeters)
        if (toString (meter) == text)
            return meter;
    return std::nullopt;
}

std::vector<int> meterGroups (Meter meter)
{
    switch (meter)
    {
        case Meter::twoFour: return { 2 };
        case Meter::threeFour: return { 3 };
        case Meter::fourFour: return { 4 };
        case Meter::five32: return { 3, 2 };
        case Meter::five23: return { 2, 3 };
        case Meter::sixEight: return { 3, 3 };
        case Meter::seven322: return { 3, 2, 2 };
        case Meter::seven223: return { 2, 2, 3 };
        case Meter::seven232: return { 2, 3, 2 };
        case Meter::nine2223: return { 2, 2, 2, 3 };
        case Meter::nine2232: return { 2, 2, 3, 2 };
        case Meter::nine2322: return { 2, 3, 2, 2 };
        case Meter::nine3222: return { 3, 2, 2, 2 };
        case Meter::nine333: return { 3, 3, 3 };
        case Meter::twelveEight: return { 3, 3, 3, 3 };
    }
    return { 4 };
}

int meterDenominator (Meter meter)
{
    switch (meter)
    {
        case Meter::twoFour:
        case Meter::threeFour:
        case Meter::fourFour:
        case Meter::five32:
        case Meter::five23: return 4;
        case Meter::sixEight:
        case Meter::seven322:
        case Meter::seven223:
        case Meter::seven232:
        case Meter::nine2223:
        case Meter::nine2232:
        case Meter::nine2322:
        case Meter::nine3222:
        case Meter::nine333:
        case Meter::twelveEight: return 8;
    }
    return 8;
}

int meterUnits (Meter meter)
{
    const auto groups = meterGroups (meter);
    return std::accumulate (groups.begin(), groups.end(), 0);
}

std::set<int> meterGroupStarts (Meter meter)
{
    const auto groups = meterGroups (meter);
    std::set<int> starts;
    int index = 0;
    for (std::size_t i = 0; i + 1 < groups.size(); ++i)
    {
        index += groups[i];
        starts.insert (index);
    }
    return starts;
}

std::string meterLabel (Meter meter)
{
    const auto groups = meterGroups (meter);
    auto label = std::to_string (meterUnits (meter)) + "/" + std::to_string (meterDenominator (meter));
    if (groups.size() <= 1)
        return label;
    label += " · ";
    for (std::size_t i = 0; i < groups.size(); ++i)
        label += (i == 0 ? "" : "+") + std::to_string (groups[i]);
    return label;
}
} // namespace gc

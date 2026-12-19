// Meter raw values, labels and groups (the data half of Meter.swift).
#include <catch2/catch_test_macros.hpp>

#include "gc/analysis/Meter.h"

TEST_CASE ("Meter raw values round-trip in declaration order", "[analysis][meter]")
{
    const std::vector<std::string> raw { "twoFour",  "threeFour", "fourFour", "five32",   "five23",
                                         "sixEight", "seven322",  "seven223", "seven232", "nine2223",
                                         "nine2232", "nine2322",  "nine3222", "nine333",  "twelveEight" };
    REQUIRE (gc::allMeters.size() == raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        CHECK (gc::toString (gc::allMeters[i]) == raw[i]);
        CHECK (gc::parseMeter (raw[i]) == gc::allMeters[i]);
    }
    CHECK_FALSE (gc::parseMeter ("fiveFour").has_value());
}

TEST_CASE ("Meter labels, units and group starts", "[analysis][meter]")
{
    CHECK (gc::meterLabel (gc::Meter::fourFour) == "4/4");
    CHECK (gc::meterLabel (gc::Meter::sixEight) == "6/8 · 3+3");
    CHECK (gc::meterLabel (gc::Meter::five23) == "5/4 · 2+3");
    CHECK (gc::meterLabel (gc::Meter::nine2232) == "9/8 · 2+2+3+2");
    CHECK (gc::meterUnits (gc::Meter::twelveEight) == 12);
    CHECK (gc::meterDenominator (gc::Meter::five32) == 4);
    CHECK (gc::meterDenominator (gc::Meter::seven322) == 8);
    CHECK (gc::meterGroups (gc::Meter::seven232) == std::vector<int> { 2, 3, 2 });
    CHECK (gc::meterGroupStarts (gc::Meter::seven232) == std::set<int> { 2, 5 });
    CHECK (gc::meterGroupStarts (gc::Meter::threeFour).empty());
}

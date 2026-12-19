#include <catch2/catch_test_macros.hpp>

#include "gc/support/Date.h"

TEST_CASE ("Date converts between the 2001 reference date and the Unix epoch", "[support][date]")
{
    CHECK (gc::Date::fromUnix (978307200.0).sinceReferenceDate == 0.0);
    CHECK (gc::Date { 5.0 }.unixSeconds() == 978307205.0);
    CHECK (gc::Date::fromUnix (1000.0).sinceReferenceDate == 1000.0 - 978307200.0);
}

TEST_CASE ("Date arithmetic and ordering", "[support][date]")
{
    const gc::Date a { 100.0 };
    CHECK (a.adding (60.0) == gc::Date { 160.0 });
    CHECK (a.adding (60.0).secondsSince (a) == 60.0);
    CHECK (a < a.adding (0.5));
    CHECK (gc::Date::now() > gc::Date::fromUnix (1.7e9));
}

#include <catch2/catch_test_macros.hpp>

#include "gc/support/Uuid.h"

#include <set>

TEST_CASE ("Uuid formats upper- and lower-case 8-4-4-4-12 strings", "[support][uuid]")
{
    const auto id = gc::Uuid::parse ("6f1c2d3e-0000-4000-8000-00000000abcd");
    REQUIRE (id.has_value());
    CHECK (id->upperString() == "6F1C2D3E-0000-4000-8000-00000000ABCD");
    CHECK (id->lowerString() == "6f1c2d3e-0000-4000-8000-00000000abcd");
}

TEST_CASE ("Uuid parses either case to the same value", "[support][uuid]")
{
    CHECK (gc::Uuid::parse ("AAAAAAAA-BBBB-4CCC-8DDD-EEEEEEEEEEEE")
           == gc::Uuid::parse ("aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee"));
}

TEST_CASE ("Uuid rejects everything Swift's UUID(uuidString:) rejects", "[support][uuid]")
{
    for (const auto* text : { "", "AAAAAAAA-BBBB-4CCC-8DDD-EEEEEEEEEEE", "{AAAAAAAA-BBBB-4CCC-8DDD-EEEEEEEEEEEE}",
                              "AAAAAAAABBBB4CCC8DDDEEEEEEEEEEEE", "AAAAAAAA-BBBB-4CCC-8DDD-EEEEEEEEEEEEE",
                              "AAAAAAAA_BBBB-4CCC-8DDD-EEEEEEEEEEEE", "GAAAAAAA-BBBB-4CCC-8DDD-EEEEEEEEEEEE",
                              " AAAAAAA-BBBB-4CCC-8DDD-EEEEEEEEEEEE" })
    {
        INFO (text);
        CHECK_FALSE (gc::Uuid::parse (text).has_value());
    }
}

TEST_CASE ("Uuid::random gives distinct version-4 ids", "[support][uuid]")
{
    std::set<gc::Uuid> ids;
    for (int i = 0; i < 1000; ++i)
    {
        const auto id = gc::Uuid::random();
        CHECK (id.upperString()[14] == '4');
        CHECK (std::string ("89AB").find (id.upperString()[19]) != std::string::npos);
        ids.insert (id);
    }
    CHECK (ids.size() == 1000);
    CHECK_FALSE (gc::Uuid::random().isNil());
    CHECK (gc::Uuid().isNil());
}

TEST_CASE ("Uuid round-trips through its string", "[support][uuid]")
{
    const auto id = gc::Uuid::random();
    CHECK (gc::Uuid::parse (id.upperString()) == id);
    CHECK (gc::Uuid::parse (id.lowerString()) == id);
}

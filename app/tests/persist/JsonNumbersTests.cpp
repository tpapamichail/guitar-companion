#include <catch2/catch_test_macros.hpp>

#include "gc/persist/JsonFields.h"
#include "gc/persist/JsonNumbers.h"

#include <cmath>
#include <limits>

using namespace gc::persist;
using nlohmann::json;

TEST_CASE ("JsonNumbers: floats are written as their shortest decimal", "[persist][numbers]")
{
    CHECK (jsonNumber (0.7f).dump() == "0.7");
    CHECK (jsonNumber (0.1f).dump() == "0.1");
    CHECK (jsonNumber (-0.25f).dump() == "-0.25");
    CHECK (jsonNumber (1.0f).dump() == "1.0");
    CHECK (jsonNumber (1e-7f).dump() == "1e-07");
    CHECK (jsonNumber (123456789.0f).dump() == "123456790.0"); // Swift: 1.2345679e+08
    CHECK (static_cast<float> (floatAsShortestDouble (0.7f)) == 0.7f);
    CHECK (floatAsShortestDouble (0.7f) == 0.7);
    CHECK (static_cast<float> (floatAsShortestDouble (std::numeric_limits<float>::denorm_min()))
           == std::numeric_limits<float>::denorm_min());
}

TEST_CASE ("JsonNumbers: non-finite numbers are refused", "[persist][numbers]")
{
    CHECK_THROWS_AS (jsonNumber (std::numeric_limits<float>::quiet_NaN()), EncodeError);
    CHECK_THROWS_AS (jsonNumber (std::numeric_limits<float>::infinity()), EncodeError);
    CHECK_THROWS_AS (jsonNumber (-std::numeric_limits<double>::infinity()), EncodeError);
    CHECK_THROWS_AS (jsonDate (gc::Date { std::nan ("") }), EncodeError);
    CHECK (jsonDate (gc::Date { 700000000.25 }).dump() == "700000000.25");
}

TEST_CASE ("JsonFields: ints accept integral numbers only, like Swift", "[persist][fields]")
{
    CHECK (readInt (json::parse ("1"), "x") == 1);
    CHECK (readInt (json::parse ("1.0"), "x") == 1);
    CHECK (readInt (json::parse ("1e0"), "x") == 1);
    CHECK (readInt (json::parse ("-0"), "x") == 0);
    CHECK (readInt (json::parse ("-7"), "x") == -7);
    CHECK_THROWS_AS (readInt (json::parse ("1.5"), "x"), DecodeError);
    CHECK_THROWS_AS (readInt (json::parse ("true"), "x"), DecodeError);
    CHECK_THROWS_AS (readInt (json::parse ("\"1\""), "x"), DecodeError);
    CHECK_THROWS_AS (readInt (json::parse ("null"), "x"), DecodeError);
    CHECK_THROWS_AS (readInt (json::parse ("9223372036854775808"), "x"), DecodeError);
}

TEST_CASE ("JsonFields: UInt32 range", "[persist][fields]")
{
    CHECK (readUInt32 (json::parse ("4294967295"), "x") == 4294967295u);
    CHECK_THROWS_AS (readUInt32 (json::parse ("4294967296"), "x"), DecodeError);
    CHECK_THROWS_AS (readUInt32 (json::parse ("-1"), "x"), DecodeError);
}

TEST_CASE ("JsonFields: floats, doubles, bools, strings and dates", "[persist][fields]")
{
    CHECK (readFloat (json::parse ("0.699999988079071"), "x") == 0.7f);
    CHECK (readFloat (json::parse ("2"), "x") == 2.0f);
    CHECK_THROWS_AS (readFloat (json::parse ("1e300"), "x"), DecodeError);
    CHECK_THROWS_AS (readFloat (json::parse ("\"1\""), "x"), DecodeError);
    CHECK (readDouble (json::parse ("44100"), "x") == 44100.0);
    CHECK (readDouble (json::parse ("-1.5e2"), "x") == -150.0);
    CHECK_THROWS_AS (readDouble (json::parse ("false"), "x"), DecodeError);
    CHECK (readBool (json::parse ("true"), "x"));
    CHECK_THROWS_AS (readBool (json::parse ("1"), "x"), DecodeError);
    CHECK (readString (json::parse ("\"a\\/b\""), "x") == "a/b");
    CHECK_THROWS_AS (readString (json::parse ("1"), "x"), DecodeError);
    CHECK (readDate (json::parse ("700000000.25"), "x") == gc::Date { 700000000.25 });
    CHECK_THROWS_AS (readDate (json::parse ("\"2001\""), "x"), DecodeError);
    CHECK (readUuid (json::parse ("\"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee\""), "x").upperString()
           == "AAAAAAAA-BBBB-4CCC-8DDD-EEEEEEEEEEEE");
    CHECK_THROWS_AS (readUuid (json::parse ("\"AAAAAAAABBBB4CCC8DDDEEEEEEEEEEEE\""), "x"), DecodeError);
}

TEST_CASE ("JsonFields: required, optional and null keys", "[persist][fields]")
{
    const auto object = json::parse (R"({"a":1,"n":null,"s":"x"})");
    const Fields fields (object, "root");
    CHECK (fields.required ("a", readInt) == 1);
    CHECK (fields.optional ("a", readInt) == 1);
    CHECK_FALSE (fields.optional ("n", readInt).has_value());
    CHECK_FALSE (fields.optional ("missing", readInt).has_value());
    CHECK_THROWS_AS (fields.required ("n", readInt), DecodeError);
    CHECK_THROWS_AS (fields.required ("missing", readInt), DecodeError);
    CHECK_THROWS_AS (fields.optional ("s", readInt), DecodeError);
    CHECK_THROWS_AS (Fields (json::parse ("[1]"), "root"), DecodeError);
    try
    {
        fields.required ("missing", readInt);
    }
    catch (const DecodeError& error)
    {
        CHECK (std::string (error.what()).find ("root.missing") != std::string::npos);
    }
}

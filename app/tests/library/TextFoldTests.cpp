// gc::text: the utf8proc stand-ins for Foundation's folding and ordering.
#include <catch2/catch_test_macros.hpp>

#include "gc/support/TextFold.h"

using namespace gc::text;

TEST_CASE ("TextFold: folding ignores case and diacritics", "[library][textfold]")
{
    CHECK (fold ("Άσπρη Μέρα") == fold ("ασπρη μερα"));
    CHECK (fold ("Crème BRÛLÉE") == "creme brulee");
    CHECK (fold ("ΟΔΟΣ") == fold ("οδος"));
    CHECK (equalsFolded ("Ελληνική", "ελληνικη"));
    CHECK_FALSE (equalsFolded ("abc", "abd"));
}

TEST_CASE ("TextFold: contains ignores case and diacritics; empty needle never matches", "[library][textfold]")
{
    CHECK (containsFolded ("Wish You Were Here", "you WERE"));
    CHECK (containsFolded ("Άσπρη Μέρα", "μερα"));
    CHECK_FALSE (containsFolded ("Blues", "jazz"));
    CHECK_FALSE (containsFolded ("Blues", ""));
}

TEST_CASE ("TextFold: natural compare", "[library][textfold]")
{
    CHECK (naturalCompare ("Track 2", "Track 10") < 0);
    CHECK (naturalCompare ("track 10", "Track 9") > 0);
    CHECK (naturalCompare ("apple", "Banana") < 0);
    CHECK (naturalCompare ("Zeta", "Άλφα") < 0); // Latin before Greek
    CHECK (naturalCompare ("same", "same") == 0);
    CHECK (naturalCompare ("a", "A") != 0); // total order: ties broken by the exact text
    CHECK (naturalCompare ("a01", "a1") != 0);
}

TEST_CASE ("TextFold: trimming removes Unicode white space and newlines", "[library][textfold]")
{
    CHECK (trimWhitespace ("  \t\nBand\r\n ") == "Band");
    CHECK (trimWhitespace ("  Μπάντα　") == "Μπάντα");
    CHECK (trimWhitespace ("   ").empty());
    CHECK (trimWhitespace ("a b") == "a b");
}

TEST_CASE ("TextFold: prefix counts user-perceived characters", "[library][textfold]")
{
    CHECK (prefixCharacters ("abcdef", 3) == "abc");
    CHECK (prefixCharacters ("été", 2) == "ét");
    CHECK (prefixCharacters ("🎸🎸🎸", 2) == "🎸🎸");
    CHECK (prefixCharacters ("ab", 5) == "ab");
}

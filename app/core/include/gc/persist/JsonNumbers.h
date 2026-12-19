#pragma once

#include "gc/support/Date.h"

#include <nlohmann/json.hpp>

#include <stdexcept>

namespace gc::persist
{
/** A value cannot be written as a document the Swift app reads (e.g. NaN). */
struct EncodeError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

/** The shortest decimal that round-trips the float (what Swift's encoder writes
    for `Float`, e.g. 0.7), as the double with that decimal text. Writing this
    double keeps documents clean ("0.7", not "0.699999988079071").
    @throws EncodeError for NaN or infinity (Swift's encoder throws too). */
double floatAsShortestDouble (float value);

/** JSON numbers for the persisted value types; all throw EncodeError when not finite. */
nlohmann::json jsonNumber (double value);
nlohmann::json jsonNumber (float value);
/** Dates are seconds since 2001-01-01 (Swift's default `JSONEncoder` date strategy). */
nlohmann::json jsonDate (Date date);
} // namespace gc::persist

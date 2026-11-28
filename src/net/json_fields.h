#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace net {

// Minimal readers for single fields of the small, flat JSON responses the LOCATION panel's
// lookups get back (see net/geolocation.h and net/time_zone_lookup.h). Like ParseMostRecentKp,
// these are not a general JSON parser: each finds the first "key": in the text, wherever it is
// nested, so they only suit responses whose keys are known not to repeat.

// A number field's value, or nullopt if the key is missing or its value is not a number.
std::optional<double> NumberField(std::string_view json, std::string_view key);

// A string field's value, with the common escapes undone, or nullopt if the key is missing or
// its value is not a string. A \u escape (a character outside plain ASCII) becomes '?': the
// terminal font has no glyphs beyond ASCII to show it with anyway.
std::optional<std::string> StringField(std::string_view json, std::string_view key);

// Whether a field is present with the value true.
bool TrueField(std::string_view json, std::string_view key);

} // namespace net

#pragma once

#include "core/geodetic.h"

#include <chrono>
#include <ctime>
#include <optional>
#include <string>

namespace app {

// The time zone every time in the app is shown in -- log timestamps, pass times, the star map's
// sky time, and the rest (see app::FormatTime and app::FormatClock). One of:
//   "UTC"   -- the default;
//   "LOCAL" -- whatever zone this computer is set to;
//   an IANA time zone name, such as "America/New_York" or "Asia/Tokyo", looked up in the system's
//   own time zone database, so daylight saving time is handled as it is everywhere else.
// Only the display changes: every calculation keeps working in UTC throughout.
inline constexpr const char* kUtcTimeZone = "UTC";
inline constexpr const char* kLocalTimeZone = "LOCAL";

// Whether `name` is a zone SetDisplayTimeZone would accept: "UTC", "LOCAL", or a name found in
// the system's time zone database (under $TZDIR, else /usr/share/zoneinfo).
bool IsKnownTimeZone(const std::string& name);

// Switches the display to `name` and returns true, or leaves it as it was and returns false if
// `name` is not a known zone (see IsKnownTimeZone). The app starts out in UTC. This works through
// the C library's own TZ setting, so it is process-wide and not thread-safe; call it only from
// the thread that draws the UI.
bool SetDisplayTimeZone(const std::string& name);

// The zone currently in use, as it was given to SetDisplayTimeZone ("UTC" until then).
const std::string& DisplayTimeZone();

// `time` broken down into calendar fields in the display zone.
std::tm ToDisplayTime(std::chrono::system_clock::time_point time);

// The computer's own zone as an IANA name, such as "America/New_York" -- what "LOCAL" means --
// from the TZ environment variable as the app found it, else the zone /etc/localtime links to,
// else /etc/timezone. Empty if none of those name one.
std::string SystemTimeZoneName();

// Where a zone's clocks are set from, as the time zone database records it in zone1970.tab:
// its principal city, such as New York for "America/New_York" or Kolkata for "Asia/Kolkata", at
// sea level. "LOCAL" stands for SystemTimeZoneName(). Nullopt for "UTC", the "Etc/GMT" zones and
// any other zone tied to no one place, or if the table cannot be read.
std::optional<core::Geodetic> TimeZoneLocation(const std::string& name);

// Finds `zone` in the text of a zone1970.tab or zone.tab file -- tab-separated lines of country
// codes, coordinates in ISO 6709 form (+DDMM+DDDMM or +DDMMSS+DDDMMSS) and the zone name, with
// '#' comments -- and returns its coordinates at sea level, or nullopt if it is not listed or
// its coordinates cannot be read.
std::optional<core::Geodetic> ParseZoneTabLocation(const std::string& tabText,
                                                   const std::string& zone);

// A zone's city as a display name: the last part of its IANA name, upper-cased with underscores
// as spaces -- "America/Argentina/Buenos_Aires" gives "BUENOS AIRES".
std::string TimeZonePlaceName(const std::string& zone);

// A rough time zone for a longitude, for when the real one cannot be looked up (no network):
// the nautical zone the longitude falls in, one hour per 15 degrees, as an IANA "Etc/GMT" name --
// whose sign is the reverse of the usual one, so 151 degrees east (UTC+10) is "Etc/GMT-10" -- or
// "UTC" within 7.5 degrees of Greenwich. It ignores borders and daylight saving time, so it can
// be an hour or more off on land, but it is never wildly wrong.
std::string ApproximateTimeZone(double longitudeDeg);

// The display zone's short name at `time`, such as "UTC", "EDT" or "JST" -- or, for a zone with
// no letters of its own, its UTC offset, such as "+0530". Can change with daylight saving time.
std::string DisplayTimeZoneAbbreviation(std::chrono::system_clock::time_point time);

} // namespace app

#pragma once

#include <optional>
#include <string>

namespace net {

// Asks Open-Meteo (https://open-meteo.com/) which time zone a point on the Earth is in, as raw
// JSON text. Open-Meteo is a weather service, but it answers with the IANA time zone of any
// coordinates it is given (timezone=auto) -- including the Etc/GMT zones out at sea -- with no
// API key, and when no weather variables are requested that is nearly all it sends back. This
// sends the coordinates to that service; nothing else is sent. Returns nullopt on any failure,
// with the reason written to stderr.
std::optional<std::string> FetchTimeZoneAt(double latitudeDeg, double longitudeDeg);

// Reads the IANA time zone name, such as "Australia/Sydney", out of the JSON FetchTimeZoneAt
// returns: {"latitude": ..., "timezone": "Australia/Sydney", ...}. Returns nullopt if the service
// reported an error ({"error": true, "reason": "..."}) or gave no time zone.
std::optional<std::string> ParseTimeZoneResponse(const std::string& json);

// FetchTimeZoneAt + ParseTimeZoneResponse, for running in a net::BackgroundRequest.
std::optional<std::string> LookUpTimeZoneAt(double latitudeDeg, double longitudeDeg);

} // namespace net

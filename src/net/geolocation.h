#pragma once

#include <optional>
#include <string>

namespace net {

// Where this computer appears to be, from its public IP address: roughly the nearest city, not a
// precise position, but plenty for satellite passes and the sky (a pass over a city looks the
// same from anywhere in it).
struct Geolocation {
    double latitudeDeg = 0.0;  // positive north
    double longitudeDeg = 0.0; // positive east
    std::string city;          // empty if the service gave none
    std::string country;       // ditto
    std::string timeZone;      // an IANA name such as "America/New_York"; empty if none given
};

// Asks ipwho.is (https://ipwho.is/) where this computer's public IP address is, as raw JSON text,
// requesting only the fields ParseGeolocation reads. This sends the IP address to that service;
// nothing else is sent. Returns nullopt on any failure, with the reason written to stderr.
std::optional<std::string> FetchGeolocation();

// Reads the JSON FetchGeolocation returns:
//   {"success": true, "country": "...", "city": "...", "latitude": 38.89, "longitude": -77.03,
//    "timezone": {"id": "America/New_York"}}
// Like ParseMostRecentKp, a minimal reader for this one known, flat response shape, not a general
// JSON parser. Returns nullopt if "success" is not true (the service reports its own failures
// that way, with a 200), or if the latitude or longitude is missing or out of range. The city,
// country and time zone are optional.
std::optional<Geolocation> ParseGeolocation(const std::string& json);

// FetchGeolocation + ParseGeolocation, for running in a net::BackgroundRequest.
std::optional<Geolocation> LocateByIp();

} // namespace net

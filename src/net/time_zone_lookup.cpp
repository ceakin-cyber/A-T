#include "net/time_zone_lookup.h"

#include "net/json_fields.h"

#include <cpr/cpr.h>
#include <cstdio>
#include <iostream>

namespace net {

namespace {

constexpr const char* kTimeZoneUrl = "https://api.open-meteo.com/v1/forecast";

std::string Coordinate(double degrees) {
    char text[32];
    std::snprintf(text, sizeof text, "%.4f", degrees);
    return text;
}

} // namespace

std::optional<std::string> FetchTimeZoneAt(double latitudeDeg, double longitudeDeg) {
    const cpr::Response response = cpr::Get(cpr::Url{kTimeZoneUrl},
                                            cpr::Parameters{{"latitude", Coordinate(latitudeDeg)},
                                                            {"longitude", Coordinate(longitudeDeg)},
                                                            {"timezone", "auto"},
                                                            {"forecast_days", "1"}},
                                            cpr::Timeout{5000});

    if (response.error) {
        std::cerr << "Time zone lookup failed: " << response.error.message << '\n';
        return std::nullopt;
    }
    // A bad request (coordinates out of range, say) comes back as a 400 with the reason in the
    // body, which ParseTimeZoneResponse reports; anything else that is not a 200 is reported here.
    if (response.status_code != 200 && response.status_code != 400) {
        std::cerr << "Time zone lookup failed: HTTP " << response.status_code << '\n';
        return std::nullopt;
    }
    return response.text;
}

std::optional<std::string> ParseTimeZoneResponse(const std::string& json) {
    if (TrueField(json, "error")) {
        std::cerr << "Time zone lookup failed: "
                  << StringField(json, "reason").value_or("service reported an error") << '\n';
        return std::nullopt;
    }
    std::optional<std::string> zone = StringField(json, "timezone");
    if (!zone || zone->empty()) {
        std::cerr << "Time zone lookup failed: no time zone in the response\n";
        return std::nullopt;
    }
    return zone;
}

std::optional<std::string> LookUpTimeZoneAt(double latitudeDeg, double longitudeDeg) {
    const std::optional<std::string> json = FetchTimeZoneAt(latitudeDeg, longitudeDeg);
    if (!json) {
        return std::nullopt;
    }
    return ParseTimeZoneResponse(*json);
}

} // namespace net

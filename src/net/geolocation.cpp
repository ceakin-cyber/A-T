#include "net/geolocation.h"

#include "net/json_fields.h"

#include <cpr/cpr.h>
#include <iostream>

namespace net {

namespace {

constexpr const char* kGeolocationUrl = "https://ipwho.is/";
constexpr const char* kGeolocationFields =
    "success,message,city,country,latitude,longitude,timezone.id";

} // namespace

std::optional<std::string> FetchGeolocation() {
    const cpr::Response response =
        cpr::Get(cpr::Url{kGeolocationUrl}, cpr::Parameters{{"fields", kGeolocationFields}},
                 cpr::Timeout{5000});

    if (response.error) {
        std::cerr << "Location lookup failed: " << response.error.message << '\n';
        return std::nullopt;
    }
    if (response.status_code != 200) {
        std::cerr << "Location lookup failed: HTTP " << response.status_code << '\n';
        return std::nullopt;
    }
    return response.text;
}

std::optional<Geolocation> ParseGeolocation(const std::string& json) {
    if (!TrueField(json, "success")) {
        const std::optional<std::string> message = StringField(json, "message");
        std::cerr << "Location lookup failed: " << message.value_or("service reported failure")
                  << '\n';
        return std::nullopt;
    }
    const std::optional<double> latitude = NumberField(json, "latitude");
    const std::optional<double> longitude = NumberField(json, "longitude");
    if (!latitude || !longitude || *latitude < -90.0 || *latitude > 90.0 || *longitude < -180.0 ||
        *longitude > 180.0) {
        std::cerr << "Location lookup failed: no usable latitude and longitude in the response\n";
        return std::nullopt;
    }

    Geolocation location;
    location.latitudeDeg = *latitude;
    location.longitudeDeg = *longitude;
    location.city = StringField(json, "city").value_or("");
    location.country = StringField(json, "country").value_or("");
    // The only "id" in the requested fields is the time zone's own (timezone.id).
    location.timeZone = StringField(json, "id").value_or("");
    return location;
}

std::optional<Geolocation> LocateByIp() {
    const std::optional<std::string> json = FetchGeolocation();
    if (!json) {
        return std::nullopt;
    }
    return ParseGeolocation(*json);
}

} // namespace net

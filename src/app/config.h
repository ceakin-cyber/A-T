#pragma once

#include "app/observer.h"
#include "core/geodetic.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace app {

struct WatchEntry {
    int noradId = 0;
    std::string name; // optional; empty if the line gave no name
};

struct Config {
    core::Geodetic observer = kObserver;
    // Defaults to a handful of well-known satellites, all in low Earth orbit (SDP4, for deep-space
    // orbits, is not implemented), with the ISS first so it is the one selected at startup. Each
    // entry costs one TLE fetch at startup, so the list is kept short. A config file's own watch
    // lines replace it entirely.
    std::vector<WatchEntry> watchlist = {
        {25544, "ISS (ZARYA)"}, {48274, "CSS (TIANHE)"}, {20580, "HST"},
        {33591, "NOAA 19"},     {25994, "TERRA"},
    };
    // The zone times are shown in: "UTC", "LOCAL", or an IANA name such as "America/New_York"
    // (see app::SetDisplayTimeZone). Not checked here; an unknown name is reported, and UTC
    // kept, when the app applies it.
    std::string timeZone = "UTC";
};

// Per-user config directory: $XDG_CONFIG_HOME/a-t, else ~/.config/a-t.
std::filesystem::path DefaultConfigDir();

// Parses the config file format:
//   observer_lat_deg = 51.4779
//   observer_lon_deg = 0.0
//   observer_alt_km = 0.062
//   watch 25544 ISS (ZARYA)
//   time_zone = America/New_York
// Blank lines and lines starting with '#' are ignored. Any field or the whole watchlist may be
// left out, in which case that part of the default Config is kept. A malformed line (not one of
// the forms above, or a number that fails to parse) is skipped, with a reason printed to stderr;
// it does not stop the rest of the file from loading.
Config ParseConfig(const std::string& text);

// Reads the config from `path`, or returns the default Config (with a note to stderr, not an
// error) if the file does not exist or cannot be read.
Config LoadConfig(const std::filesystem::path& path);

// Why a location typed into the app cannot be used, or nullopt if it can: the latitude must be
// within [-90, 90] degrees, the longitude within [-180, 180], and the altitude within
// [kMinObserverAltKm, kMaxObserverAltKm] -- from the shore of the Dead Sea to above Everest.
inline constexpr double kMinObserverAltKm = -0.5;
inline constexpr double kMaxObserverAltKm = 9.0;
std::optional<std::string> LocationError(double latitudeDeg, double longitudeDeg,
                                         double altitudeKm);

// `text` (a config file's contents) with its observer and time zone lines set to `observer` and
// `timeZone`: each existing observer_lat_deg / observer_lon_deg / observer_alt_km / time_zone
// line is rewritten in place, and any that are missing are added at the end. Every other line
// -- watch entries, comments, blank lines, even ones ParseConfig would skip -- is kept as it was,
// so saving a location never loses anything the user wrote.
std::string WithLocation(const std::string& text, const core::Geodetic& observer,
                         const std::string& timeZone);

// Writes `observer` and `timeZone` into the config file at `path` (see WithLocation), creating
// the file, and its directory, if they do not exist yet. Returns false, after printing the reason
// to stderr, if it cannot be written.
bool SaveLocation(const std::filesystem::path& path, const core::Geodetic& observer,
                  const std::string& timeZone);

} // namespace app

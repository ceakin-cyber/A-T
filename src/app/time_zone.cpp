#include "app/time_zone.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string_view>

namespace app {

namespace {

std::string& CurrentName() {
    static std::string name = kUtcTimeZone;
    return name;
}

// The TZ environment variable as it was before this app first changed it, so "LOCAL" can put it
// back: unset (nullopt) means the computer's own zone, as usual.
const std::optional<std::string>& OriginalTz() {
    static const std::optional<std::string> original = [] {
        const char* tz = std::getenv("TZ");
        return tz != nullptr ? std::optional<std::string>(tz) : std::nullopt;
    }();
    return original;
}

std::filesystem::path ZoneInfoDir() {
    const char* dir = std::getenv("TZDIR");
    return dir != nullptr && *dir != '\0' ? std::filesystem::path(dir)
                                          : std::filesystem::path("/usr/share/zoneinfo");
}

std::time_t ToTimeT(std::chrono::system_clock::time_point time) {
    return std::chrono::system_clock::to_time_t(
        std::chrono::time_point_cast<std::chrono::seconds>(time));
}

bool IsUtc() {
    return CurrentName() == kUtcTimeZone;
}

// One ISO 6709 coordinate: a sign, then `degreeDigits` digits of degrees, two of minutes and
// optionally two of seconds -- "+4042" or "+404251" for latitude (2 degree digits),
// "-07400" or "-0740023" for longitude (3). In degrees, or nullopt if it is not in that form.
std::optional<double> ParseIso6709(std::string_view text, std::size_t degreeDigits) {
    if (text.size() != 1 + degreeDigits + 2 && text.size() != 1 + degreeDigits + 4) {
        return std::nullopt;
    }
    if (text[0] != '+' && text[0] != '-') {
        return std::nullopt;
    }
    for (std::size_t i = 1; i < text.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(text[i]))) {
            return std::nullopt;
        }
    }
    const auto number = [&](std::size_t from, std::size_t length) {
        return std::stoi(std::string(text.substr(from, length)));
    };
    double degrees = number(1, degreeDigits) + number(1 + degreeDigits, 2) / 60.0;
    if (text.size() == 1 + degreeDigits + 4) {
        degrees += number(1 + degreeDigits + 2, 2) / 3600.0;
    }
    return text[0] == '-' ? -degrees : degrees;
}

std::string ReadFile(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

} // namespace

bool IsKnownTimeZone(const std::string& name) {
    if (name == kUtcTimeZone || name == kLocalTimeZone) {
        return true;
    }
    // Only plain relative names like "Europe/Paris": nothing that could step outside the zone
    // directory, and nothing starting with ':' or a digit, which TZ would read as something else.
    if (name.empty() || name.front() == '/' || name.front() == ':' ||
        name.find("..") != std::string::npos || (name.front() >= '0' && name.front() <= '9')) {
        return false;
    }
    std::error_code error;
    return std::filesystem::is_regular_file(ZoneInfoDir() / name, error);
}

bool SetDisplayTimeZone(const std::string& name) {
    if (!IsKnownTimeZone(name)) {
        return false;
    }
    OriginalTz(); // captured before the first change below
    if (name == kLocalTimeZone) {
        if (OriginalTz()) {
            setenv("TZ", OriginalTz()->c_str(), 1);
        } else {
            unsetenv("TZ");
        }
    } else if (name != kUtcTimeZone) {
        setenv("TZ", name.c_str(), 1);
    }
    tzset();
    CurrentName() = name;
    return true;
}

const std::string& DisplayTimeZone() {
    return CurrentName();
}

std::tm ToDisplayTime(std::chrono::system_clock::time_point time) {
    const std::time_t seconds = ToTimeT(time);
    std::tm parts{};
    if (IsUtc()) {
        gmtime_r(&seconds, &parts);
    } else {
        localtime_r(&seconds, &parts);
    }
    return parts;
}

std::string SystemTimeZoneName() {
    if (const std::optional<std::string>& tz = OriginalTz(); tz && !tz->empty()) {
        // TZ may start with ':' to mean "a file name follows".
        return tz->front() == ':' ? tz->substr(1) : *tz;
    }
    std::error_code error;
    const std::filesystem::path target = std::filesystem::canonical("/etc/localtime", error);
    if (!error) {
        const std::string path = target.string();
        const std::string marker = "zoneinfo/";
        if (const std::size_t at = path.find(marker); at != std::string::npos) {
            return path.substr(at + marker.size());
        }
    }
    std::string name = ReadFile("/etc/timezone");
    while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back()))) {
        name.pop_back();
    }
    return name;
}

std::optional<core::Geodetic> ParseZoneTabLocation(const std::string& tabText,
                                                   const std::string& zone) {
    std::istringstream stream(tabText);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.empty() || line.front() == '#') {
            continue;
        }
        // country codes \t coordinates \t zone [\t comments]
        const std::size_t tab1 = line.find('\t');
        const std::size_t tab2 = tab1 == std::string::npos ? tab1 : line.find('\t', tab1 + 1);
        if (tab2 == std::string::npos) {
            continue;
        }
        const std::size_t tab3 = line.find('\t', tab2 + 1);
        const std::string name =
            line.substr(tab2 + 1, tab3 == std::string::npos ? std::string::npos : tab3 - tab2 - 1);
        if (name != zone) {
            continue;
        }
        const std::string_view coordinates(line.data() + tab1 + 1, tab2 - tab1 - 1);
        // The longitude starts at the second sign.
        const std::size_t split = coordinates.find_first_of("+-", 1);
        if (split == std::string_view::npos) {
            return std::nullopt;
        }
        const std::optional<double> lat = ParseIso6709(coordinates.substr(0, split), 2);
        const std::optional<double> lon = ParseIso6709(coordinates.substr(split), 3);
        if (!lat || !lon) {
            return std::nullopt;
        }
        return core::GeodeticFromDegrees(*lat, *lon, 0.0);
    }
    return std::nullopt;
}

std::optional<core::Geodetic> TimeZoneLocation(const std::string& name) {
    const std::string zone = name == kLocalTimeZone ? SystemTimeZoneName() : name;
    if (zone.empty() || zone == kUtcTimeZone) {
        return std::nullopt;
    }
    // zone1970.tab lists every zone in use today; zone.tab, the older table, a few more names.
    for (const char* table : {"zone1970.tab", "zone.tab"}) {
        if (auto location = ParseZoneTabLocation(ReadFile(ZoneInfoDir() / table), zone)) {
            return location;
        }
    }
    return std::nullopt;
}

std::string TimeZonePlaceName(const std::string& zone) {
    std::string place = zone.substr(zone.rfind('/') == std::string::npos ? 0 : zone.rfind('/') + 1);
    for (char& c : place) {
        c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return place;
}

std::string ApproximateTimeZone(double longitudeDeg) {
    // East is ahead of UTC; the Etc zones count the other way (Etc/GMT-10 is UTC+10).
    const int hoursAhead = std::clamp(static_cast<int>(std::lround(longitudeDeg / 15.0)), -12, 12);
    if (hoursAhead == 0) {
        return kUtcTimeZone;
    }
    return "Etc/GMT" + std::string(hoursAhead > 0 ? "-" : "+") +
           std::to_string(std::abs(hoursAhead));
}

std::string DisplayTimeZoneAbbreviation(std::chrono::system_clock::time_point time) {
    if (IsUtc()) {
        return kUtcTimeZone;
    }
    const std::tm parts = ToDisplayTime(time);
    char buffer[16];
    std::strftime(buffer, sizeof buffer, "%Z", &parts);
    std::string abbreviation = buffer;
    // Zones with no letters of their own report a bare offset such as "-03" or "+0530"; show
    // those all the same way, as "-0300" or "+0530".
    if (abbreviation.empty() || abbreviation.front() == '+' || abbreviation.front() == '-') {
        std::strftime(buffer, sizeof buffer, "%z", &parts);
        abbreviation = buffer;
    }
    return abbreviation;
}

} // namespace app

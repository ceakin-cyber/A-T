#include "net/time_zone_lookup.h"

#include <gtest/gtest.h>

namespace {

// A real Open-Meteo response for Sydney (timezone=auto, no weather variables requested).
const char* const kSydney =
    R"({"latitude":-33.848858,"longitude":151.19551,"generationtime_ms":0.0015497207641601562,)"
    R"("utc_offset_seconds":39600,"timezone":"Australia/Sydney","timezone_abbreviation":"GMT+11",)"
    R"("elevation":86.0})";

TEST(ParseTimeZoneResponse, ReadsARealResponse) {
    EXPECT_EQ(net::ParseTimeZoneResponse(kSydney), "Australia/Sydney");
}

// Out at sea there is no country's zone, only a nautical one.
TEST(ParseTimeZoneResponse, ReadsAnEtcZoneAtSea) {
    EXPECT_EQ(net::ParseTimeZoneResponse(
                  R"({"latitude":0.0,"longitude":-140.0,"utc_offset_seconds":-32400,)"
                  R"("timezone":"Etc/GMT+9","timezone_abbreviation":"GMT-9"})"),
              "Etc/GMT+9");
}

// The real error Open-Meteo sends back for coordinates out of range.
TEST(ParseTimeZoneResponse, RejectsAReportedError) {
    EXPECT_FALSE(
        net::ParseTimeZoneResponse(
            R"({"error":true,"reason":"Latitude must be in range of -90 to 90°. Given: 95.0."})")
            .has_value());
}

TEST(ParseTimeZoneResponse, RejectsAResponseWithNoTimeZone) {
    EXPECT_FALSE(net::ParseTimeZoneResponse(R"({"latitude":1.0,"longitude":2.0})").has_value());
    EXPECT_FALSE(net::ParseTimeZoneResponse(R"({"timezone":""})").has_value());
    EXPECT_FALSE(net::ParseTimeZoneResponse("").has_value());
}

// "timezone_abbreviation" starts with the same letters but is a different key.
TEST(ParseTimeZoneResponse, DoesNotMistakeTheAbbreviationForTheZone) {
    EXPECT_EQ(net::ParseTimeZoneResponse(
                  R"({"timezone_abbreviation":"GMT+11","timezone":"Australia/Sydney"})"),
              "Australia/Sydney");
}

} // namespace

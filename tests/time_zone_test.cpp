#include "app/format.h"
#include "app/time_zone.h"

#include <chrono>
#include <gtest/gtest.h>

namespace {

using Clock = std::chrono::system_clock;

// 2026-09-21 14:32:10 UTC (northern summer time) and 2026-01-05 03:04:05 UTC (winter).
const Clock::time_point kSeptember{std::chrono::seconds(1790001130)};
const Clock::time_point kJanuary{std::chrono::seconds(1767582245)};

// The display zone is process-wide, so every test here puts it back to UTC afterward, leaving
// the rest of the suite (which expects UTC, the app's default) undisturbed.
class TimeZoneTest : public ::testing::Test {
  protected:
    void TearDown() override { app::SetDisplayTimeZone(app::kUtcTimeZone); }
};

TEST_F(TimeZoneTest, StartsInUtc) {
    EXPECT_EQ(app::DisplayTimeZone(), "UTC");
    EXPECT_EQ(app::FormatTime(kSeptember), "09-21 14:32:10");
    EXPECT_EQ(app::DisplayTimeZoneAbbreviation(kSeptember), "UTC");
}

TEST_F(TimeZoneTest, KnowsUtcLocalAndRealZones) {
    EXPECT_TRUE(app::IsKnownTimeZone("UTC"));
    EXPECT_TRUE(app::IsKnownTimeZone("LOCAL"));
    EXPECT_TRUE(app::IsKnownTimeZone("America/New_York"));
    EXPECT_TRUE(app::IsKnownTimeZone("Asia/Tokyo"));
}

TEST_F(TimeZoneTest, RejectsNamesThatAreNotZones) {
    EXPECT_FALSE(app::IsKnownTimeZone(""));
    EXPECT_FALSE(app::IsKnownTimeZone("Not/AZone"));
    EXPECT_FALSE(app::IsKnownTimeZone("America"));          // a directory, not a zone
    EXPECT_FALSE(app::IsKnownTimeZone("../../etc/passwd")); // no stepping outside the database
    EXPECT_FALSE(app::IsKnownTimeZone("/etc/localtime"));
    EXPECT_FALSE(app::IsKnownTimeZone(":America/New_York"));
}

TEST_F(TimeZoneTest, AnUnknownZoneLeavesTheDisplayAsItWas) {
    ASSERT_TRUE(app::SetDisplayTimeZone("Asia/Tokyo"));
    EXPECT_FALSE(app::SetDisplayTimeZone("Not/AZone"));
    EXPECT_EQ(app::DisplayTimeZone(), "Asia/Tokyo");
    EXPECT_EQ(app::FormatTime(kSeptember), "09-21 23:32:10");
}

TEST_F(TimeZoneTest, FollowsDaylightSavingTime) {
    ASSERT_TRUE(app::SetDisplayTimeZone("America/New_York"));
    // UTC-4 in September (EDT)...
    EXPECT_EQ(app::FormatTime(kSeptember), "09-21 10:32:10");
    EXPECT_EQ(app::DisplayTimeZoneAbbreviation(kSeptember), "EDT");
    // ...and UTC-5 in January (EST), which also moves this one back to the day before.
    EXPECT_EQ(app::FormatTime(kJanuary), "01-04 22:04:05");
    EXPECT_EQ(app::DisplayTimeZoneAbbreviation(kJanuary), "EST");
}

TEST_F(TimeZoneTest, HandlesZonesOffsetByPartsOfAnHour) {
    ASSERT_TRUE(app::SetDisplayTimeZone("Asia/Kolkata")); // UTC+5:30, no daylight saving
    EXPECT_EQ(app::FormatTime(kSeptember), "09-21 20:02:10");
    EXPECT_EQ(app::DisplayTimeZoneAbbreviation(kSeptember), "IST");
}

TEST_F(TimeZoneTest, ShowsAnOffsetForAZoneWithNoLettersOfItsOwn) {
    ASSERT_TRUE(app::SetDisplayTimeZone("America/Sao_Paulo")); // abbreviated just "-03"
    EXPECT_EQ(app::DisplayTimeZoneAbbreviation(kSeptember), "-0300");
}

TEST_F(TimeZoneTest, ClockTimesCarryTheZoneAndItsOwnIdeaOfToday) {
    ASSERT_TRUE(app::SetDisplayTimeZone("Asia/Tokyo")); // UTC+9
    // 23:32 in Tokyo; seen from 10:00 UTC the same UTC day, which is already 19:00 there.
    const Clock::time_point morning{std::chrono::seconds(1789984800)}; // 2026-09-21 10:00 UTC
    EXPECT_EQ(app::FormatClock(kSeptember, morning), "23:32 JST");
    // Seen from 20:00 UTC, which in Tokyo is already the next day, so the date is added.
    const Clock::time_point evening{std::chrono::seconds(1790020800)}; // 2026-09-21 20:00 UTC
    EXPECT_EQ(app::FormatClock(kSeptember, evening), "09-21 23:32 JST");
}

TEST_F(TimeZoneTest, CanSwitchToTheComputersOwnZoneAndBack) {
    EXPECT_TRUE(app::SetDisplayTimeZone(app::kLocalTimeZone));
    EXPECT_EQ(app::DisplayTimeZone(), "LOCAL");
    EXPECT_FALSE(app::DisplayTimeZoneAbbreviation(kSeptember).empty());
    EXPECT_TRUE(app::SetDisplayTimeZone(app::kUtcTimeZone));
    EXPECT_EQ(app::FormatTime(kSeptember), "09-21 14:32:10");
}

TEST(ApproximateTimeZone, IsUtcNearGreenwich) {
    EXPECT_EQ(app::ApproximateTimeZone(0.0), "UTC");
    EXPECT_EQ(app::ApproximateTimeZone(7.4), "UTC");
    EXPECT_EQ(app::ApproximateTimeZone(-7.4), "UTC");
}

// The Etc zones' sign is reversed: east of Greenwich is ahead of UTC but named "GMT-".
TEST(ApproximateTimeZone, EastIsGmtMinus) {
    EXPECT_EQ(app::ApproximateTimeZone(151.2093), "Etc/GMT-10"); // Sydney, UTC+10 standard
    EXPECT_EQ(app::ApproximateTimeZone(7.6), "Etc/GMT-1");
}

TEST(ApproximateTimeZone, WestIsGmtPlus) {
    EXPECT_EQ(app::ApproximateTimeZone(-77.0364), "Etc/GMT+5"); // Washington, UTC-5 standard
    EXPECT_EQ(app::ApproximateTimeZone(-140.0), "Etc/GMT+9");
}

TEST(ApproximateTimeZone, StaysWithinTheEtcZonesAtTheDateLine) {
    EXPECT_EQ(app::ApproximateTimeZone(180.0), "Etc/GMT-12");
    EXPECT_EQ(app::ApproximateTimeZone(-180.0), "Etc/GMT+12");
}

// Every name it can give is one the app accepts, so the fallback always takes effect.
TEST(ApproximateTimeZone, EveryAnswerIsAKnownZone) {
    for (int lon = -180; lon <= 180; lon += 5) {
        EXPECT_TRUE(app::IsKnownTimeZone(app::ApproximateTimeZone(lon))) << lon;
    }
}

// A few real lines of zone1970.tab, comments and all.
const char* const kZoneTab = "# tzdb timezone descriptions\n"
                             "#\n"
                             "#country-\n"
                             "#codes\tcoordinates\tTZ\tcomments\n"
                             "AU\t-3352+15113\tAustralia/Sydney\tNew South Wales (most areas)\n"
                             "GB,GG,IM,JE\t+513030-0000731\tEurope/London\n"
                             "US\t+404251-0740023\tAmerica/New_York\tEastern (most areas)\n"
                             "US\t+415100-0873900\tAmerica/Chicago\tCentral (most areas)\n";

double Deg(double radians) {
    return radians * 180.0 / 3.14159265358979323846;
}

TEST(ParseZoneTabLocation, ReadsDegreesAndMinutes) {
    const auto sydney = app::ParseZoneTabLocation(kZoneTab, "Australia/Sydney");
    ASSERT_TRUE(sydney.has_value());
    EXPECT_NEAR(Deg(sydney->latitude), -(33.0 + 52.0 / 60.0), 1e-9);
    EXPECT_NEAR(Deg(sydney->longitude), 151.0 + 13.0 / 60.0, 1e-9);
    EXPECT_DOUBLE_EQ(sydney->altitudeKm, 0.0);
}

TEST(ParseZoneTabLocation, ReadsDegreesMinutesAndSeconds) {
    const auto newYork = app::ParseZoneTabLocation(kZoneTab, "America/New_York");
    ASSERT_TRUE(newYork.has_value());
    EXPECT_NEAR(Deg(newYork->latitude), 40.0 + 42.0 / 60.0 + 51.0 / 3600.0, 1e-9);
    EXPECT_NEAR(Deg(newYork->longitude), -(74.0 + 0.0 / 60.0 + 23.0 / 3600.0), 1e-9);
}

TEST(ParseZoneTabLocation, ReadsALineWithNoComment) {
    const auto london = app::ParseZoneTabLocation(kZoneTab, "Europe/London");
    ASSERT_TRUE(london.has_value());
    EXPECT_NEAR(Deg(london->latitude), 51.0 + 30.0 / 60.0 + 30.0 / 3600.0, 1e-9);
    EXPECT_NEAR(Deg(london->longitude), -(7.0 / 60.0 + 31.0 / 3600.0), 1e-9);
}

TEST(ParseZoneTabLocation, MatchesTheWholeZoneName) {
    EXPECT_FALSE(app::ParseZoneTabLocation(kZoneTab, "America/New").has_value());
    EXPECT_FALSE(app::ParseZoneTabLocation(kZoneTab, "Asia/Tokyo").has_value());
    EXPECT_FALSE(app::ParseZoneTabLocation("", "Europe/London").has_value());
}

TEST(ParseZoneTabLocation, RejectsMalformedCoordinates) {
    EXPECT_FALSE(app::ParseZoneTabLocation("XX\t+40x2-07400\tBad/Zone\n", "Bad/Zone").has_value());
    EXPECT_FALSE(app::ParseZoneTabLocation("XX\t+404\tBad/Zone\n", "Bad/Zone").has_value());
}

// Against this computer's own time zone database.
TEST(TimeZoneLocation, FindsAZonesCityInTheRealDatabase) {
    const auto newYork = app::TimeZoneLocation("America/New_York");
    ASSERT_TRUE(newYork.has_value());
    EXPECT_NEAR(Deg(newYork->latitude), 40.71, 0.01);
    EXPECT_NEAR(Deg(newYork->longitude), -74.01, 0.01);
}

TEST(TimeZoneLocation, ZonesTiedToNoPlaceHaveNoLocation) {
    EXPECT_FALSE(app::TimeZoneLocation("UTC").has_value());
    EXPECT_FALSE(app::TimeZoneLocation("Etc/GMT-9").has_value());
    EXPECT_FALSE(app::TimeZoneLocation("Not/A_Zone").has_value());
}

TEST(TimeZonePlaceName, IsTheLastPartUpperCasedWithSpaces) {
    EXPECT_EQ(app::TimeZonePlaceName("America/New_York"), "NEW YORK");
    EXPECT_EQ(app::TimeZonePlaceName("America/Argentina/Buenos_Aires"), "BUENOS AIRES");
    EXPECT_EQ(app::TimeZonePlaceName("UTC"), "UTC");
}

} // namespace

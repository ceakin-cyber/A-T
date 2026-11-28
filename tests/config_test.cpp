#include "app/config.h"
#include "app/observer.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>

namespace {

constexpr double kPi = std::numbers::pi;

double Degrees(double radians) {
    return radians * 180.0 / kPi;
}

TEST(ParseConfig, EmptyTextGivesTheDefaults) {
    const app::Config config = app::ParseConfig("");
    EXPECT_DOUBLE_EQ(config.observer.latitude, app::kObserver.latitude);
    EXPECT_DOUBLE_EQ(config.observer.longitude, app::kObserver.longitude);
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, app::kObserver.altitudeKm);
    ASSERT_EQ(config.watchlist.size(), 5U);
    // The ISS first, so it is the satellite selected at startup.
    EXPECT_EQ(config.watchlist[0].noradId, 25544);
    EXPECT_EQ(config.watchlist[0].name, "ISS (ZARYA)");
    EXPECT_EQ(config.watchlist[1].noradId, 48274);
    EXPECT_EQ(config.watchlist[2].noradId, 20580);
    EXPECT_EQ(config.watchlist[3].noradId, 33591);
    EXPECT_EQ(config.watchlist[4].noradId, 25994);
}

TEST(ParseConfig, ReadsTheObserverLocation) {
    const app::Config config = app::ParseConfig("observer_lat_deg = -33.8688\n"
                                                "observer_lon_deg = 151.2093\n"
                                                "observer_alt_km = 0.058\n");
    EXPECT_NEAR(Degrees(config.observer.latitude), -33.8688, 1e-9);
    EXPECT_NEAR(Degrees(config.observer.longitude), 151.2093, 1e-9);
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, 0.058);
}

TEST(ParseConfig, TimeZoneDefaultsToUtc) {
    EXPECT_EQ(app::ParseConfig("").timeZone, "UTC");
}

TEST(ParseConfig, ReadsTheTimeZone) {
    EXPECT_EQ(app::ParseConfig("time_zone = America/New_York\n").timeZone, "America/New_York");
    EXPECT_EQ(app::ParseConfig("time_zone=LOCAL\n").timeZone, "LOCAL");
}

TEST(ParseConfig, OnlyGivenFieldsChangeFromTheDefault) {
    const app::Config config = app::ParseConfig("observer_alt_km = 2.5\n");
    EXPECT_DOUBLE_EQ(config.observer.latitude, app::kObserver.latitude);
    EXPECT_DOUBLE_EQ(config.observer.longitude, app::kObserver.longitude);
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, 2.5);
}

TEST(ParseConfig, IgnoresBlankLinesAndComments) {
    const app::Config config = app::ParseConfig("\n"
                                                "# a comment\n"
                                                "   \n"
                                                "observer_alt_km = 1.0\n"
                                                "# another comment\n");
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, 1.0);
}

TEST(ParseConfig, ToleratesSurroundingWhitespace) {
    const app::Config config = app::ParseConfig("  observer_alt_km   =   3.0  \n");
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, 3.0);
}

TEST(ParseConfig, ReadsASingleWatchEntryWithAName) {
    const app::Config config = app::ParseConfig("watch 20580 HUBBLE\n");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
    EXPECT_EQ(config.watchlist[0].name, "HUBBLE");
}

TEST(ParseConfig, ReadsAWatchEntryWithNoName) {
    const app::Config config = app::ParseConfig("watch 20580\n");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
    EXPECT_TRUE(config.watchlist[0].name.empty());
}

TEST(ParseConfig, ReadsAWatchEntryWithAMultiWordName) {
    const app::Config config = app::ParseConfig("watch 25544 ISS (ZARYA)\n");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].name, "ISS (ZARYA)");
}

TEST(ParseConfig, ReadsMultipleWatchEntriesInOrder) {
    const app::Config config = app::ParseConfig("watch 25544 ISS (ZARYA)\n"
                                                "watch 20580 HUBBLE\n"
                                                "watch 43013\n");
    ASSERT_EQ(config.watchlist.size(), 3U);
    EXPECT_EQ(config.watchlist[0].noradId, 25544);
    EXPECT_EQ(config.watchlist[1].noradId, 20580);
    EXPECT_EQ(config.watchlist[2].noradId, 43013);
}

TEST(ParseConfig, AWatchSectionReplacesTheDefaultEntirelyEvenWithOneEntry) {
    const app::Config config = app::ParseConfig("watch 20580 HUBBLE\n");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
}

TEST(ParseConfig, SkipsAMalformedAssignmentAndKeepsReadingTheRest) {
    const app::Config config = app::ParseConfig("observer_alt_km = not_a_number\n"
                                                "observer_lat_deg = 10.0\n");
    EXPECT_NEAR(Degrees(config.observer.latitude), 10.0, 1e-9);
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, app::kObserver.altitudeKm);
}

TEST(ParseConfig, SkipsALineWithNoEqualsSignAndKeepsReadingTheRest) {
    const app::Config config = app::ParseConfig("this is not a valid line\n"
                                                "observer_alt_km = 5.0\n");
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, 5.0);
}

TEST(ParseConfig, SkipsAnUnknownKeyAndKeepsReadingTheRest) {
    const app::Config config = app::ParseConfig("made_up_key = 1.0\n"
                                                "observer_alt_km = 6.0\n");
    EXPECT_DOUBLE_EQ(config.observer.altitudeKm, 6.0);
}

TEST(ParseConfig, SkipsAWatchLineWithANonNumericIdAndKeepsReadingTheRest) {
    const app::Config config = app::ParseConfig("watch not-a-number SOMETHING\n"
                                                "watch 20580 HUBBLE\n");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
}

TEST(ParseConfig, SkipsAWatchLineWithAZeroOrNegativeId) {
    const app::Config config = app::ParseConfig("watch 0 ZERO\n"
                                                "watch -5 NEGATIVE\n"
                                                "watch 20580 HUBBLE\n");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
}

TEST(ParseConfig, DoesNotTreatAKeyStartingWithWatchAsAWatchLine) {
    // "watchlist_something = 1.0" must not be mistaken for a "watch" entry.
    const app::Config config = app::ParseConfig("watchlist_extra = 1.0\nwatch 20580\n");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
}

TEST(LoadConfig, ReturnsTheDefaultsWhenTheFileDoesNotExist) {
    const app::Config config = app::LoadConfig("/nonexistent/path/config.txt");
    EXPECT_DOUBLE_EQ(config.observer.latitude, app::kObserver.latitude);
    const app::Config defaults;
    ASSERT_EQ(config.watchlist.size(), defaults.watchlist.size());
    EXPECT_EQ(config.watchlist[0].noradId, 25544);
}

TEST(DefaultConfigDir, EndsWithTheAppName) {
    EXPECT_EQ(app::DefaultConfigDir().filename(), "a-t");
}

TEST(LocationError, AcceptsAnOrdinaryLocation) {
    EXPECT_FALSE(app::LocationError(38.8951, -77.0364, 0.02).has_value());
}

TEST(LocationError, AcceptsTheEdgesOfEveryRange) {
    EXPECT_FALSE(app::LocationError(90.0, 180.0, app::kMaxObserverAltKm).has_value());
    EXPECT_FALSE(app::LocationError(-90.0, -180.0, app::kMinObserverAltKm).has_value());
}

TEST(LocationError, RejectsAnOutOfRangeLatitude) {
    EXPECT_EQ(app::LocationError(90.01, 0.0, 0.0), "LATITUDE MUST BE -90 TO 90");
    EXPECT_EQ(app::LocationError(-91.0, 0.0, 0.0), "LATITUDE MUST BE -90 TO 90");
}

TEST(LocationError, RejectsAnOutOfRangeLongitude) {
    EXPECT_EQ(app::LocationError(0.0, 180.5, 0.0), "LONGITUDE MUST BE -180 TO 180");
}

TEST(LocationError, RejectsAnOutOfRangeAltitude) {
    EXPECT_TRUE(app::LocationError(0.0, 0.0, 10.0).has_value());
    EXPECT_TRUE(app::LocationError(0.0, 0.0, -1.0).has_value());
}

TEST(LocationError, RejectsNaN) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_TRUE(app::LocationError(nan, 0.0, 0.0).has_value());
    EXPECT_TRUE(app::LocationError(0.0, nan, 0.0).has_value());
    EXPECT_TRUE(app::LocationError(0.0, 0.0, nan).has_value());
}

const core::Geodetic kWashington = core::GeodeticFromDegrees(38.8951, -77.0364, 0.02);

TEST(WithLocation, AnEmptyFileGetsEveryLine) {
    EXPECT_EQ(app::WithLocation("", kWashington, "America/New_York"),
              "observer_lat_deg = 38.895100\n"
              "observer_lon_deg = -77.036400\n"
              "observer_alt_km = 0.020\n"
              "time_zone = America/New_York\n");
}

TEST(WithLocation, RewritesExistingLinesInPlaceAndKeepsEverythingElse) {
    const std::string before = "# my station\n"
                               "observer_lat_deg = 51.4779\n"
                               "watch 25544 ISS (ZARYA)\n"
                               "\n"
                               "  observer_lon_deg=0.0\n"
                               "observer_alt_km = 0.062\n"
                               "time_zone = UTC\n"
                               "watch 20580 HST\n";
    EXPECT_EQ(app::WithLocation(before, kWashington, "LOCAL"), "# my station\n"
                                                               "observer_lat_deg = 38.895100\n"
                                                               "watch 25544 ISS (ZARYA)\n"
                                                               "\n"
                                                               "observer_lon_deg = -77.036400\n"
                                                               "observer_alt_km = 0.020\n"
                                                               "time_zone = LOCAL\n"
                                                               "watch 20580 HST\n");
}

TEST(WithLocation, AddsOnlyTheLinesThatAreMissing) {
    EXPECT_EQ(app::WithLocation("watch 20580 HST\ntime_zone = UTC\n", kWashington, "Asia/Tokyo"),
              "watch 20580 HST\n"
              "time_zone = Asia/Tokyo\n"
              "observer_lat_deg = 38.895100\n"
              "observer_lon_deg = -77.036400\n"
              "observer_alt_km = 0.020\n");
}

TEST(WithLocation, LeavesCommentedOutLinesAlone) {
    const std::string result = app::WithLocation("# observer_lat_deg = 1.0\n", kWashington, "UTC");
    EXPECT_EQ(result.rfind("# observer_lat_deg = 1.0\n", 0), 0U);
    EXPECT_NE(result.find("\nobserver_lat_deg = 38.895100\n"), std::string::npos);
}

TEST(WithLocation, RewritesEveryDuplicateSoNoStaleOneWins) {
    const std::string result =
        app::WithLocation("observer_lat_deg = 1.0\nobserver_lat_deg = 2.0\n", kWashington, "UTC");
    EXPECT_EQ(result.find("1.0"), std::string::npos);
    EXPECT_EQ(result.find("2.0"), std::string::npos);
}

TEST(WithLocation, RoundTripsThroughParseConfig) {
    const std::string text =
        app::WithLocation("watch 20580 HST\n", kWashington, "America/New_York");
    const app::Config config = app::ParseConfig(text);
    EXPECT_NEAR(config.observer.latitude, kWashington.latitude, 1e-9);
    EXPECT_NEAR(config.observer.longitude, kWashington.longitude, 1e-9);
    EXPECT_NEAR(config.observer.altitudeKm, kWashington.altitudeKm, 1e-9);
    EXPECT_EQ(config.timeZone, "America/New_York");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
}

TEST(SaveLocation, CreatesTheFileAndDirectoryAndKeepsWhatWasThere) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "a-t-save-location-test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path path = dir / "nested" / "config.txt";

    ASSERT_TRUE(app::SaveLocation(path, kWashington, "UTC"));
    EXPECT_NEAR(app::LoadConfig(path).observer.latitude, kWashington.latitude, 1e-9);

    {
        std::ofstream append(path, std::ios::app);
        append << "watch 20580 HST\n";
    }
    const core::Geodetic tokyo = core::GeodeticFromDegrees(35.6895, 139.6917, 0.04);
    ASSERT_TRUE(app::SaveLocation(path, tokyo, "Asia/Tokyo"));
    const app::Config config = app::LoadConfig(path);
    EXPECT_NEAR(config.observer.longitude, tokyo.longitude, 1e-9);
    EXPECT_EQ(config.timeZone, "Asia/Tokyo");
    ASSERT_EQ(config.watchlist.size(), 1U);
    EXPECT_EQ(config.watchlist[0].noradId, 20580);
    std::filesystem::remove_all(dir);
}

} // namespace

#include "net/background_request.h"
#include "net/geolocation.h"

#include <chrono>
#include <future>
#include <gtest/gtest.h>
#include <thread>

namespace {

// A real ipwho.is response to the fields FetchGeolocation asks for (pretty-printed, as it comes).
const char* const kResponse = R"({
    "success": true,
    "country": "United States",
    "city": "Washington",
    "latitude": 38.8951121,
    "longitude": -77.0363706,
    "timezone": {
        "id": "America/New_York"
    }
})";

TEST(ParseGeolocation, ReadsARealResponse) {
    const auto location = net::ParseGeolocation(kResponse);
    ASSERT_TRUE(location.has_value());
    EXPECT_DOUBLE_EQ(location->latitudeDeg, 38.8951121);
    EXPECT_DOUBLE_EQ(location->longitudeDeg, -77.0363706);
    EXPECT_EQ(location->city, "Washington");
    EXPECT_EQ(location->country, "United States");
    EXPECT_EQ(location->timeZone, "America/New_York");
}

TEST(ParseGeolocation, ReadsACompactResponse) {
    const auto location = net::ParseGeolocation(
        R"({"success":true,"city":"Tokyo","latitude":35.6895,"longitude":139.6917,)"
        R"("timezone":{"id":"Asia/Tokyo"}})");
    ASSERT_TRUE(location.has_value());
    EXPECT_DOUBLE_EQ(location->latitudeDeg, 35.6895);
    EXPECT_EQ(location->timeZone, "Asia/Tokyo");
    EXPECT_TRUE(location->country.empty());
}

// The service reports its own failures with a 200 and "success": false.
TEST(ParseGeolocation, RejectsAReportedFailure) {
    EXPECT_FALSE(net::ParseGeolocation(
                     R"({"ip":"999.1.1.1","success":false,"message":"Invalid IP address"})")
                     .has_value());
}

TEST(ParseGeolocation, RejectsAResponseWithNoSuccessField) {
    EXPECT_FALSE(net::ParseGeolocation(R"({"latitude": 1.0, "longitude": 2.0})").has_value());
}

TEST(ParseGeolocation, RejectsAMissingCoordinate) {
    EXPECT_FALSE(net::ParseGeolocation(R"({"success": true, "latitude": 1.0})").has_value());
}

TEST(ParseGeolocation, RejectsAnOutOfRangeCoordinate) {
    EXPECT_FALSE(net::ParseGeolocation(R"({"success": true, "latitude": 91.0, "longitude": 0.0})")
                     .has_value());
    EXPECT_FALSE(net::ParseGeolocation(R"({"success": true, "latitude": 0.0, "longitude": -180.5})")
                     .has_value());
}

TEST(ParseGeolocation, RejectsSomethingThatIsNotJson) {
    EXPECT_FALSE(net::ParseGeolocation("<html>Service unavailable</html>").has_value());
    EXPECT_FALSE(net::ParseGeolocation("").has_value());
}

TEST(ParseGeolocation, TheTimeZoneAndNamesAreOptional) {
    const auto location =
        net::ParseGeolocation(R"({"success": true, "latitude": -33.87, "longitude": 151.21})");
    ASSERT_TRUE(location.has_value());
    EXPECT_TRUE(location->city.empty());
    EXPECT_TRUE(location->timeZone.empty());
}

TEST(ParseGeolocation, UndoesEscapesInNames) {
    const auto location = net::ParseGeolocation(
        R"({"success": true, "city": "S\u00e3o Paulo", "country": "A \"B\" C",)"
        R"( "latitude": -23.55, "longitude": -46.63, "timezone": {"id": "America\/Sao_Paulo"}})");
    ASSERT_TRUE(location.has_value());
    EXPECT_EQ(location->city, "S?o Paulo");
    EXPECT_EQ(location->country, "A \"B\" C");
    EXPECT_EQ(location->timeZone, "America/Sao_Paulo");
}

TEST(ParseGeolocation, AKeyNameAppearingAsAValueIsNotMistakenForTheKey) {
    const auto location = net::ParseGeolocation(
        R"({"success": true, "city": "latitude", "latitude": 10.0, "longitude": 20.0})");
    ASSERT_TRUE(location.has_value());
    EXPECT_EQ(location->city, "latitude");
    EXPECT_DOUBLE_EQ(location->latitudeDeg, 10.0);
}

// Waits (briefly) for a request to answer, since it runs on another thread.
std::optional<std::optional<net::Geolocation>>
WaitFor(net::BackgroundRequest<net::Geolocation>& request) {
    for (int i = 0; i < 500; ++i) {
        if (auto result = request.Poll()) {
            return result;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return std::nullopt;
}

TEST(BackgroundRequest, PollIsEmptyBeforeAnythingIsStarted) {
    net::BackgroundRequest<net::Geolocation> request;
    EXPECT_FALSE(request.Busy());
    EXPECT_FALSE(request.Poll().has_value());
}

TEST(BackgroundRequest, DeliversTheLookupsResultOnce) {
    net::BackgroundRequest<net::Geolocation> request;
    ASSERT_TRUE(request.Start([] {
        net::Geolocation location;
        location.latitudeDeg = 12.5;
        return std::optional(location);
    }));
    const auto result = WaitFor(request);
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->has_value());
    EXPECT_DOUBLE_EQ((*result)->latitudeDeg, 12.5);
    EXPECT_FALSE(request.Busy());
    EXPECT_FALSE(request.Poll().has_value()); // already collected
}

TEST(BackgroundRequest, DeliversAFailedLookupAsAnEmptyResult) {
    net::BackgroundRequest<net::Geolocation> request;
    ASSERT_TRUE(request.Start([] { return std::optional<net::Geolocation>(); }));
    const auto result = WaitFor(request);
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->has_value());
}

TEST(BackgroundRequest, DoesNotStartASecondLookupWhileOneIsRunning) {
    std::promise<void> release;
    std::shared_future<void> released = release.get_future().share();
    int calls = 0;
    const auto fetch = [&] {
        ++calls;
        released.wait();
        return std::optional<net::Geolocation>();
    };
    net::BackgroundRequest<net::Geolocation> request;
    ASSERT_TRUE(request.Start(fetch));
    EXPECT_TRUE(request.Busy());
    EXPECT_FALSE(request.Start(fetch));
    EXPECT_FALSE(request.Poll().has_value()); // still running
    release.set_value();
    ASSERT_TRUE(WaitFor(request).has_value());
    EXPECT_EQ(calls, 1);
    EXPECT_TRUE(request.Start(fetch)); // free again once collected
    ASSERT_TRUE(WaitFor(request).has_value());
}

} // namespace

#include "app/config.h"
#include "app/event_log.h"
#include "app/format.h"
#include "app/operating_rules.h"
#include "app/received_transmissions.h"
#include "app/relay_queue.h"
#include "app/satellite_roster.h"
#include "app/star_map_time.h"
#include "app/system_status.h"
#include "app/time_zone.h"
#include "app/transmission_events.h"
#include "core/constellation.h"
#include "core/land.h"
#include "core/lunar.h"
#include "core/star_catalog.h"
#include "core/time.h"
#include "net/background_request.h"
#include "net/geolocation.h"
#include "net/kp_index_source.h"
#include "net/time_zone_lookup.h"
#include "ui/bloom_chain.h"
#include "ui/crt_tuning_panel.h"
#include "ui/dockspace.h"
#include "ui/event_log_panel.h"
#include "ui/framebuffer.h"
#include "ui/ground_track_panel.h"
#include "ui/header.h"
#include "ui/incoming_transmission_panel.h"
#include "ui/location_panel.h"
#include "ui/lunar_alignment_panel.h"
#include "ui/operating_rules_panel.h"
#include "ui/pass_panel.h"
#include "ui/relay_queue_panel.h"
#include "ui/screen_pass.h"
#include "ui/signal_quality_panel.h"
#include "ui/star_map_panel.h"
#include "ui/style.h"
#include "ui/system_status_panel.h"
#include "ui/tracker_panel.h"
#include "ui/watchlist_panel.h"

#include <GLFW/glfw3.h>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <glad/glad.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <iostream>
#include <numbers>
#include <optional>

int main(int /*argc*/, char** argv) {
    // Prefer X11: under WSLg the Wayland backend has no title bar or window buttons.
    // If X11 is unavailable (macOS, Windows, pure Wayland), fall back to any platform.
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
    if (!glfwInit()) {
        glfwInitHint(GLFW_PLATFORM, GLFW_ANY_PLATFORM);
        if (!glfwInit()) {
            std::cerr << "GLFW init failed\n";
            return 1;
        }
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "A-T", nullptr, nullptr);
    if (!window) {
        std::cerr << "Window creation failed\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    // Sync to the display's refresh rate, so the render loop doesn't spin faster than the
    // monitor can show and the frame rate stays a meaningful, steady number.
    glfwSwapInterval(1);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cerr << "GL loader failed\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    std::cout << "OpenGL " << glGetString(GL_VERSION) << '\n';

    const std::filesystem::path configPath = app::DefaultConfigDir() / "config.txt";
    const app::Config config = app::LoadConfig(configPath);
    if (!app::SetDisplayTimeZone(config.timeZone)) {
        std::cerr << "Unknown time zone \"" << config.timeZone
                  << "\" in config; showing times in UTC\n";
    }

    // Every watchlist entry is loaded and kept live; the SATELLITES panel selects which one the
    // other panels show. If an entry fails to load (offline with no cache) the app still runs,
    // with that row marked offline.
    app::SatelliteRoster roster(config.watchlist, config.observer);
    std::vector<net::TleSource> loadedSources;
    std::vector<net::Clock::time_point> fetchTimes;

    // Real events from the app's own pipeline, across every watched satellite -- separate from
    // each satellite's own EVENT LOG (signal acquired/lost). See ui/incoming_transmission_panel.h.
    app::EventLog transmissionLog;
    const net::Clock::time_point startupTime = std::chrono::system_clock::now();

    for (std::size_t i = 0; i < roster.Size(); ++i) {
        const app::WatchedSatellite& watched = roster.At(i);
        if (watched.satellite) {
            std::cout << "Tracking " << watched.satellite->tle.name << " ["
                      << watched.satellite->tle.catalogNumber << "], TLE epoch "
                      << watched.satellite->tle.epochYear << " day "
                      << watched.satellite->tle.epochDay << ", from "
                      << net::ToString(watched.satellite->source) << '\n';
            loadedSources.push_back(watched.satellite->source);
            fetchTimes.push_back(watched.satellite->fetchedAt);

            // Both real: MakeSatellite (via the roster's loader) only reaches here once the TLE
            // has actually been obtained (network or cache) and the SGP4 model built from it.
            transmissionLog.Add(startupTime, "TLE FETCHED: " + watched.satellite->tle.name);
            transmissionLog.Add(startupTime,
                                "PROPAGATOR INITIALIZED: " + watched.satellite->tle.name);
        } else {
            std::cerr << "No data for [" << watched.entry.noradId << "] " << watched.entry.name
                      << '\n';
        }
    }

    // The station's own identity and health, for the SYSTEM STATUS panel. Computed once here,
    // right after the roster above finishes loading: nothing in this app's current, synchronous
    // startup changes any of this afterward (SatelliteRoster::Update never re-attempts a load
    // that failed the first time).
    app::SystemStatus systemStatus;
    systemStatus.callsign = app::kCallsign;
    systemStatus.nodeId = app::kNodeId;
    systemStatus.state = app::SystemState(!loadedSources.empty());
    systemStatus.mode = app::SystemMode(loadedSources);
    systemStatus.lastSync = app::LastSync(fetchTimes).value_or(net::Clock::time_point{});
    std::cout << "System status: " << systemStatus.state << ", mode " << systemStatus.mode
              << '\n';

    // The RELAY QUEUE's CARRIER PING, from how each watched satellite's TLE load went: computed
    // once here for the same reason as the system status above.
    std::vector<std::optional<net::TleSource>> tleResults;
    for (std::size_t i = 0; i < roster.Size(); ++i) {
        const app::WatchedSatellite& watched = roster.At(i);
        tleResults.push_back(watched.satellite ? std::optional(watched.satellite->source)
                                               : std::nullopt);
    }
    const app::RelayItem carrierPing = app::CarrierPing(tleResults);

    // The real Kp index behind the SIGNAL QUALITY panel, loaded once at startup like the TLEs
    // above: from a fresh cache if there is one, else NOAA, else a stale cache (see
    // net::LoadKpIndex). Nullopt only if all three fail; the panel then shows NO DATA.
    const std::optional<net::LoadedKp> kpIndex = net::LoadKpIndex();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // No imgui.ini: the layout is never saved or loaded, so every startup opens the same default
    // arrangement (see ui::DrawDockSpace) rather than wherever panels were left last time.
    ImGui::GetIO().IniFilename = nullptr;
    ui::ApplyTerminalStyle();

    // Assets are copied next to the executable by CMake.
    const std::filesystem::path exeDir = std::filesystem::absolute(argv[0]).parent_path();
    const std::string fontPath = (exeDir / "assets" / "fonts" / "VT323-Regular.ttf").string();
    ImGuiIO& io = ImGui::GetIO();
    if (!io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 20.0F)) {
        std::cerr << "Could not load font " << fontPath << ", using default\n";
        io.Fonts->AddFontDefault();
    }

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 410");

    // The UI is drawn into this offscreen target, which is then copied to the window.
    ui::Framebuffer sceneBuffer;

    // Draws that target to the window through a shader. If the shaders cannot be loaded, the
    // target is copied across as it is instead.
    ui::ScreenPass screenPass;
    ui::CrtSettings crtSettings;
    bool tuningOpen = false; // F2 toggles the CRT tuning panel
    std::cout << "Press F2 to tune the CRT effect\n";
    bool showConstellationLines = true; // the STAR MAP panel's own checkbox toggles this
    bool showStarLabels = false;        // ditto, for bright/named star labels; off by default,
                                        // since even the brightest/best-known stars alone can
                                        // crowd a small panel with no label collision handling
    app::StarMapTime starMapTime; // follows the real clock until the STAR MAP panel's own time
                                  // controls detach it; never affects any other panel

    // The LUNAR ALIGNMENT panel's snapshot: recomputed here at startup and again whenever the
    // panel's own REFRESH button is clicked below, never on every frame -- a deliberate manual-
    // refresh design, not a performance one (a live recompute would be cheap; see core/lunar.h).
    double lunarJulianDate = 0.0;
    core::LunarPhase lunarPhase;
    std::optional<double> nextNewMoonJd;
    std::optional<double> nextFullMoonJd;
    net::Clock::time_point lunarRefreshedAt{};
    const auto refreshLunarSnapshot = [&](net::Clock::time_point at) {
        lunarJulianDate = core::JulianDateFromTimePoint(at);
        lunarPhase = core::LunarPhaseAt(lunarJulianDate);
        nextNewMoonJd = core::NextNewMoon(lunarJulianDate);
        nextFullMoonJd = core::NextFullMoon(lunarJulianDate);
        lunarRefreshedAt = at;
    };
    refreshLunarSnapshot(startupTime); // an initial snapshot, so the panel isn't empty at launch
    ui::BloomChain bloomChain;
    const bool haveScreenPass = screenPass.Load(exeDir / "assets" / "shaders") &&
                                bloomChain.Load(exeDir / "assets" / "shaders");
    if (!haveScreenPass) {
        std::cerr << "Shader pass unavailable, drawing without post-processing\n";
    }

    // Loaded once; magnitude filtering is already done in the shipped catalog file.
    const std::vector<core::Star> starCatalog =
        core::LoadStarCatalog(exeDir / "assets" / "stars" / "hygdata_mag6.csv");
    std::cout << "Star catalog: " << starCatalog.size() << " stars\n";

    const std::vector<core::ConstellationLine> constellationLines =
        core::LoadConstellationLines(exeDir / "assets" / "stars" / "constellation_lines.csv");
    std::cout << "Constellation lines: " << constellationLines.size() << " segments\n";

    // The GROUND TRACK map's continents, cut into triangles once here (after ImGui is set up,
    // which the triangulation borrows) so the map can fill them in cheaply every frame.
    const ui::LandMesh landMesh =
        ui::BuildLandMesh(core::LoadLandOutlines(exeDir / "assets" / "world" / "land_110m.txt"));
    std::cout << "Land outlines: " << landMesh.pieces.size() << " loaded\n";

    // Loaded once for the static OPERATING RULES panel; edit the file and restart to change it
    // (see assets/operating_rules.txt), no in-app reload.
    const std::vector<std::string> operatingRules =
        app::LoadOperatingRules(exeDir / "assets" / "operating_rules.txt");
    std::cout << "Operating rules: " << operatingRules.size() << " loaded\n";

    // The station's messages home, sent one at a time on a schedule and shown in the RELAY QUEUE
    // panel; edit assets/relay_messages.txt and restart to change them.
    app::RelayQueue relayQueue(app::LoadRelayMessages(exeDir / "assets" / "relay_messages.txt"),
                               startupTime);

    // Messages received on a schedule, for the INCOMING TRANSMISSION feed: the other half of the
    // relay queue's messages home. Edit assets/received_messages.txt and restart to change them.
    app::ReceivedTransmissions receivedTransmissions(
        app::LoadReceivedMessages(exeDir / "assets" / "received_messages.txt"), startupTime);

    // The LOCATION panel: its edit fields start at the observer the config file gave. Its two
    // lookups run off this thread (see net::BackgroundRequest) and are collected below: where
    // this computer is (USE MY LOCATION), and which time zone a location is in, so the zone
    // follows the location wherever it comes from.
    constexpr double kRadToDeg = 180.0 / std::numbers::pi;
    ui::LocationPanelState locationPanel;
    locationPanel.latitudeDeg = config.observer.latitude * kRadToDeg;
    locationPanel.longitudeDeg = config.observer.longitude * kRadToDeg;
    locationPanel.altitudeKm = config.observer.altitudeKm;
    net::BackgroundRequest<net::Geolocation> locationLookup;
    net::BackgroundRequest<std::string> zoneLookup;
    // Counts every move of the observer, so a zone lookup's answer can be matched to the move it
    // was asked for: one that comes back after the observer has moved again is stale, and
    // dropped. `zoneWanted` is set while the current location's zone still has to be looked up,
    // once zoneLookup is free.
    unsigned locationVersion = 0;
    unsigned zoneLookupVersion = 0;
    bool zoneWanted = false;

    // Saves the observer and the time zone showing now to the config file, so the app starts
    // there next time, and reports how that went in the LOCATION panel after `message`.
    const auto saveLocation = [&](const std::string& message) {
        const bool saved = app::SaveLocation(configPath, roster.Observer(), app::DisplayTimeZone());
        locationPanel.status = message + (saved ? " SAVED." : " COULD NOT SAVE CONFIG.");
        locationPanel.statusIsError = !saved;
    };

    // Moves the observer: every satellite's passes, rise/set tracking, ground track and sky are
    // worked out from the new spot from the next frame on (see SatelliteRoster::SetObserver; the
    // star map, pass, ground track and lunar panels read roster.Observer() each frame). Unless
    // `zoneKnown` (the caller has already switched to the new location's zone), its time zone is
    // looked up next, and the display switches to that when it comes back.
    const auto relocate = [&](const core::Geodetic& observer, net::Clock::time_point at,
                              bool zoneKnown) {
        roster.SetObserver(observer);
        roster.Update(at);
        locationPanel.latitudeDeg = observer.latitude * kRadToDeg;
        locationPanel.longitudeDeg = observer.longitude * kRadToDeg;
        locationPanel.altitudeKm = observer.altitudeKm;
        transmissionLog.Add(at, "OBSERVER RELOCATED: " + app::FormatLatitude(observer.latitude) +
                                    "  " + app::FormatLongitude(observer.longitude));
        std::cout << "Observer moved to " << app::FormatLatitude(observer.latitude) << ' '
                  << app::FormatLongitude(observer.longitude) << '\n';
        ++locationVersion; // any zone lookup still out is now for a place no longer current
        zoneWanted = !zoneKnown;
    };

    // Built once and reused every frame, rather than re-indexing the whole catalog each time.
    const core::StarHipIndex starHipIndex(starCatalog);

    // The most recently seen next-pass per watched satellite, to notice (via app::PassChanged)
    // when PassPlanner has produced a genuinely new one, worth a "PASS COMPUTED" transmission
    // event -- indexed alongside the roster itself, which never changes size after construction.
    std::vector<std::optional<core::Pass>> lastLoggedPass(roster.Size());

    while (!glfwWindowShouldClose(window)) {
        const net::Clock::time_point now = std::chrono::system_clock::now();

        // A finished USE MY LOCATION lookup. ipwho.is gives the location's time zone along with
        // it, so that is switched to straight away; only if it gave none (or one this computer
        // does not know) is the zone looked up separately, as for a typed location.
        if (const auto lookup = locationLookup.Poll()) {
            if (!*lookup) {
                locationPanel.status = "LOOKUP FAILED. CHECK THE NETWORK.";
                locationPanel.statusIsError = true;
            } else {
                const net::Geolocation& found = **lookup;
                const bool zoneKnown =
                    !found.timeZone.empty() && app::SetDisplayTimeZone(found.timeZone);
                relocate(core::GeodeticFromDegrees(found.latitudeDeg, found.longitudeDeg,
                                                   locationPanel.altitudeKm),
                         now, zoneKnown);
                std::string place = found.city;
                if (!found.country.empty()) {
                    place += (place.empty() ? "" : ", ") + found.country;
                }
                for (char& c : place) {
                    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                }
                locationPanel.placeName = place;
                if (zoneKnown) {
                    transmissionLog.Add(now, "TIME ZONE SET: " + app::DisplayTimeZone());
                    saveLocation("LOCATED.");
                } else {
                    saveLocation("LOCATED. FINDING TIME ZONE...");
                }
            }
        }

        // A finished time zone lookup, unless the observer has moved again since it was asked
        // for. With no answer -- no network, say -- the zone is approximated from the longitude
        // instead, so it still follows the location.
        if (const auto zone = zoneLookup.Poll(); zone && zoneLookupVersion == locationVersion) {
            const core::Geodetic& observer = roster.Observer();
            std::string message;
            if (*zone && app::SetDisplayTimeZone(**zone)) {
                message = "ZONE SET.";
            } else {
                app::SetDisplayTimeZone(app::ApproximateTimeZone(observer.longitude * kRadToDeg));
                message = "ZONE LOOKUP FAILED, APPROXIMATED.";
            }
            transmissionLog.Add(now, "TIME ZONE SET: " + app::DisplayTimeZone());
            saveLocation(message);
        }
        if (zoneWanted && !zoneLookup.Busy()) {
            const double latDeg = roster.Observer().latitude * kRadToDeg;
            const double lonDeg = roster.Observer().longitude * kRadToDeg;
            zoneLookup.Start([latDeg, lonDeg] { return net::LookUpTimeZoneAt(latDeg, lonDeg); });
            zoneLookupVersion = locationVersion;
            zoneWanted = false;
        }

        roster.Update(now);
        roster.Update(now);
        const app::WatchedSatellite& selected = roster.Selected();

        for (std::size_t i = 0; i < roster.Size(); ++i) {
            const app::WatchedSatellite& watched = roster.At(i);
            if (app::PassChanged(lastLoggedPass[i], watched.nextPass)) {
                lastLoggedPass[i] = watched.nextPass;
                if (watched.nextPass && watched.satellite) {
                    transmissionLog.Add(now, "PASS COMPUTED: " + watched.satellite->tle.name);
                }
            }
        }

        relayQueue.Update(now);
        if (const std::optional<std::string> message = receivedTransmissions.Due(now)) {
            transmissionLog.Add(now, *message);
        }

        // A fallback heartbeat once the feed above has gone quiet for a while (see IsIdle's own
        // comment on why this does not repeat every frame once logged).
        const std::optional<net::Clock::time_point> lastTransmission =
            transmissionLog.Entries().empty()
                ? std::nullopt
                : std::optional(transmissionLog.Entries().back().time);
        if (app::IsIdle(lastTransmission, now)) {
            transmissionLog.Add(now, "PASSIVE MONITORING ENGAGED");
        }

        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window, &width, &height);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // The star map's own clock: normally `now`, but the panel's time controls (drawn below)
        // can detach and move it, which is why this has to run after NewFrame -- it needs this
        // frame's real elapsed time (DeltaTime) to advance playback.
        app::Advance(starMapTime, now, ImGui::GetIO().DeltaTime);
        const net::Clock::time_point starMapNow = app::Effective(starMapTime, now);
        const double julianDate = core::JulianDateFromTimePoint(starMapNow);
        const core::Geodetic& observer = roster.Observer();
        const double lst = core::LocalSiderealTime(julianDate, observer.longitude);
        const std::vector<core::VisibleStar> visibleStars =
            core::VisibleStars(starCatalog, observer.latitude, lst);
        const std::vector<core::VisibleConstellationLine> visibleConstellationLines =
            core::VisibleConstellationLines(starHipIndex, constellationLines, observer.latitude,
                                            lst);

        const app::TrackedSatellite* selectedSatellite =
            selected.satellite ? &*selected.satellite : nullptr;
        std::optional<std::string> pickedZone;
        const float headerHeight = ui::DrawHeaderBar(selectedSatellite, pickedZone);
        ui::DrawDockSpace(headerHeight);

        ui::DrawWatchlistPanel(roster);
        ui::DrawSystemStatusPanel(systemStatus, headerHeight);
        ui::DrawSignalQualityPanel(kpIndex);
        ui::DrawTrackerPanel(selectedSatellite, selected.position, now, headerHeight);
        if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
            tuningOpen = !tuningOpen;
        }
        ui::DrawCrtTuningPanel(crtSettings, tuningOpen, headerHeight);
        ui::DrawPassPanel(selectedSatellite, selected.nextPass, observer, now, headerHeight);
        ui::DrawGroundTrackPanel(roster, observer, landMesh, now);
        ui::DrawStarMapPanel(visibleStars, visibleConstellationLines, showConstellationLines,
                            showStarLabels, starMapTime, now);
        ui::DrawEventLogPanel(selected.eventLog);
        ui::DrawIncomingTransmissionPanel(transmissionLog, now);
        ui::DrawRelayQueuePanel(carrierPing, relayQueue, now);
        if (ui::DrawLunarAlignmentPanel(lunarPhase, lunarJulianDate, nextNewMoonJd, nextFullMoonJd,
                                        lunarRefreshedAt, observer.latitude)) {
            refreshLunarSnapshot(now);
        }
        ui::DrawOperatingRulesPanel(operatingRules);

        // A zone picked from the header's ZONE list. The location follows the zone, as the zone
        // follows the location: the observer moves to the zone's principal city (see
        // app::TimeZoneLocation) -- unless the zone has no one place, like UTC, in which case
        // only the display changes. Acted on here, after every panel has drawn this frame, for
        // the same reason as the LOCATION panel below.
        if (pickedZone && app::SetDisplayTimeZone(*pickedZone)) {
            transmissionLog.Add(now, "TIME ZONE SET: " + app::DisplayTimeZone());
            if (const std::optional<core::Geodetic> city = app::TimeZoneLocation(*pickedZone)) {
                relocate(*city, now, true);
                locationPanel.placeName = app::TimeZonePlaceName(
                    *pickedZone == app::kLocalTimeZone ? app::SystemTimeZoneName() : *pickedZone);
                saveLocation("ZONE CHANGED, MOVED TO ITS MAIN CITY.");
            } else {
                saveLocation("ZONE CHANGED. NO CITY FOR IT, LOCATION KEPT.");
            }
        }

        // Acted on after every panel has drawn this frame from the old location, so the frame
        // stays consistent; everything follows the new one from the next frame on.
        switch (ui::DrawLocationPanel(locationPanel, observer, locationLookup.Busy())) {
        case ui::LocationAction::Apply:
            if (const std::optional<std::string> error =
                    app::LocationError(locationPanel.latitudeDeg, locationPanel.longitudeDeg,
                                       locationPanel.altitudeKm)) {
                locationPanel.status = *error;
                locationPanel.statusIsError = true;
            } else {
                relocate(core::GeodeticFromDegrees(locationPanel.latitudeDeg,
                                                   locationPanel.longitudeDeg,
                                                   locationPanel.altitudeKm),
                         now, false);
                locationPanel.placeName.clear();
                saveLocation("MOVED. FINDING TIME ZONE...");
            }
            break;
        case ui::LocationAction::UseMyLocation:
            locationLookup.Start(net::LocateByIp);
            locationPanel.status.clear();
            break;
        case ui::LocationAction::None:
            break;
        }
        ImGui::Render();

        // A minimised window has no pixels to draw into; skip drawing until it comes back.
        if (sceneBuffer.Resize(width, height)) {
            sceneBuffer.Bind();
            const ImVec4 background = ui::ScreenBackground();
            glClearColor(background.x, background.y, background.z, 1.0F);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            ui::Framebuffer::Unbind();
            if (haveScreenPass) {
                if (crtSettings.bloomIntensity > 0.0F) {
                    bloomChain.Build(sceneBuffer.Texture(), width, height);
                }
                screenPass.Draw(sceneBuffer.Texture(), width, height, crtSettings, bloomChain);
            } else {
                sceneBuffer.BlitToScreen();
            }
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // Free GL objects while the context still exists.
    bloomChain.Release();
    screenPass.Release();
    sceneBuffer.Resize(0, 0);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

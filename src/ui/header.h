#pragma once

#include "app/tracked_satellite.h"

#include <optional>
#include <string>

namespace ui {

// Draws the status header bar across the top of the main viewport: NODE and MODE, then the ZONE
// every time in the app is shown in, with a list to pick another. `satellite` is null if no TLE
// could be loaded, which the bar reports as NODE: OFFLINE.
//
// Picking a zone does not switch to it here: `pickedZone` is set to it, on the frame it is
// picked, and the caller switches the display (see app::SetDisplayTimeZone) and moves the
// observer to match. Picking the zone already in use sets nothing.
// Returns the bar's height in pixels so other panels can be placed below it.
float DrawHeaderBar(const app::TrackedSatellite* satellite, std::optional<std::string>& pickedZone);

} // namespace ui

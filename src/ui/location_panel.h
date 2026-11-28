#pragma once

#include "core/geodetic.h"

#include <string>

namespace ui {

// What the LOCATION panel shows and edits, kept by the caller between frames.
struct LocationPanelState {
    // The edit fields, in degrees and km; what APPLY would set.
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    double altitudeKm = 0.0;
    // Where the last USE MY LOCATION lookup put the observer, e.g. "WASHINGTON, UNITED STATES";
    // empty once a location is typed in instead, or if the lookup gave no name.
    std::string placeName;
    // A one-line result of the last action, such as "SAVED" or why it failed; empty for none.
    std::string status;
    bool statusIsError = false;
};

// Which button the operator clicked in the LOCATION panel this frame.
enum class LocationAction {
    None,
    Apply,         // use the coordinates in the edit fields
    UseMyLocation, // look up where this computer is from its IP address
};

// Draws the LOCATION panel: where the observer is now (`observer`) and the time zone times are
// shown in, then latitude, longitude and altitude fields with an APPLY button, and a USE MY
// LOCATION button that sets the location from an IP address lookup; either way, the caller then
// switches the time zone to the new location's. `lookingUp` is true while an IP lookup is out,
// which disables that button. Returns which button was clicked; acting on it is the caller's
// job.
LocationAction DrawLocationPanel(LocationPanelState& state, const core::Geodetic& observer,
                                 bool lookingUp);

} // namespace ui

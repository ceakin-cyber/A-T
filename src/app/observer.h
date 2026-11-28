#pragma once

#include "core/geodetic.h"

namespace app {

// Where the observer stands by default, for pass predictions and sky views: the Royal Observatory
// in Greenwich. The config file's observer lines, or the LOCATION panel, replace it.
inline constexpr core::Geodetic kObserver = core::GeodeticFromDegrees(51.4779, 0.0, 0.062);

} // namespace app

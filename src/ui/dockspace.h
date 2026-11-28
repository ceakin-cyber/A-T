#pragma once

namespace ui {

// Fills the area below the header bar with a dockspace, so panels can be dragged, resized and
// rearranged like a real dashboard. Every startup opens the same default layout -- two areas of
// tabbed panels side by side along the top, a strip along the bottom -- since no saved layout is
// ever loaded. Panels can still be moved between areas, or split off into new ones, for the rest
// of the session, but never left floating: one dropped anywhere but a dock goes back where it
// was docked.
void DrawDockSpace(float headerHeight);

} // namespace ui

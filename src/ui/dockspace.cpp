#include "ui/dockspace.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <unordered_map>

namespace ui {

namespace {

constexpr const char* kDockSpaceName = "MainDockSpace";

// Where each panel starts out: which of the three default areas it is docked into.
enum class Area { Left, Right, Bottom };

struct HomeDock {
    const char* window;
    Area area;
};

// Every panel in the app, in the order its tabs appear within each area. A new panel must be
// added here, by its exact window title: one missing from this list is never docked or snapped
// back, so it would float free over the dashboard.
constexpr HomeDock kHomeDocks[] = {
    {"ISS TRACKER", Area::Left},
    {"SATELLITES", Area::Left},
    {"LOCATION", Area::Left},
    {"SYSTEM STATUS", Area::Left},
    {"SIGNAL QUALITY", Area::Left},
    {"LUNAR ALIGNMENT", Area::Left},
    {"OPERATING RULES", Area::Left},
    {"NEXT PASS", Area::Right},
    {"GROUND TRACK", Area::Right},
    {"STAR MAP", Area::Right},
    {"CRT TUNING (F2)", Area::Right},
    {"EVENT LOG", Area::Bottom},
    {"INCOMING TRANSMISSION", Area::Bottom},
    {"RELAY QUEUE", Area::Bottom},
};

// The three default areas' dock node ids, from when the layout was built.
struct AreaIds {
    ImGuiID left = 0;
    ImGuiID right = 0;
    ImGuiID bottom = 0;

    ImGuiID For(Area area) const {
        switch (area) {
        case Area::Left:
            return left;
        case Area::Right:
            return right;
        case Area::Bottom:
            return bottom;
        }
        return left;
    }
};

// Splits the dockspace into the default layout -- two panels side by side along the top, a strip
// along the bottom -- and docks every panel into its home area.
AreaIds BuildDefaultLayout(ImGuiID dockSpaceId, const ImGuiViewport* viewport) {
    ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_PassthruCentralNode);
    ImGui::DockBuilderSetNodeSize(dockSpaceId, viewport->Size);

    AreaIds areas;
    ImGuiID top = 0;
    ImGui::DockBuilderSplitNode(dockSpaceId, ImGuiDir_Down, 0.3F, &areas.bottom, &top);
    ImGui::DockBuilderSplitNode(top, ImGuiDir_Left, 0.5F, &areas.left, &areas.right);
    for (const HomeDock& home : kHomeDocks) {
        ImGui::DockBuilderDockWindow(home.window, areas.For(home.area));
    }
    ImGui::DockBuilderFinish(dockSpaceId);
    return areas;
}

// Any leaf node still in the dockspace: somewhere to put a panel when both the node it was last
// in and its home area have gone (both can, once the user drags everything out of them).
ImGuiID AnyLeaf(ImGuiID dockSpaceId) {
    ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockSpaceId);
    while (node != nullptr && !node->IsLeafNode()) {
        node = node->ChildNodes[0] != nullptr ? node->ChildNodes[0] : node->ChildNodes[1];
    }
    return node != nullptr ? node->ID : dockSpaceId;
}

// How many frames a panel must sit floating, with the mouse released, before it is put back.
// Dropping a panel onto a dock takes effect a frame after the mouse is released, so a panel on
// its way into a new dock is briefly still floating; this is long enough for that to land first,
// so it is not yanked back to its old dock for a frame (a visible flicker) before moving.
constexpr int kFloatingFramesBeforeSnapBack = 3;

// Puts back any panel that has been left floating. A panel can still be dragged anywhere in the
// dockspace -- onto another area's tabs, or to split an area -- but one let go of anywhere else
// (which would leave it floating free over the dashboard) goes back where it was last docked, or
// failing that its home area. Nothing is touched while a mouse button is held, so a panel being
// dragged is not snatched back mid-drag.
void KeepPanelsDocked(ImGuiID dockSpaceId, const AreaIds& areas) {
    static std::unordered_map<std::string, ImGuiID> lastDocked;
    static std::unordered_map<std::string, int> floatingFrames;
    const bool dragging = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    for (const HomeDock& home : kHomeDocks) {
        ImGuiWindow* window = ImGui::FindWindowByName(home.window);
        if (window == nullptr || !window->WasActive) {
            continue; // not open (CRT TUNING, until F2), or not created yet
        }
        if (window->DockIsActive && window->DockId != 0) {
            lastDocked[home.window] = window->DockId;
            floatingFrames[home.window] = 0;
            continue;
        }
        if (dragging) {
            floatingFrames[home.window] = 0;
            continue;
        }
        if (++floatingFrames[home.window] < kFloatingFramesBeforeSnapBack) {
            continue;
        }
        ImGuiID target = areas.For(home.area);
        if (const auto last = lastDocked.find(home.window);
            last != lastDocked.end() && ImGui::DockBuilderGetNode(last->second) != nullptr) {
            target = last->second;
        } else if (ImGui::DockBuilderGetNode(target) == nullptr) {
            target = AnyLeaf(dockSpaceId);
        }
        ImGui::DockBuilderDockWindow(home.window, target);
    }
}

} // namespace

void DrawDockSpace(float headerHeight) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + headerHeight));
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, viewport->Size.y - headerHeight));
    ImGui::SetNextWindowViewport(viewport->ID);

    // An invisible host window that exists only to carry the dockspace; its own border, padding
    // and title bar would otherwise show through.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    constexpr ImGuiWindowFlags kHostFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDocking;
    ImGui::Begin("##DockSpaceHost", nullptr, kHostFlags);
    ImGui::PopStyleVar(3);

    // No layout is ever loaded from disk (see main.cpp: imgui.ini is switched off), so this runs
    // once at every startup and the dashboard always opens the same way.
    static AreaIds areas;
    const ImGuiID dockSpaceId = ImGui::GetID(kDockSpaceName);
    if (ImGui::DockBuilderGetNode(dockSpaceId) == nullptr) {
        areas = BuildDefaultLayout(dockSpaceId, viewport);
    }

    // Passthru: where no panel covers the dockspace, the background (and the CRT effects over
    // it) still show through, instead of the dockspace painting its own flat fill.
    ImGui::DockSpace(dockSpaceId, ImVec2(0.0F, 0.0F), ImGuiDockNodeFlags_PassthruCentralNode);
    ImGui::End();

    KeepPanelsDocked(dockSpaceId, areas);
}

} // namespace ui

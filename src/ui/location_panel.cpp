#include "ui/location_panel.h"

#include "app/format.h"
#include "app/time_zone.h"
#include "ui/rows.h"
#include "ui/style.h"

#include <chrono>
#include <cstdio>
#include <imgui.h>

namespace ui {

namespace {

// One labelled number field, in the same label column as every LabelValueRow.
void NumberFieldRow(const char* label, const char* id, double& value, const char* format) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", label);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::InputDouble(id, &value, 0.0, 0.0, format);
}

} // namespace

LocationAction DrawLocationPanel(LocationPanelState& state, const core::Geodetic& observer,
                                 bool lookingUp) {
    // Docked into the dashboard's dockspace by default (see ui::DrawDockSpace); this position is
    // only used the first time the window ever appears, before it has a dock to fall into.
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + 20.0F, viewport->Pos.y + 20.0F),
                            ImGuiCond_FirstUseEver);

    LocationAction action = LocationAction::None;
    if (ImGui::Begin("LOCATION", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::BeginTable("##current", 2, ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, kLabelColumnWidth);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthFixed, 260.0F);
            LabelValueRow("SITE", app::FormatLatitude(observer.latitude) + "  " +
                                      app::FormatLongitude(observer.longitude));
            char altitude[32];
            std::snprintf(altitude, sizeof altitude, "%.3f KM", observer.altitudeKm);
            LabelValueRow("ALTITUDE", altitude);
            if (!state.placeName.empty()) {
                LabelValueRow("PLACE", state.placeName);
            }
            LabelValueRow("ZONE",
                          app::DisplayTimeZone() + " (" +
                              app::DisplayTimeZoneAbbreviation(std::chrono::system_clock::now()) +
                              ")");
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::BeginTable("##edit", 2, ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, kLabelColumnWidth);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthFixed, 160.0F);
            NumberFieldRow("LAT (DEG N)", "##lat", state.latitudeDeg, "%.4f");
            NumberFieldRow("LON (DEG E)", "##lon", state.longitudeDeg, "%.4f");
            NumberFieldRow("ALT (KM)", "##alt", state.altitudeKm, "%.3f");
            ImGui::EndTable();
        }

        if (ImGui::Button("APPLY")) {
            action = LocationAction::Apply;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(lookingUp);
        if (ImGui::Button(lookingUp ? "LOOKING UP..." : "USE MY LOCATION")) {
            action = LocationAction::UseMyLocation;
        }
        ImGui::EndDisabled();

        if (!state.status.empty()) {
            if (state.statusIsError) {
                ImGui::TextColored(CriticalColor(), "%s", state.status.c_str());
            } else {
                ImGui::TextUnformatted(state.status.c_str());
            }
        }
        ImGui::Spacing();
        ImGui::TextDisabled("WEST AND SOUTH ARE NEGATIVE.");
        ImGui::TextDisabled("USE MY LOCATION FINDS YOUR NEAREST CITY FROM");
        ImGui::TextDisabled("YOUR IP ADDRESS, VIA IPWHO.IS.");
        ImGui::TextDisabled("THE TIME ZONE FOLLOWS THE LOCATION (LOOKED UP");
        ImGui::TextDisabled("VIA OPEN-METEO, OR APPROXIMATED IF OFFLINE).");
        ImGui::TextDisabled("CHANGES ARE SAVED TO THE CONFIG FILE.");
    }
    ImGui::End();
    return action;
}

} // namespace ui

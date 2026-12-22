// ============================================================================
// hud/settings/settings_tab_ideal_lap.cpp
// Tab renderer for Ideal Lap HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../ideal_lap_hud.h"

// Static member function of SettingsHud - inherits friend access to IdealLapHud
BaseHud* SettingsHud::renderTabIdealLap(SettingsLayoutContext& ctx) {
    IdealLapHud* hud = ctx.parent->getIdealLapHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("ideal_lap");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));

    ctx.beginToggles(2);
    // Sector rows (S1, S2, S3)
    ctx.addToggleControl(TR("Sector times"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, IdealLapHud::ROW_SECTORS, hud), true, "ideal_lap.sectors");

    // Lap rows (Last, Best, Ideal)
    ctx.addToggleControl(TR("Lap times"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, IdealLapHud::ROW_LAPS, hud), true, "ideal_lap.laps");
    ctx.endColumns();

    return hud;
}

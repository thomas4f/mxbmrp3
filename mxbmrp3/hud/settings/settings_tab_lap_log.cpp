// ============================================================================
// hud/settings/settings_tab_lap_log.cpp
// Tab renderer for Lap Log HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../lap_log_hud.h"

// Static member function of SettingsHud - inherits friend access to LapLogHud
BaseHud* SettingsHud::renderTabLapLog(SettingsLayoutContext& ctx) {
    LapLogHud* hud = ctx.parent->getLapLogHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("lap_log");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    // Row count
    char rowCountValue[8];
    snprintf(rowCountValue, sizeof(rowCountValue), "%d", hud->m_maxDisplayLaps);
    ctx.addSteppedControl(TR("Laps to show"), rowCountValue,
        SettingsHud::SteppedControl::intRange(&hud->m_maxDisplayLaps, 1,
            LapLogHud::MIN_DISPLAY_LAPS, LapLogHud::MAX_DISPLAY_LAPS, hud),
        hud, true, false, "lap_log.rows");

    // Display order
    const char* orderValue = (hud->m_displayOrder == LapLogHud::DisplayOrder::OLDEST_FIRST)
        ? TR("Oldest") : TR("Newest");
    static const char* const kOrderNames[] = { N_("Oldest"), N_("Newest") };   // OLDEST_FIRST, NEWEST_FIRST
    ctx.addCycleControl(TR("Display order"), orderValue,
        SettingsHud::CycleControl::enumMember(hud, &LapLogHud::m_displayOrder, 2, hud, kOrderNames),
        hud, true, false, "lap_log.order");

    // How long the gap row holds the official gap after a split or the line
    ctx.addFreezeControl(TR("Gap freeze"), &hud->m_freezeDurationMs, true, hud, true, "lap_log.freeze", true);

    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));

    ctx.beginToggles(3);
    // Column headers toggle
    ctx.addToggleControl(TR("Column headers"),
        SettingsHud::CycleControl::boolMember(&hud->m_bShowHeaders, hud),
        true, "lap_log.headers");

    // Sector times toggle
    ctx.addToggleControl(TR("Sector times"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, LapLogHud::COL_SECTORS, hud), true, "lap_log.col_sectors");

    // Gap row toggle
    ctx.addToggleControl(TR("Live gap row"),
        SettingsHud::CycleControl::boolMember(&hud->m_showGapRow, hud),
        true, "lap_log.gap_row");
    ctx.endColumns();

    // Which lap the gap row measures against (its own setting, not the Gap Bar's):
    // after the row it qualifies, as on the Gap Bar tab
    ctx.addReferenceControl(TR("Gap reference"), &hud->m_gapReferenceDefault, &hud->m_gapReference, hud,
        "lap_log.reference");

    return hud;
}

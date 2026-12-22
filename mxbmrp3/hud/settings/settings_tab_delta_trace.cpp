// ============================================================================
// hud/settings/settings_tab_delta_trace.cpp
// Tab renderer for Delta Trace HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../delta_trace_hud.h"
#include "../../core/hud_manager.h"

// Static member function of SettingsHud - inherits friend access to DeltaTraceHud
BaseHud* SettingsHud::renderTabDeltaTrace(SettingsLayoutContext& ctx) {
    DeltaTraceHud* hud = &HudManager::getInstance().getDeltaTraceHud();

    ctx.addTabTooltip("delta_trace");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);

    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));
    {
        char rowsBuf[8];
        snprintf(rowsBuf, sizeof(rowsBuf), "%d", hud->m_graphRows);
        ctx.addSteppedControl(TR("Graph height"), rowsBuf,
            SettingsHud::SteppedControl::intRange(&hud->m_graphRows, 1,
                DeltaTraceHud::MIN_GRAPH_ROWS, DeltaTraceHud::MAX_GRAPH_ROWS, hud),
            hud, true, false, "delta_trace.graph_rows");
    }

    // === CONTENT SECTION ===
    // Reference names as the Gap Bar and the Map's Lap delta spell them.
    ctx.addSectionHeading(TR("Content"));
    // Peaks: where the lap was furthest ahead and furthest behind.
    ctx.addToggleControl(TR("Peaks"), SettingsHud::CycleControl::boolMember(&hud->m_showPeaks, hud), true,
        "delta_trace.peaks");

    ctx.addReferenceControl(TR("Gap reference"), &hud->m_referenceDefault, &hud->m_reference, hud,
        "delta_trace.reference");

    return hud;
}

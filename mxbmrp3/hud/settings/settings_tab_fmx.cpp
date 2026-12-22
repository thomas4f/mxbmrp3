// ============================================================================
// hud/settings/settings_tab_fmx.cpp
// Tab renderer for FMX (Freestyle Motocross) HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../fmx_hud.h"
#include "../../core/fmx_manager.h"
#include "../../core/settings_manager.h"

// Static member function of SettingsHud - inherits friend access to FmxHud
BaseHud* SettingsHud::renderTabFmx(SettingsLayoutContext& ctx) {
    FmxHud* hud = ctx.parent->getFmxHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("fmx");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));

    // Trick stats only relevant when trick stack is enabled
    const int trickRows = hud->m_maxChainDisplayRows;
    const bool trickStackEnabled = trickRows > 0;
    ctx.beginToggles(3);
    ctx.addToggleControl(TR("Trick stats"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, FmxHud::ROW_TRICK_STATS, hud), trickStackEnabled, "fmx.row_trick_stats");

    ctx.addToggleControl(TR("Combo arc & score"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, FmxHud::ROW_COMBO_ARC, hud), true, "fmx.row_combo_arc");

    ctx.addToggleControl(TR("Rotation arcs"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, FmxHud::ROW_ARCS, hud), true, "fmx.row_arcs");
    ctx.endColumns();

    // Trick stack: cycle Off, 1, 2, ..., 10
    char rowsValue[8];
    if (trickRows == 0) {
        snprintf(rowsValue, sizeof(rowsValue), "%s", TR("Off"));
    } else {
        snprintf(rowsValue, sizeof(rowsValue), "%d", trickRows);
    }
    // Whole steps over [0, 10]; 0 = Off.
    ctx.addSteppedControl(TR("Trick stack"), rowsValue,
        SettingsHud::SteppedControl::intRange(&hud->m_maxChainDisplayRows, 1, 0, 10, hud),
        hud, true, trickRows == 0, "fmx.chain_rows");

    // === DEVELOPER SECTION (only visible in developer mode) ===
    if (SettingsManager::getInstance().isDeveloperMode()) {
        ctx.addSectionHeading(TR("Developer"));

        ctx.beginToggles(2);
        ctx.addToggleControl(TR("Log telemetry"),
            SettingsHud::CycleControl::onOff([hud]() { return hud->m_showDebugLogging; }, [hud](bool on) {
                hud->m_showDebugLogging = on;
                FmxManager::getInstance().setLoggingEnabled(on);
            }, hud),
            true, "fmx.debug_logging");

        ctx.addToggleControl(TR("Debug values"),
            SettingsHud::CycleControl::bits(&hud->m_enabledRows, FmxHud::ROW_DEBUG_VALUES, hud), true, "fmx.row_debug_values");
        ctx.endColumns();
    }

    return hud;
}

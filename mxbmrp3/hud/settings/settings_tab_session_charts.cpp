// ============================================================================
// hud/settings/settings_tab_session_charts.cpp
// Tab renderer for the Session Charts HUD settings.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../session_charts_hud.h"
#include <algorithm>
#include <cstdio>

static const char* getColorModeName(SessionChartsHud::RiderColorMode mode) {
    switch (mode) {
        case SessionChartsHud::RiderColorMode::POSITION_PALETTE: return TR("Palette");
        case SessionChartsHud::RiderColorMode::BRAND:            return TR("Brand");
        default: return TR("Unknown");
    }
}

// Note: the Session Charts tab has no tab-specific click handler anymore -
// Rows to show / Top positions are data-driven STEPPED controls and Colors is
// a data-driven CYCLE control (registered in renderTabSessionCharts); the rest
// uses the common handlers.

// Static member of SettingsHud - inherits friend access to SessionChartsHud.
BaseHud* SettingsHud::renderTabSessionCharts(SettingsLayoutContext& ctx) {
    SessionChartsHud* hud = ctx.parent->getSessionChartsHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("session_charts");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === CHARTS SECTION === (independent checkboxes; any combination stacks vertically)
    ctx.addSectionHeading(TR("Charts"));
    ctx.beginToggles(4);
    ctx.addToggleControl(TR("Lap chart"),
        SettingsHud::CycleControl::bits(&hud->m_enabledCharts, SessionChartsHud::CHART_LAP, hud), true, "session_charts.chart_lap");
    ctx.addToggleControl(TR("Race trace"),
        SettingsHud::CycleControl::bits(&hud->m_enabledCharts, SessionChartsHud::CHART_TRACE, hud), true, "session_charts.chart_trace");
    ctx.addToggleControl(TR("Gap"),
        SettingsHud::CycleControl::bits(&hud->m_enabledCharts, SessionChartsHud::CHART_GAP, hud), true, "session_charts.chart_gap");
    ctx.addToggleControl(TR("Pace"),
        SettingsHud::CycleControl::bits(&hud->m_enabledCharts, SessionChartsHud::CHART_PACE, hud), true, "session_charts.chart_pace");
    // === LAYOUT SECTION ===
    ctx.endColumns();

    ctx.addSectionHeading(TR("Layout"));
    ctx.beginColumns(2, 4);

    // Rider line colours
    SettingsHud::CycleControl colors = SettingsHud::CycleControl::enumMember(hud, &SessionChartsHud::m_riderColorMode,
        static_cast<int>(SessionChartsHud::RiderColorMode::COLOR_MODE_COUNT), hud);
    colors.nameOf = [](int i) {
        return std::string(getColorModeName(static_cast<SessionChartsHud::RiderColorMode>(i)));
    };
    ctx.addCycleControl(TR("Colors"), getColorModeName(hud->m_riderColorMode), colors,
        hud, true, false, "session_charts.colors");

    // Total rider lines (top-N + player window). Order matches the Standings HUD:
    // Rows to show first, then the Top positions pinned within it.
    // Both are whole-number sliders. postStep keeps the pinned top-N no larger
    // than the total rows drawn.
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", hud->m_displayRowCount);
    SettingsHud::SteppedControl rowsControl = SettingsHud::SteppedControl::intRange(
        &hud->m_displayRowCount, 1,
        SessionChartsHud::MIN_ROW_COUNT, SessionChartsHud::MAX_ROW_COUNT, hud);
    rowsControl.postStep = [hud]() {
        hud->m_topPositionsCount = std::min(hud->m_topPositionsCount, hud->m_displayRowCount);
    };
    ctx.addSteppedControl(TR("Rows to show"), buf, rowsControl,
        hud, true, false, "session_charts.rows");

    // Top-N pinned leaders (label harmonized with the Standings HUD). The upper
    // bound tracks the rows drawn; it's re-resolved on every rebuild, and the
    // Rows control above re-clamps this value whenever it shrinks.
    snprintf(buf, sizeof(buf), "%d", hud->m_topPositionsCount);
    ctx.addSteppedControl(TR("Top positions"), buf,
        SettingsHud::SteppedControl::intRange(&hud->m_topPositionsCount, 1,
            SessionChartsHud::MIN_TOP_COUNT,
            std::min(SessionChartsHud::MAX_TOP_COUNT, hud->m_displayRowCount), hud),
        hud, true, false, "session_charts.top_n");

    // Panel HEIGHT, in text rows. The knob the SessionCharts HUD was missing:
    // its graph was a fixed line count, so the panel could only be resized by the
    // scale slider, which moves the fonts too. One row is lineHeightNormal, so every
    // value keeps the panel a whole number of grid cells tall.
    {
        char rowsBuf[8];
        snprintf(rowsBuf, sizeof(rowsBuf), "%d", hud->m_graphRows);
        ctx.addSteppedControl(TR("Chart height"), rowsBuf,
            SettingsHud::SteppedControl::intRange(&hud->m_graphRows, 1,
                SessionChartsHud::MIN_GRAPH_ROWS, SessionChartsHud::MAX_GRAPH_ROWS, hud),
            hud, true, false, "session_charts.graph_rows");
    }

    // === CONTENT SECTION ===
    ctx.endColumns();

    ctx.addSectionHeading(TR("Content"));
    ctx.beginToggles(7);

    ctx.addToggleControl(TR("Grid lines"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, SessionChartsHud::ELEM_GRID, hud), true, "session_charts.grid");
    ctx.addToggleControl(TR("Axis labels"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, SessionChartsHud::ELEM_AXIS_LABELS, hud), true, "session_charts.axis_labels");
    ctx.addToggleControl(TR("Line labels"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, SessionChartsHud::ELEM_LEGEND, hud), true, "session_charts.legend");
    ctx.addToggleControl(TR("Reference line"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, SessionChartsHud::ELEM_ZERO_LINE, hud), true, "session_charts.zero_line");
    ctx.addToggleControl(TR("Lap dots"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, SessionChartsHud::ELEM_DOTS, hud), true, "session_charts.dots");
    ctx.addToggleControl(TR("Filter outliers"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, SessionChartsHud::ELEM_FILTER_OUTLIERS, hud), true, "session_charts.filter_outliers");
    ctx.addToggleControl(TR("Sector points"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, SessionChartsHud::ELEM_SECTOR_POINTS, hud), true, "session_charts.sector_points");
    ctx.endColumns();

    return hud;
}

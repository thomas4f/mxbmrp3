// ============================================================================
// hud/settings/settings_tab_stats.cpp
// Tab renderer for Stats HUD settings — displays overall stats inline
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../stats_hud.h"
#include "../speed_widget.h"
#include "../../core/stats_manager.h"
#include "../../core/plugin_utils.h"
#include "../../core/color_config.h"
#include "../../core/font_config.h"

#include <cstdio>
#include <cmath>

// Static member function of SettingsHud - handles click events for Stats tab
bool SettingsHud::handleClickTabStats(const ClickRegion& region) {
    StatsHud* hud = dynamic_cast<StatsHud*>(region.targetHud);
    if (!hud) hud = m_statsHud;
    if (!hud) return false;

    switch (region.type) {
        // Show mode is a data-driven CYCLE control now - registered in
        // renderTabStats via ctx.addCycleControl (its auto-show latch resets are
        // the descriptor's postStep).

        case ClickRegion::STATS_SHOW_LAP_TOGGLE: {
            hud->m_showLap = !hud->m_showLap;
            hud->setDataDirty();
            setDataDirty();
            return true;
        }
        case ClickRegion::STATS_SHOW_SESSION_TOGGLE: {
            hud->m_showSession = !hud->m_showSession;
            hud->setDataDirty();
            setDataDirty();
            return true;
        }
        case ClickRegion::STATS_SHOW_ALLTIME_TOGGLE: {
            hud->m_showAllTime = !hud->m_showAllTime;
            hud->setDataDirty();
            setDataDirty();
            return true;
        }
        default:
            return false;
    }
}


// Static member function of SettingsHud - inherits friend access to StatsHud
BaseHud* SettingsHud::renderTabStats(SettingsLayoutContext& ctx) {
    StatsHud* hud = ctx.parent->getStatsHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("stats");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    // Visibility mode. postStep resets the transient auto-show latches on any
    // mode change (exactly what the old dedicated handlers did); arrows had no
    // per-type tooltip fallback, so keep the tooltip on the row region only.
    const char* visModeName = StatsHud::getVisibilityModeName(hud->m_visibilityMode);
    {
        SettingsHud::CycleControl visCycle = SettingsHud::CycleControl::enumMember(
            hud, &StatsHud::m_visibilityMode,
            static_cast<int>(StatsHud::VisibilityMode::COUNT), hud);
        visCycle.postStep = [hud]() {
            hud->m_finishAutoShown = false;
            hud->m_wasInPits = false;
        };
        ctx.addCycleControl(TR("Show mode"), visModeName, visCycle,
            hud, true, false, "stats.visibility_mode", /*tooltipOnArrows=*/false);
    }

    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));
    ctx.beginColumns(2, 3);   // side by side (beginColumns)

    // Column toggles
    ctx.addToggleControl(TR("Last lap"), hud->m_showLap,
        SettingsHud::ClickRegion::STATS_SHOW_LAP_TOGGLE,
        hud, nullptr, 0, true, "stats.show_lap");

    ctx.addToggleControl(TR("Session"), hud->m_showSession,
        SettingsHud::ClickRegion::STATS_SHOW_SESSION_TOGGLE,
        hud, nullptr, 0, true, "stats.show_session");

    ctx.addToggleControl(TR("All-time"), hud->m_showAllTime,
        SettingsHud::ClickRegion::STATS_SHOW_ALLTIME_TOGGLE,
        hud, nullptr, 0, true, "stats.show_alltime");

    ctx.endColumns();

    // Colors and fonts
    ColorConfig& colors = ColorConfig::getInstance();

    const StatsManager& stats = StatsManager::getInstance();

    // ============================================================
    // Overall Stats
    // ============================================================
    ctx.addSectionHeading(TR("Overall"));

    const GlobalStats global = stats.getGlobalStats();
    // Two columns of read-only figures: short labels, short values.
    ctx.beginColumns(2, 11);

    // A read-only stat: label at labelX, value in the CONTROL column, so these rows
    // line up with every other tab's cyclers -- and in their colours too (secondary
    // label, primary value).
    auto addGlobalRow = [&](const char* label, const char* value) {
        ctx.addLabelValueRow(label, colors.getSecondary(), value, colors.getPrimary());
    };

    char valueBuf[32];

    snprintf(valueBuf, sizeof(valueBuf), "%d", global.raceCount);
    addGlobalRow(TR("Races"), valueBuf);

    snprintf(valueBuf, sizeof(valueBuf), "%d / %d / %d",
        global.firstPositions, global.secondPositions, global.thirdPositions);
    addGlobalRow(TR("Podiums (1/2/3)"), valueBuf);

    snprintf(valueBuf, sizeof(valueBuf), "%d", global.fastestLapCount);
    addGlobalRow(TR("Fastest laps"), valueBuf);

    int globalPenalties = stats.getGlobalTotalPenalties();
    snprintf(valueBuf, sizeof(valueBuf), "%d", globalPenalties);
    addGlobalRow(TR("Penalties"), valueBuf);

    int64_t globalPenTimeMs = stats.getGlobalTotalPenaltyTimeMs();
    if (globalPenTimeMs > 0) {
        snprintf(valueBuf, sizeof(valueBuf), "%llds", (long long)(globalPenTimeMs + 500) / 1000);
    } else {
        snprintf(valueBuf, sizeof(valueBuf), "%s", PluginConstants::Placeholders::GENERIC);
    }
    addGlobalRow(TR("Pen. time"), valueBuf);

    int globalLaps = stats.getGlobalTotalLaps();
    snprintf(valueBuf, sizeof(valueBuf), "%d", globalLaps);
    addGlobalRow(TR("Laps"), valueBuf);

    int64_t globalTimeMs = stats.getGlobalTotalTimeMs();
    PluginUtils::formatDuration(globalTimeMs, valueBuf, sizeof(valueBuf));
    addGlobalRow(TR("Ride time"), valueBuf);

    double totalDist = stats.getTotalOdometer();
    char distBuf[32];
    // In miles when the Speed unit is mph, as the Stats HUD and the Speedo's odometer.
    const SpeedWidget* speedWidget = ctx.parent->getSpeedWidget();
    const bool miles = speedWidget && speedWidget->getSpeedUnit() == SpeedWidget::SpeedUnit::MPH;
    PluginUtils::formatDistance(totalDist, distBuf, sizeof(distBuf), miles);
    addGlobalRow(TR("Distance"), distBuf);

    int globalCrashes = stats.getGlobalTotalCrashes();
    snprintf(valueBuf, sizeof(valueBuf), "%d", globalCrashes);
    addGlobalRow(TR("Crashes"), valueBuf);

    int globalShifts = stats.getGlobalTotalGearShifts();
    snprintf(valueBuf, sizeof(valueBuf), "%d", globalShifts);
    addGlobalRow(TR("Shifts"), valueBuf);

    snprintf(valueBuf, sizeof(valueBuf), "%d", global.breakoutHighScore);
    addGlobalRow(TR("Breakout score"), valueBuf);
    ctx.endColumns();

    return hud;
}

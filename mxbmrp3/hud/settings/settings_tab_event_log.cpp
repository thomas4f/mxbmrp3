// ============================================================================
// hud/settings/settings_tab_event_log.cpp
// Tab renderer and click handler for Event Log HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../radar_hud.h"
#include "../event_log_hud.h"
#include "../../game/game_config.h"

// Static member function of SettingsHud - inherits friend access to EventLogHud
BaseHud* SettingsHud::renderTabEventLog(SettingsLayoutContext& ctx) {
    EventLogHud* hud = ctx.parent->getEventLogHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("event_log");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));
    ctx.addToggleControl(TR("Show icons"),
        SettingsHud::CycleControl::boolMember(&hud->m_showIcons, hud),
        true, "event_log.icons");
    ctx.beginColumns(2, 5);   // side by side (beginColumns)

    // Display mode: Off / Always / Auto-hide (matches RadarHud's "Show mode" wording)
    static const char* const kModes[] = { N_("Off"), N_("Always"), N_("Auto-hide") };
    const char* modeStr = cycleName(kModes, static_cast<int>(hud->m_displayMode));
    const bool isOff = (hud->m_displayMode == EventLogHud::DisplayMode::OFF);
    ctx.addCycleControl(TR("Show mode"), modeStr,
        SettingsHud::CycleControl::enumMember(hud, &EventLogHud::m_displayMode, 3, hud, kModes),
        hud, true, isOff, "event_log.display_mode");

    // Auto-hide duration (only meaningful in auto-hide mode)
    bool autoHideEnabled = (hud->m_displayMode == EventLogHud::DisplayMode::AUTO_HIDE);
    char durationValue[16];
    snprintf(durationValue, sizeof(durationValue), "%ds", hud->m_autoHideDurationMs / 1000);
    ctx.addSteppedControl(TR("Duration"), durationValue,
        SettingsHud::SteppedControl::intRange(&hud->m_autoHideDurationMs,
            EventLogHud::AUTO_HIDE_STEP_MS, EventLogHud::MIN_AUTO_HIDE_MS,
            EventLogHud::MAX_AUTO_HIDE_MS, hud),
        hud, autoHideEnabled, false, "event_log.duration");

    // Display order: Newest / Oldest
    const char* orderStr = (hud->m_displayOrder == EventLogHud::DisplayOrder::NEWEST_FIRST)
        ? TR("Newest") : TR("Oldest");
    static const char* const kOrderNames[] = { N_("Oldest"), N_("Newest") };   // OLDEST_FIRST, NEWEST_FIRST
    ctx.addCycleControl(TR("Display order"), orderStr,
        SettingsHud::CycleControl::enumMember(hud, &EventLogHud::m_displayOrder, 2, hud, kOrderNames),
        hud, true, false, "event_log.order");

    // Events to show
    char rowCountValue[8];
    snprintf(rowCountValue, sizeof(rowCountValue), "%d", hud->m_maxDisplayEvents);
    ctx.addSteppedControl(TR("Events to show"), rowCountValue,
        SettingsHud::SteppedControl::intRange(&hud->m_maxDisplayEvents, 1,
            EventLogHud::MIN_DISPLAY_EVENTS, EventLogHud::MAX_DISPLAY_EVENTS, hud),
        hud, true, false, "event_log.max_events");

    // Timestamp mode: Off / Session / Clock
    static const char* const kStamps[] = { N_("Off"), N_("Session"), N_("Clock") };
    const char* timestampStr = cycleName(kStamps, static_cast<int>(hud->m_timestampMode));
    const bool tsOff = (hud->m_timestampMode == EventLogHud::TimestampMode::OFF);
    ctx.addCycleControl(TR("Timestamp"), timestampStr,
        SettingsHud::CycleControl::enumMember(hud, &EventLogHud::m_timestampMode, 3, hud, kStamps),
        hud, true, tsOff, "event_log.timestamp");
    // === EVENTS SECTION ===
    // Group related events into single toggles to keep the UI concise.
    // A grouped toggle switches all its bits together (CycleControl::bits).
    ctx.endColumns();

    ctx.addSectionHeading(TR("Events"));
    ctx.beginToggles(12 + GAME_HAS_ACHIEVEMENTS);   // the Achievements row is MX Bikes only

    // Session: started + state changes
    constexpr uint32_t SESSION_GROUP = EVENT_SESSION_STARTED | EVENT_SESSION_STATE;
    ctx.addToggleControl(TR("Session"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, SESSION_GROUP, hud), true, "event_log.session");

    // Fastest lap
    ctx.addToggleControl(TR("Fastest lap"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_FASTEST_LAP, hud), true, "event_log.fastest_lap");

    // Your own personal bests (local player only)
    ctx.addToggleControl(TR("Session PB"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_SESSION_PB, hud), true, "event_log.session_pb");

    ctx.addToggleControl(TR("All-time PB"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_ALLTIME_PB, hud), true, "event_log.alltime_pb");

#if GAME_HAS_ACHIEVEMENTS
    // Your own achievements, as each tier is earned (MX Bikes only)
    ctx.addToggleControl(TR("Achievements"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_ACHIEVEMENT, hud), true, "event_log.achievement");
#endif

    // Penalties: penalty + penalty cleared
    constexpr uint32_t PENALTY_GROUP = EVENT_PENALTY | EVENT_PENALTY_CLEAR;
    ctx.addToggleControl(TR("Penalties"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, PENALTY_GROUP, hud), true, "event_log.penalties");

    // Rider out: retired + DSQ + DNS
    constexpr uint32_t RIDER_OUT_GROUP = EVENT_RIDER_RETIRED | EVENT_RIDER_DSQ | EVENT_RIDER_DNS;
    ctx.addToggleControl(TR("RET/DSQ/DNS"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, RIDER_OUT_GROUP, hud), true, "event_log.rider_out");

    // Overtime
    ctx.addToggleControl(TR("Time expired"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_OVERTIME, hud), true, "event_log.overtime");

    // Final lap
    ctx.addToggleControl(TR("Final lap"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_FINAL_LAP, hud), true, "event_log.final_lap");

    // Finished
    ctx.addToggleControl(TR("Finished"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_RIDER_FINISHED, hud), true, "event_log.finished");

    // Leader change (race only)
    ctx.addToggleControl(TR("Leader change"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_LEADER_CHANGE, hud), true, "event_log.leader_change");

    // Pit activity: entry + exit
    constexpr uint32_t PIT_GROUP = EVENT_PIT_ENTRY | EVENT_PIT_EXIT;
    ctx.addToggleControl(TR("Pit activity"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, PIT_GROUP, hud), true, "event_log.pit");

    // Director cuts: the auto-director's shot decisions (broadcast transparency). Opt-in —
    // frequent, so off unless a broadcaster wants to see the director's logic in the feed.
    ctx.addToggleControl(TR("Director"),
        SettingsHud::CycleControl::bits(&hud->m_enabledEvents, EVENT_DIRECTOR, hud), true, "event_log.director");
    ctx.endColumns();

    return hud;
}

// ============================================================================
// hud/settings/settings_tab_notices.cpp
// Tab renderer for Notices HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../notices_hud.h"

// Note: the Notices tab has no tab-specific click handler anymore - its only
// custom control (Duration) is a data-driven STEPPED control registered below,
// and everything else (visibility/opacity/scale/checkboxes) uses the common
// handlers. Its registry row's click is null.

// Static member function of SettingsHud - inherits friend access to NoticesHud
BaseHud* SettingsHud::renderTabNotices(SettingsLayoutContext& ctx) {
    NoticesHud* hud = ctx.parent->getNoticesHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("notices");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));
    ctx.beginColumns(2, 1);   // side by side (beginColumns), like every section below

    // Duration cycle control: 1s -> 2s -> ... -> 30s (wraps)
    char durationValue[16];
    snprintf(durationValue, sizeof(durationValue), "%ds", hud->m_noticeDurationMs / 1000);
    ctx.addSteppedControl(TR("Duration"), durationValue,
        SettingsHud::SteppedControl::intRange(&hud->m_noticeDurationMs,
            NoticesHud::DURATION_STEP_MS, NoticesHud::MIN_NOTICE_DURATION_MS,
            NoticesHud::MAX_NOTICE_DURATION_MS, hud),
        hud, true, false, "notices.duration");
    ctx.endColumns();
    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Warnings & Hazards"));
    ctx.beginToggles(6);

    ctx.addToggleControl(TR("Wrong way"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_WRONG_WAY, hud), true, "notices.wrong_way");

    ctx.addToggleControl(TR("Blue flag"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_BLUE_FLAG, hud), true, "notices.blue_flag");

    ctx.addToggleControl(TR("Lapper ahead"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_LAPPING, hud), true, "notices.lapping");

    ctx.addToggleControl(TR("Default setup"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_DEFAULT_SETUP, hud), true, "notices.default_setup");

    ctx.addToggleControl(TR("Stopped rider"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_HAZARD_STATIONARY, hud), true, "notices.hazard_stationary");

    ctx.addToggleControl(TR("Wrong way rider"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_HAZARD_WRONG_WAY, hud), true, "notices.hazard_wrong_way");
    ctx.endColumns();
    ctx.addSectionHeading(TR("Race Events"));
    ctx.beginToggles(3);

    ctx.addToggleControl(TR("Overtime"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_OVERTIME, hud), true, "notices.overtime");

    ctx.addToggleControl(TR("Final lap"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_LAST_LAP, hud), true, "notices.last_lap");

    ctx.addToggleControl(TR("Finished"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_FINISHED, hud), true, "notices.finished");
    ctx.endColumns();
    ctx.addSectionHeading(TR("Personal Bests"));
    ctx.beginToggles(3);

    ctx.addToggleControl(TR("All-time PB"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_ALLTIME_PB, hud), true, "notices.alltime_pb");

    ctx.addToggleControl(TR("Fastest lap"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_FASTEST_LAP, hud), true, "notices.fastest_lap");

    ctx.addToggleControl(TR("Session PB"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_SESSION_PB, hud), true, "notices.session_pb");
    ctx.endColumns();
    ctx.addSectionHeading(TR("Media"));
    ctx.beginToggles(1);

    ctx.addToggleControl(TR("Track change"),
        SettingsHud::CycleControl::bits(&hud->m_enabledNotices, NoticesHud::NOTICE_TRACK_CHANGED, hud), true, "notices.track_changed");
    ctx.endColumns();

    return hud;
}

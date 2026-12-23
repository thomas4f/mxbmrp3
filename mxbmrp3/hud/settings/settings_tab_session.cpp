// ============================================================================
// hud/settings/settings_tab_session.cpp
// Tab renderer for Session HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../session_hud.h"
#include "../../game/game_config.h"

// Static member function of SettingsHud - inherits friend access to SessionHud
BaseHud* SettingsHud::renderTabSession(SettingsLayoutContext& ctx) {
    SessionHud* hud = ctx.parent->getSessionHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("session");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    // Icons toggle
    ctx.addToggleControl(TR("Show icons"),
        SettingsHud::CycleControl::boolMember(&hud->m_bShowIcons, hud),
        true, "session.icons");
    // === CONTENT SECTION ===
    // Order matches display order: Server (headline), Track, Format, Weather, Bike, Setup
    ctx.addSectionHeading(TR("Content"));

    ctx.beginToggles(6);
    ctx.addToggleControl(TR("Server name"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, SessionHud::ROW_SERVER, hud), true, "session.server");
    ctx.addToggleControl(TR("Track name"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, SessionHud::ROW_TRACK, hud), true, "session.track");
    ctx.addToggleControl(TR("Format & state"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, SessionHud::ROW_FORMAT, hud), true, "session.format");
    ctx.addToggleControl(TR("Weather & temp"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, SessionHud::ROW_WEATHER, hud), true, "session.weather");
    ctx.addToggleControl(TR("Bike"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, SessionHud::ROW_BIKE, hud), true, "session.bike");
    ctx.addToggleControl(TR("Setup"),
        SettingsHud::CycleControl::bits(&hud->m_enabledRows, SessionHud::ROW_SETUP, hud), true, "session.setup");
    ctx.endColumns();

    return hud;
}

// ============================================================================
// hud/settings/settings_tab_friends.cpp
// Tab renderer for Friends HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../friends_hud.h"

BaseHud* SettingsHud::renderTabFriends(SettingsLayoutContext& ctx) {
    FriendsHud* hud = ctx.parent->getFriendsHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("friends");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    ctx.addToggleControl(TR("Show myself"),
        SettingsHud::CycleControl::boolMember(&hud->m_showSelf, hud),
        true, "friends.self");

    char rowCountValue[8];
    snprintf(rowCountValue, sizeof(rowCountValue), "%d", hud->m_maxDisplayRows);
    ctx.addSteppedControl(TR("Rows to show"), rowCountValue,
        SettingsHud::SteppedControl::intRange(&hud->m_maxDisplayRows, 1,
            FriendsHud::MIN_DISPLAY_ROWS, FriendsHud::MAX_DISPLAY_ROWS, hud),
        hud, true, false, "friends.rows");

    {
        // English, in state order, translated where shown (as on every tab).
        static const char* const kShowModes[] = { N_("Always"), N_("Friends"), N_("On join") };
        static_assert(sizeof(kShowModes) / sizeof(kShowModes[0]) ==
                      static_cast<size_t>(FriendsHud::ShowMode::COUNT), "one name per show mode");
        SettingsHud::CycleControl showCycle = SettingsHud::CycleControl::enumMember(
            hud, &FriendsHud::m_showMode,
            static_cast<int>(FriendsHud::ShowMode::COUNT), hud, kShowModes);
        // Reset transient ON_JOIN state on mode change (exactly what the old
        // dedicated handler did).
        showCycle.postStep = [hud]() { hud->m_activityShowing = false; };
        ctx.addCycleControl(TR("Show mode"), cycleName(kShowModes, static_cast<int>(hud->m_showMode)),
            showCycle, hud, true, false, "friends.showmode");
    }

    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));

    ctx.beginToggles(5);
    ctx.addToggleControl(TR("Column headers"),
        SettingsHud::CycleControl::boolMember(&hud->m_bShowHeaders, hud),
        true, "friends.headers");

    ctx.addToggleControl(TR("Server"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, FriendsHud::COL_SERVER, hud), true, "friends.col_server");

    ctx.addToggleControl(TR("Track"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, FriendsHud::COL_TRACK, hud), true, "friends.col_track");

    ctx.addToggleControl(TR("Info"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, FriendsHud::COL_INFO, hud), true, "friends.col_info");

    ctx.addToggleControl(TR("Timer"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, FriendsHud::COL_TIMER, hud), true, "friends.col_timer");
    ctx.endColumns();

    return hud;
}

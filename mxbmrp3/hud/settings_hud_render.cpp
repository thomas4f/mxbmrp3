// ============================================================================
// hud/settings_hud_render.cpp
// SettingsHud::rebuildRenderData() — the settings menu's full render build: it
// lays out every tab's controls, labels, click regions and tooltips into the
// HUD's quad/string vectors (the footer button row is settings_hud_footer.cpp).
// Companion to settings_hud_input.cpp.
//
// The tab bar is a member function below, not a lambda; its two icon helpers
// are in settings_hud_tabbar.cpp, and the per-tab CONTROL code lives in
// SettingsLayoutContext.
// ============================================================================
// file-budget: 1350 the tab registry and shared render scaffolding; per-tab code is already split
#include <cmath>

#include "settings_hud.h"
#include "prestige_widget.h"
#include "ideal_lap_hud.h"
#include "lap_log_hud.h"
#include "friends_hud.h"
#include "session_charts_hud.h"
#include "standings_hud.h"
#include "performance_hud.h"
#include "pitboard_hud.h"
#include "session_hud.h"
#include "timing_hud.h"
#include "gap_bar_hud.h"
#include "notices_hud.h"
#include "records_hud.h"
#include "event_log_hud.h"
#include "map_hud.h"
#include "radar_hud.h"
#include "achievement_widget.h"
#include "spotter_widget.h"
#include "deck_hud.h"
#include "../core/stats_manager.h"
#include "settings/settings_layout.h"
#include "settings/text_wrap.h"
#include "telemetry_hud.h"
#include "rumble_hud.h"
#include "helmet_overlay_hud.h"
#include "fmx_hud.h"
#include "stats_hud.h"
#include "../diagnostics/logger.h"
#include "../core/plugin_utils.h"
#include "../core/plugin_constants.h"
#include "../core/input_manager.h"
#include "../core/plugin_manager.h"
#include "../core/settings_manager.h"
#include "../core/hud_manager.h"
#include "delta_trace_hud.h"
#include "dash_hud.h"
#include "stream_chat_hud.h"
#include "../core/profile_manager.h"
#include "dropdown_list.h"
#include "../core/update_checker.h"
#include "../core/update_downloader.h"
#include "../core/director_manager.h"
#include "../core/spotter_manager.h"
#include "../core/achievement_manager.h"
#include "../core/hotkey_manager.h"
#if GAME_HAS_DISCORD
#include "../core/discord_manager.h"
#endif
#if GAME_HAS_STEAM_FRIENDS
#include "../core/steam_friends_manager.h"
#endif
#if GAME_HAS_HTTP_SERVER
#include "../core/http_server.h"
#endif
#include "../core/tracked_riders_manager.h"
#include "../core/asset_manager.h"
#include "../core/ui_config.h"
#include "../core/layout_config.h"
#include "../core/plugin_data.h"
#include "../core/tooltip_manager.h"
#include "../handlers/draw_handler.h"
#include "settings/whats_new.h"
#include "settings/brapped_button.h"
#include <cstring>
#include <iterator>
#include <algorithm>

using namespace PluginConstants;


// ============================================================================
// Per-tab descriptor registry - the ONE place that routes everything per-tab
// (see TabDescriptor in settings_hud.h). Rows are in VISUAL ORDER: the tab-list
// render loop iterates this table directly, so a row's position here is its
// position in the tab column. Adding a tab = one Tab enum value + one row.
//
// Notes:
// - hud: backing HUD for the tab-list checkbox (its Visible) and, for gameGated
//   rows, the availability probe. Master-toggle tabs (Widgets/Rumble/Helmet/
//   Updates/Director) keep hud=null - their checkbox is special-cased in the
//   tab-list loop because they toggle managers, not a BaseHud.
// - click=null: the tab has no tab-specific handler; its regions are handled
//   by the common switch in dispatchRegion().
// - resetHud/resetExtra: see resetCurrentTab(). resetHud runs first (standard
//   keep-visibility HUD reset), then resetExtra for anything outside the
//   per-HUD snapshot.
// - The global section lists every tab. The profile section lists its tabs
//   most-used first, in ONE SCROLLING LIST (buildTabBar) that fills the card
//   to the footer -- so the sidebar never sets the panel's height and the
//   less-used tabs are a scroll away rather than a page away. The profile
//   tabs follow the usage survey's HUD adoption (MX Bikes, Oct 2026), Widgets
//   first because widgets out-adopt every HUD; Records sits beside the Gap
//   Bar. The menu opens on the first tab with news (showWhatsNew) and the
//   list scrolls to the open tab, so a tagged tab low in the list still shows.
// - Game-gated tabs (Records/FMX/Friends) are gated at RUNTIME via
//   gameGated + a null HUD pointer (the 'Disabling a Feature Per-Game'
//   pattern), so rows need no #if guards.
// ============================================================================
const SettingsHud::TabDescriptor SettingsHud::s_tabRegistry[] = {
    // tabId            name          tooltipId        hud (backing HUD getter)                                              gameGated  render                                 click                                     resetHud            resetExtra                              sectionIcon
    { TAB_SECTION_GLOBAL,   nullptr,  nullptr,         nullptr,                                                              false, nullptr,                                nullptr,                                  nullptr,            nullptr,                                nullptr, nullptr },
    { TAB_GENERAL,      N_("General"), "general",       nullptr,                                                              false, &SettingsHud::renderTabGeneral,         &SettingsHud::handleClickTabGeneral,      nullptr,            &SettingsHud::resetTabGeneral,          "hud-general" , nullptr },
    { TAB_APPEARANCE,   N_("Appearance"), "appearance",    nullptr,                                                              false, &SettingsHud::renderTabAppearance,      nullptr,                                  nullptr,            &SettingsHud::resetTabAppearance,       "hud-appearance" , nullptr },
    { TAB_HOTKEYS,      N_("Hotkeys"), "hotkeys",       nullptr,                                                              false, &SettingsHud::renderTabHotkeys,         &SettingsHud::handleClickTabHotkeys,      nullptr,            &SettingsHud::resetTabHotkeys,          "hud-hotkeys" , nullptr },
    { TAB_RIDERS,       N_("Riders"), "riders",        nullptr,                                                              false, &SettingsHud::renderTabRiders,          &SettingsHud::handleClickTabRiders,       nullptr,            &SettingsHud::resetTabRiders,           "hud-riders" , nullptr },
    // No reset: the tab holds no setting (its name and ticks are UI state).
    { TAB_SHARE,        N_("Share"),  "share",         nullptr,                                                              false, &SettingsHud::renderTabShare,           &SettingsHud::handleClickTabShare,        nullptr,            nullptr,                                "hud-share" , nullptr },
    { TAB_RUMBLE,       N_("Rumble"), "rumble",        nullptr,                                                              false, &SettingsHud::renderTabRumble,          nullptr,                                  nullptr,            &SettingsHud::resetTabRumble,           nullptr, nullptr },
    { TAB_HELMET,       N_("Helmet"), "helmet",        nullptr,                                                              false, &SettingsHud::renderTabHelmet,          nullptr,                                  nullptr,            &SettingsHud::resetTabHelmet,           nullptr, nullptr },
    { TAB_DIRECTOR,     N_("Director"), "director",      nullptr,                                                              false, &SettingsHud::renderTabDirector,        nullptr,                                  nullptr,            &SettingsHud::resetTabDirector,         nullptr, nullptr },
    // A GLOBAL tab with a backing HUD: the sidebar checkbox is the chat HUD's own
    // Visible (visibility only -- each platform's connection has its own
    // switch on the tab), and its settings persist in the global [StreamChat], not the
    // per-profile cache, so there is no resetHud: resetTabStreamChat replays that
    // section instead (not [Twitch]/[YouTube]).
    { TAB_STREAM_CHAT,       N_("Stream Chat"), "stream_chat",   [](const SettingsHud&) -> BaseHud* { return &HudManager::getInstance().getStreamChatHud(); },
                                                                                                                                      false, &SettingsHud::renderTabStreamChat,          &SettingsHud::handleClickTabStreamChat,       nullptr,            &SettingsHud::resetTabStreamChat,           nullptr, nullptr },
    // The trailing pair: not hidden, and the subtitle widget is what this tab
    // positions (see TabDescriptor::previewHud).
    { TAB_SPOTTER,      N_("Spotter"), "spotter",       nullptr,                                                              false, &SettingsHud::renderTabSpotter,         nullptr,                                  nullptr,            &SettingsHud::resetTabSpotter,          nullptr, N_("Beta"), false,
      [](const SettingsHud&) -> BaseHud* { return &HudManager::getInstance().getSpotterWidget(); } },
    { TAB_ACHIEVEMENTS, N_("Achievements"), "achievements", nullptr,                                                            true,  &SettingsHud::renderTabAchievements,    &SettingsHud::handleClickTabAchievements, nullptr,            &SettingsHud::resetTabAchievements,     nullptr, nullptr, false,
      // The card exists on every game (it carries the system toasts), so the
      // gate is the feature flag, not the widget being registered.
      [](const SettingsHud&) -> BaseHud* { return GAME_HAS_ACHIEVEMENTS ? HudManager::getInstance().getAchievementWidget() : nullptr; } },
    { TAB_UPDATES,      N_("Updates"), "updates",       nullptr,                                                              false, &SettingsHud::renderTabUpdates,         &SettingsHud::handleClickTabUpdates,      nullptr,            &SettingsHud::resetTabUpdates,          nullptr, nullptr },
    // HIDDEN (the trailing true): reached from the footer's About button, never
    // drawn in the sidebar. Its POSITION still matters even so -- it is in the GLOBAL
    // section because tools/check_docs.py splits this registry at the TAB_SECTION_*
    // markers to decide which docs table a tab belongs in, and About is a global
    // page, not a HUD. Placed last for the same reason it would be if it were
    // listed.
    { TAB_ABOUT,        N_("About"),  "about",         nullptr,                                                              false, &SettingsHud::renderTabAbout,           nullptr,                                  nullptr,            nullptr,                                nullptr, nullptr, true },
    { TAB_FIND,         N_("Find"),   "find",          nullptr,                                                              false, &SettingsHud::renderTabFind,            &SettingsHud::handleClickTabFind,         nullptr,            nullptr,                                nullptr, nullptr, true },
    { TAB_SECTION_PROFILE,  nullptr,  nullptr,         nullptr,                                                              false, nullptr,                                nullptr,                                  nullptr,            nullptr,                                nullptr, nullptr },
    { TAB_WIDGETS,      N_("Widgets"), "widgets",       nullptr,                                                              false, &SettingsHud::renderTabWidgets,         nullptr,                                  nullptr,            &SettingsHud::resetTabWidgets,          nullptr, nullptr },
    { TAB_DECKS,       N_("Decks"), "decks",         nullptr,                                                              false, &SettingsHud::renderTabDecks,          nullptr,                                  nullptr,            &SettingsHud::resetTabDecks,           "hud-decks", nullptr, false,
      [](const SettingsHud&) -> BaseHud* { return HudManager::getInstance().getDeckHud(static_cast<int>(DeckHud::Kind::Notice)); } },   // the deck empty until something happens
    { TAB_DASH,         N_("Dash"),   "dash",          [](const SettingsHud&) -> BaseHud* { return &HudManager::getInstance().getDashHud(); },
                                                                                                                                      false, &SettingsHud::renderTabDash,            nullptr,                                  "DashHud",          nullptr,                                nullptr, nullptr },
    { TAB_MAP,          N_("Map"),    "map",           [](const SettingsHud& s) -> BaseHud* { return s.m_mapHud; },          false, &SettingsHud::renderTabMap,             nullptr,                                  "MapHud",           nullptr,                                nullptr, nullptr },
    { TAB_NOTICES,      N_("Notices"), "notices",       [](const SettingsHud& s) -> BaseHud* { return s.m_notices; },         false, &SettingsHud::renderTabNotices,         nullptr,                                  "NoticesHud",       nullptr,                                nullptr, nullptr },
    { TAB_STANDINGS,    N_("Standings"), "standings",     [](const SettingsHud& s) -> BaseHud* { return s.m_standings; },       false, &SettingsHud::renderTabStandings,       nullptr,                                  "StandingsHud",     &SettingsHud::resetTabStandingsExtra,   nullptr, nullptr },
    { TAB_FRIENDS,      N_("Friends"), "friends",       [](const SettingsHud& s) -> BaseHud* { return s.m_friends; },         true,  &SettingsHud::renderTabFriends,         nullptr,                                  "FriendsHud",       nullptr,                                nullptr, nullptr },
    { TAB_TIMING,       N_("Timing"), "timing",        [](const SettingsHud& s) -> BaseHud* { return s.m_timing; },          false, &SettingsHud::renderTabTiming,          nullptr,                                  "TimingHud",        nullptr,                                nullptr, nullptr },
    { TAB_LAP_LOG,      N_("Lap Log"), "lap_log",       [](const SettingsHud& s) -> BaseHud* { return s.m_lapLog; },          false, &SettingsHud::renderTabLapLog,          nullptr,                                  "LapLogHud",        nullptr,                                nullptr, nullptr },
    { TAB_GAP_BAR,      N_("Gap Bar"), "gap_bar",       [](const SettingsHud& s) -> BaseHud* { return s.m_gapBar; },          false, &SettingsHud::renderTabGapBar,          nullptr,                                  "GapBarHud",        nullptr,                                nullptr, nullptr },
    { TAB_RECORDS,      N_("Records"), "records",       [](const SettingsHud& s) -> BaseHud* { return s.m_records; },         true,  &SettingsHud::renderTabRecords,         nullptr,                                  "RecordsHud",       &SettingsHud::resetTabRecordsExtra,     nullptr, nullptr },
    { TAB_PITBOARD,     N_("Pitboard"), "pitboard",      [](const SettingsHud& s) -> BaseHud* { return s.m_pitboard; },        false, &SettingsHud::renderTabPitboard,        nullptr,                                  "PitboardHud",      nullptr,                                nullptr, nullptr },
    { TAB_RADAR,        N_("Radar"),  "radar",         [](const SettingsHud& s) -> BaseHud* { return s.m_radarHud; },        false, &SettingsHud::renderTabRadar,           nullptr,                                  "RadarHud",         nullptr,                                nullptr, nullptr },
    { TAB_IDEAL_LAP,    N_("Ideal Lap"), "ideal_lap",     [](const SettingsHud& s) -> BaseHud* { return s.m_idealLap; },        false, &SettingsHud::renderTabIdealLap,        nullptr,                                  "IdealLapHud",      nullptr,                                nullptr, nullptr },
    { TAB_SESSION,      N_("Session"), "session",       [](const SettingsHud& s) -> BaseHud* { return s.m_session; },         false, &SettingsHud::renderTabSession,         nullptr,                                  "SessionHud",       nullptr,                                nullptr, nullptr },
    { TAB_PERFORMANCE,  N_("Performance"), "performance",   [](const SettingsHud& s) -> BaseHud* { return s.m_performance; },     false, &SettingsHud::renderTabPerformance,     &SettingsHud::handleClickTabPerformance,  "PerformanceHud",   nullptr,                                nullptr, nullptr },
    { TAB_STATS,        N_("Stats"),  "stats",         [](const SettingsHud& s) -> BaseHud* { return s.m_statsHud; },        false, &SettingsHud::renderTabStats,           nullptr,                                  "StatsHud",         nullptr,                                nullptr, nullptr },
    { TAB_TELEMETRY,    N_("Telemetry"), "telemetry",     [](const SettingsHud& s) -> BaseHud* { return s.m_telemetry; },       false, &SettingsHud::renderTabTelemetry,       nullptr,                                  "TelemetryHud",     nullptr,                                nullptr, nullptr },
    { TAB_DELTA_TRACE,  N_("Delta Trace"), "delta_trace",   [](const SettingsHud&) -> BaseHud* { return &HudManager::getInstance().getDeltaTraceHud(); },
                                                                                                                                      false, &SettingsHud::renderTabDeltaTrace,      nullptr,                                  "DeltaTraceHud",    nullptr,                                nullptr, nullptr },
    { TAB_FMX,          N_("FMX"),    "fmx",           [](const SettingsHud& s) -> BaseHud* { return s.m_fmxHud; },          true,  &SettingsHud::renderTabFmx,             nullptr,                                  "FmxHud",           nullptr,                                nullptr, nullptr },
    { TAB_EVENT_LOG,    N_("Event Log"), "event_log",     [](const SettingsHud& s) -> BaseHud* { return s.m_eventLog; },        false, &SettingsHud::renderTabEventLog,        nullptr,                                  "EventLogHud",      nullptr,                                nullptr, nullptr },
    { TAB_SESSION_CHARTS, N_("Charts"), "session_charts",[](const SettingsHud& s) -> BaseHud* { return s.m_sessionCharts; },   false, &SettingsHud::renderTabSessionCharts,   nullptr,                                  "SessionChartsHud", nullptr,                                nullptr, nullptr },
};

// The Toggles widget's list (toggle_strip_widget.h): the sidebar's toggles but
// Updates, Global section then Profile, in sidebar order. Here, beside the
// registry it walks.
int SettingsHud::tabToggles(TabToggle* out, int max) const {
    int n = 0;
    bool global = false;
    for (const TabDescriptor& row : s_tabRegistry) {
        if (row.tabId == TAB_SECTION_GLOBAL) { global = true; continue; }
        if (row.tabId == TAB_SECTION_PROFILE) { global = false; continue; }
        if (row.hidden || !isTabAvailable(row.tabId)) continue;
        // Update checks is a once-in-a-while choice, not a switch to flip mid-session.
        if (row.tabId == TAB_UPDATES) continue;
        BaseHud* hud = row.hud ? row.hud(*this) : nullptr;
        bool on = false;
        if (!tabToggleState(row.tabId, hud, &on)) continue;
        if (n >= max) break;
        // What switching it on shows (the strip's hover preview): the HUD, or what a feature switch configures
        // (a master switch's row: nothing, it is a whole family).
        const bool one = HudManager::groupForTab(row.tabId) == HudManager::MasterGroup::Count;
        BaseHud* shows = row.tabId == TAB_HELMET ? m_helmetOverlay : hud ? hud : (row.previewHud && one) ? row.previewHud(*this) : nullptr;
        out[n++] = TabToggle{ row.tabId, getTabLabel(row.tabId), tabIconName(row.tabId, hud), on, global, shows };
    }
    return n;
}

const SettingsHud::TabDescriptor* SettingsHud::findTabDescriptor(int tabId) {
    for (const TabDescriptor& row : s_tabRegistry) {
        if (row.tabId == tabId) return &row;
    }
    return nullptr;
}

// A status tag on a sidebar row ("New", "Update", "Beta") costs one Small-size
// space and its own letters at the Small size, right-aligned on the row's label
// edge (the tag comment in buildTabRow). The label cells are the sidebar less
// the icon column, and on a Session row less the scrollbar's cell too
// (buildSessionList) -- counted as taken even on a screen tall enough not to
// need the bar, so whether a tab tags does not depend on the screen. MEASURED,
// not listed: a translation is free to use its tab's whole i18n limit, and a
// name with no room for its tag falls back instead of drawing as one word with it.
bool SettingsHud::sidebarRowFitsTag(int tabId, const char* tag) {
    const TabDescriptor* row = findTabDescriptor(tabId);
    if (!row || !row->name || !tag) return false;
    const TabDescriptor* session = findTabDescriptor(TAB_SECTION_PROFILE);
    const LayoutMetrics& lm = LayoutConfig::getInstance().defaults();
    const int labelCells = lm.settingsSidebarWidth - SIDEBAR_ICON_CHARS - (session && row > session ? 1 : 0);
    const float tagCells = static_cast<float>(strlen(tag) + 1) * lm.fontSizeS;
    return static_cast<float>(strlen(I18n::tr(row->name))) + tagCells
        <= static_cast<float>(labelCells) + 1e-4f;
}

// ==========================================================================
// The vertical tab bar. Split out of rebuildRenderData: the loop reads only the
// X origin, the plan and its sidebar column, the tab and checkbox widths, and
// the scaled dimensions from the enclosing scope.
//
// TWO CARDS, Global and Session. Global lists its tabs flat; Session's are ONE
// SCROLLING LIST under the profile picker, the same ScrollView every content
// list scrolls with (beginScroll .. endScroll, through a layout context of its
// own), filling its card to the footer (planSettingsPanel). When the list has
// somewhere to go its rows end a cell short and the bar takes that cell: there
// is no padding beside the sidebar to put it in, as the content lists do.
// The list shows the open tab's row whenever the open tab changes (a Find
// landing, the menu opening on news), and otherwise stays where it was put.
//
// Region emission ORDER is behaviour here -- clicks are hit-tested in order -- and
// is pinned by tests/integration/tests/settings_layout_test.cpp's golden.
// ==========================================================================
void SettingsHud::buildTabBar(const ScaledDimensions& dim, const PanelPlan& plan,
                              const PanelBox::ColumnGeom& col, float tabStartX,
                              float tabWidth, float checkboxWidth) {
    // ONE SECTION PER CARD, at the engine's own origin for it: a section marker
    // jumps the cursor to the next section's top instead of advancing by a seam
    // it computes -- the seam between two cards is the same one between any
    // sibling cards, so it is the engine's to place.
    size_t section = 0;
    float y = plan.colContentY(col, 0);
    const int registrySize = static_cast<int>(std::size(s_tabRegistry));
    for (int rowIdx = 0; rowIdx < registrySize; ++rowIdx) {
        const TabDescriptor& tabRow = s_tabRegistry[rowIdx];
        const int i = tabRow.tabId;
        if (i == TAB_SECTION_GLOBAL) {
            // TWO CARDS, Global and Session: the element tabs ARE per-profile, so
            // listing them under the profile picker says what they are, and a
            // third card would cost a card and a seam.
            y = plan.colContentY(col, section++);
            addString(TR("Global"), tabStartX, y, Justify::LEFT,
                Fonts::getStrong(), ColorConfig::getInstance().getPrimary(), dim.fontSize);
            y += dim.lineHeightNormal;
            continue;
        }
        if (i == TAB_SECTION_PROFILE) {
            const size_t card = section;
            y = plan.colContentY(col, section++);
            addString(TR("Session profiles"), tabStartX, y, Justify::LEFT,
                Fonts::getStrong(), ColorConfig::getInstance().getPrimary(), dim.fontSize);
            y += dim.lineHeightNormal;
            buildProfilePicker(dim, tabStartX, y);
            y += dim.lineHeightNormal;
            buildSessionList(dim, plan, col, card, rowIdx + 1, tabStartX, y, tabWidth, checkboxWidth);
            return;   // the Session card is the column's last
        }
        // A HIDDEN tab draws no row (About is reached from the footer), and a
        // game-gated one whose HUD is not on this build is not listed at all
        // (Records on GP Bikes, FMX on karts, Friends off Steam). Hidden is "not
        // in this column", available "selectable at all"; About is both.
        if (i < 0 || tabRow.hidden || !isTabAvailable(i)) continue;
        buildTabRow(dim, plan, col, tabRow, tabStartX, y, tabWidth, /*trim=*/0.0f, checkboxWidth);
        y += dim.lineHeightNormal;
    }
}

// The Session card's tabs, from registry row `firstRow` on, as one scrolling list
// from `top` to the bottom of the column's section `card` (which planSettingsPanel
// grew to the footer).
void SettingsHud::buildSessionList(const ScaledDimensions& dim, const PanelPlan& plan,
                                   const PanelBox::ColumnGeom& col, size_t card, int firstRow,
                                   float x, float top, float tabWidth, float checkboxWidth) {
    const int registrySize = static_cast<int>(std::size(s_tabRegistry));
    int rows = 0;
    for (int r = firstRow; r < registrySize && s_tabRegistry[r].tabId >= 0; ++r) {
        if (!s_tabRegistry[r].hidden && isTabAvailable(s_tabRegistry[r].tabId)) ++rows;
    }
    const float bottom = card < col.sections.size()
        ? plan.colContentY(col, card) + plan.H(col.sections[card].h) : top;
    const float viewLines = std::max(0.0f, (bottom - top) / dim.lineHeightNormal);
    // The bar's cell, only when there is somewhere to go: known before a row is
    // drawn, so the rows never change width from one build to the next.
    const float trim = static_cast<float>(rows) > viewLines + ScrollView::EPS
        ? PluginUtils::calculateMonospaceTextWidth(1, dim.fontSize) : 0.0f;
    const float rowW = tabWidth - trim;

    // The list's own context: rows from x, `rowW` wide, with the bar centred in
    // the cell beyond them (endScroll puts it between the rows' right edge and
    // planPanelRightX).
    SettingsLayoutContext list(this, dim, x, x, x, x, rowW, x + rowW, top);
    list.planCardLeftX = x;
    list.planPanelRightX = x + tabWidth;
    list.beginScroll(ScrollView::SIDEBAR, viewLines);
    const bool reveal = m_sidebarRevealedTab != m_activeTab;
    for (int r = firstRow; r < registrySize && s_tabRegistry[r].tabId >= 0; ++r) {
        const TabDescriptor& tabRow = s_tabRegistry[r];
        if (tabRow.hidden || !isTabAvailable(tabRow.tabId)) continue;
        if (reveal && tabRow.tabId == m_activeTab) list.scrollIntoView(1.0f);
        if (!list.scrollRow(1.0f)) continue;   // outside the view: skipped, cursor advanced
        buildTabRow(dim, plan, col, tabRow, x, list.currentY, tabWidth, trim, checkboxWidth);
        list.currentY += dim.lineHeightNormal;
    }
    list.endScroll();
    m_sidebarRevealedTab = m_activeTab;
}

// The profile picker under the Session caption.
void SettingsHud::buildProfilePicker(const ScaledDimensions& dim, float x, float y) {
    // The profile picker: a dropdown of the four, as every choice is.
    // Its box starts at the column's left edge and holds an 8-cell name
    // (the i18n limit on the profile names).
    constexpr int PROFILE_NAME_CHARS = 8;
    const float charWidth = PluginUtils::calculateMonospaceTextWidth(1, dim.fontSize);
    CycleControl profiles;
    profiles.count = static_cast<int>(ProfileType::COUNT);
    profiles.get = []() { return static_cast<int>(ProfileManager::getInstance().getActiveProfile()); };
    profiles.set = [](int p) {
        SettingsManager::getInstance().switchProfile(HudManager::getInstance(), static_cast<ProfileType>(p));
    };
    profiles.nameOf = [](int p) {
        return std::string(I18n::tr(ProfileManager::getProfileName(static_cast<ProfileType>(p))));
    };
    const int cycleIndex = static_cast<int>(m_cycleControls.size());
    m_cycleControls.push_back(std::move(profiles));
    const float textX = x + charWidth * 0.3f;   // the box takes 0.3 cells of air before its text
    const float fieldW = charWidth * (PROFILE_NAME_CHARS + SettingsLayoutContext::FIELD_EXTRA_CHARS);
    const bool open = m_dropdown.open == cycleIndex && m_dropdown.tab == m_activeTab;
    DropdownList::drawBox(*this, textX, y, fieldW, dim.lineHeightNormal, dim.fontSize,
                          true, open, DropdownList::globalStyle());
    addString(I18n::tr(ProfileManager::getProfileName(ProfileManager::getInstance().getActiveProfile())),
              textX, y, Justify::LEFT, Fonts::getNormal(),
              ColorConfig::getInstance().getPrimary(), dim.fontSize);
    ClickRegion box(x, y, fieldW + charWidth * 0.3f, dim.lineHeightNormal,
                    ClickRegion::DROPDOWN);
    box.cycleIndex = cycleIndex;
    m_clickRegions.push_back(box);
    if (open) {
        m_dropdown.anchored = true;
        m_dropdown.x = x;
        m_dropdown.y = y;
        m_dropdown.w = fieldW + charWidth * 0.3f;
        m_dropdown.textX = textX;
        m_dropdown.rowH = dim.lineHeightNormal;
        m_dropdown.fontSize = dim.fontSize;
    }

}

// NOLINTNEXTLINE(readability-function-size): moved whole out of buildTabBar, which predated the 250-line cap
void SettingsHud::buildTabRow(const ScaledDimensions& dim, const PanelPlan& plan,
                              const PanelBox::ColumnGeom& col, const TabDescriptor& tabRow,
                              float x, float y, float tabWidth, float trim, float checkboxWidth) {
    const int i = tabRow.tabId;
    const float rowW = tabWidth - trim;
    const float bandW = plan.rowBandW(col) - trim;
    bool isActive = (i == m_activeTab);

    // Get the HUD for this tab (nullptr for master-toggle/section tabs)
    BaseHud* tabHud = tabRow.hud ? tabRow.hud(*this) : nullptr;

    bool isHudEnabled = true;  // tabs without a toggle (General...) read as enabled
    const bool rowHasCheckbox = tabToggleState(i, tabHud, &isHudEnabled);

    // Tab color: PRIMARY if active, ACCENT if inactive
    unsigned long tabColor = isActive ? ColorConfig::getInstance().getPrimary() : ColorConfig::getInstance().getAccent();

    float currentTabX = x;

    // A STATUS TAG ON THE ROW'S RIGHT EDGE -- "Beta", or "New" for a tab carrying an
    // undismissed what's-new marker (see settings/whats_new.h). A tab's own
    // badge wins: the Spotter is both new and beta, and "Spotter Beta New"
    // says less than either alone.
    // THREE SOURCES, in precedence order, and each says a different thing:
    //   the tab's OWN badge ("Beta") -- a standing caveat, so it outranks news;
    //   "Update"  -- a release is waiting on this tab (UpdateChecker);
    //   "New"     -- an undismissed what's-new marker (settings/whats_new.h).
    // One slot, so a tab that qualifies for two shows the more important: the
    // Spotter is both new and beta, and "Spotter Beta New" says less than either.
    const char* badge = tabRow.badge ? I18n::tr(tabRow.badge) : nullptr;
    bool badgeIsNews = false;
    if (!badge && i == TAB_UPDATES &&
        UpdateChecker::getInstance().shouldShowUpdateTag()) {
        badge = TR("Update");
        badgeIsNews = true;
    }
    if (!badge && WhatsNew::tabHasLive(i)) { badge = TR("New"); badgeIsNews = true; }
    // A tag that does not fit beside the name, as translated, is not drawn
    // (sidebarRowFitsTag); news then bands the row instead, as a "New" with no
    // room does (WhatsNew::tabHighlightsRow). A caveat ("Beta") has its own text
    // on the tab, so it needs no stand-in.
    const bool newsBandsRow = WhatsNew::tabHighlightsRow(i)
        || (badge && badgeIsNews && !sidebarRowFitsTag(i, badge));
    if (badge && !sidebarRowFitsTag(i, badge)) badge = nullptr;

    // THE ROW'S BAND, EMITTED FIRST. Quads draw in push order, so a band pushed
    // after the row's identity icon paints over it and the selected tab looks
    // like it has none (the label survives only because it is pushed later
    // still). That reads as a colour clash, but nothing about the colours is
    // wrong.
    //
    // The hover test needs the index the TAB region will get, which is one past
    // the checkbox region the branches below may push -- hence the prediction
    // rather than a captured index. Click order: regions are pushed
    // checkbox-then-tab, which is what makes a click on the box toggle rather
    // than select (pinned by settings_layout_test's region golden).
    const size_t tabRegionIndex = m_clickRegions.size() + (rowHasCheckbox ? 1u : 0u);
    {
        // The highlight spans the tab COLUMN, not the label: full row width,
        // identity icon included, the same for every tab whatever its label length.
        // Starting right of the icon would leave the icon outside the highlight
        // meant to select its row; ending at the label would make the inset from
        // the group card's right edge vary with the label while the left inset
        // stays fixed -- uneven left/right margins in the tab menu.
        if (isActive) {
            // Themed button shape when the theme provides one; the plain solid
            // quad otherwise. The COLOUR is passed through either way -- it
            // carries state (unsaved / disabled / hovered), not decoration.
            // ButtonFill::State: this is the SELECTED ROW of the tab list, not a
            // control, so it keeps the accent fill rather than taking the neutral
            // surface an unthemed button gets. A selection has to read at a
            // glance; a button has a label to carry its meaning.
            addButtonQuad(x, y, rowW, dim.lineHeightNormal,
                          PluginUtils::applyOpacity(ColorConfig::getInstance().getAccent(),
                                                    128.0f / 255.0f),
                          /*opaque=*/true, ButtonFill::State);
        } else if (m_hoveredRegionIndex >= 0 &&
                   static_cast<size_t>(m_hoveredRegionIndex) == tabRegionIndex) {
            // The same band every row highlight spans (plan.rowBandX/W), taken
            // from THIS column's box -- the sidebar and the content column
            // opposite it answer the same way.
            addRowHighlight(plan.rowBandX(col), y, bandW,
                            dim.lineHeightNormal,
                            PluginUtils::applyOpacity(ColorConfig::getInstance().getAccent(),
                                                      ROW_HOVER_ALPHA));
        } else if (newsBandsRow) {
            // A tab with news but no room for its tag gets the what's-new
            // ROW band instead (addWhatsNewRowBands): same colour, same alpha,
            // same span as the hover band that replaces it -- and hovering is
            // what dismisses it (dismissMarkedTab).
            addRowHighlight(plan.rowBandX(col), y, bandW,
                            dim.lineHeightNormal,
                            PluginUtils::applyOpacity(ColorConfig::getInstance().getPositive(),
                                                      ROW_HOVER_ALPHA));
        }
    }

    // The row's toggle, when it has one: a tick box in the icon's place
    // (tabToggleControl is the switch); otherwise the identity icon in the
    // label's colour.
    const char* iconName = tabIconName(i, tabHud);
    if (rowHasCheckbox) {
        m_clickRegions.push_back(toggleRegion(tabToggleControl(i, tabHud), currentTabX, y,
                                              checkboxWidth, dim.lineHeightNormal));
        if (tabHud) m_clickRegions.back().tooltipId = "common.visible";
        drawTabToggle(i, currentTabX, y, isHudEnabled, isActive, dim, checkboxWidth);
    } else {
        // Non-toggleable section tabs: the identity icon takes the SAME colour rule
        // as the label beside it -- PRIMARY on the active row, ACCENT elsewhere.
        //
        // The active row's band is accent, so an icon pinned to ACCENT is accent on
        // accent on the selected row and simply disappears while its label stays
        // readable. One rule for the pair, so the band's colour cannot swallow
        // half of it.
        drawTabIcon(currentTabX, y, iconName ? iconName : "", tabColor, dim, checkboxWidth);
    }
    currentTabX += checkboxWidth;

    // Tab click region (for selecting the tab)
    float tabLabelWidth = rowW - checkboxWidth;
    // (tabRegionIndex was predicted above, before the band was emitted.)
    assert(tabRegionIndex == m_clickRegions.size());

    // Tab ID for description lookup (lowercase). Table-driven, so a tab cannot
    // be missing from a hand-maintained chain and show another's description.
    const char* tabId = tabRow.tooltipId ? tabRow.tooltipId : "general";

    ClickRegion tabRegion;
    tabRegion.x = currentTabX;
    tabRegion.y = y;
    tabRegion.width = tabLabelWidth;
    tabRegion.height = dim.lineHeightNormal;
    tabRegion.type = ClickRegion::TAB;
    tabRegion.targetPointer = std::monostate{};
    tabRegion.flagBit = 0;
    tabRegion.targetHud = nullptr;
    tabRegion.tabIndex = i;
    tabRegion.tooltipId = tabId;  // Show tab description on hover
    m_clickRegions.push_back(tabRegion);

    // Label stays at its original position (the highlight leads it, above).
    const char* label = getTabLabel(i);
    addString(label, currentTabX, y, Justify::LEFT, Fonts::getNormal(), tabColor, dim.fontSize);

    // The tag draws in the SMALL size, so it reads as a note about the tab rather
    // than part of its name.
    //
    // TWO COLOURS, because the two tags say opposite things. "Beta" is a caveat --
    // WARNING, the slot the tab's own body text uses for the same caveat. "New" is
    // an invitation to go and look -- POSITIVE. One colour for both would make a
    // finished feature announce itself in the colour this plugin uses everywhere
    // else for "careful", and leave the actual caveat with nothing to distinguish
    // it. The row bands below take the same POSITIVE for the same reason.
    //
    // Not folded into the label string, for two reasons. getTabName() is the
    // PERSISTED name ([Profiles] activeTab, what setActiveTabByName matches, and
    // what the "Reset <tab>" button reads), so badging it would strand anyone who
    // had the tab open. And the label cells are few (settingsSidebarWidth less
    // the icon column): at the small size a tag costs about three characters
    // instead of seven.
    //
    // RIGHT-ALIGNED ON THE SIDEBAR'S CONTENT EDGE, not measured off the label.
    // Measured placement puts each tag at a different x, so a column of tabs shows
    // its tags on a ragged diagonal following the name lengths -- correct per row
    // and wrong as a group. One edge for all of them reads as a column, and it is
    // the same edge the content column starts after.
    //
    // WHETHER IT FITS is measured, per tab and per language (sidebarRowFitsTag,
    // chosen above): one rule for all three tags, so no tab and no pack needs a
    // case of its own. settingsSidebarWidth is sized so every shipped name takes
    // its "New"; a longer name or tag in a future pack falls back on its own.
    //
    // It is also why the tag is Small rather than Normal: at full size "New"
    // would cost a whole cell more.
    //
    // Vertically it takes labelRowYOffset, the same centring every Small-size label
    // in the plugin uses to sit in a normal-height row.
    if (badge) {
        addString(badge, currentTabX + tabLabelWidth,
                  y + labelRowYOffset(dim), Justify::RIGHT,
                  Fonts::getStrong(),
                  badgeIsNews ? ColorConfig::getInstance().getPositive()
                              : ColorConfig::getInstance().getWarning(),
                  dim.fontSizeSmall);
    }
}

namespace {
// The panel caption, "MXBMRP3 v<major>.<minor>.<patch>.<build>". Formatted once: PLUGIN_VERSION is
// fixed for the life of the process, and the caption is drawn and measured on
// every rebuild.
const char* settingsTitle() {
    static char title[48] = {};
    if (!title[0]) {
        snprintf(title, sizeof(title), "%s v%s", PluginConstants::PLUGIN_DISPLAY_NAME,
                 PluginConstants::PLUGIN_VERSION);
    }
    return title;
}
}  // namespace

float SettingsHud::cardPadTopY() const {
    const ThemeAsset* th = activeTheme();
    const LayoutMetrics& L = layout();
    // UNGATED. A gate on hasThemedCard() fails whenever no theme is selected,
    // which is the default, and makes [content] padding dead here while margin
    // and border work. Only a BORDER needs art to draw it with; padding is
    // spacing and owes a theme nothing.
    const float pad = static_cast<float>(th->boxContentPadding.set
                                             ? th->boxContentPadding.v.t
                                             : L.boxContentPadding.t);
    // THE BOX TERM ALONE: a card's interior pad is [content] padding, here as
    // everywhere else. No private base composed under it -- that is one distance
    // in two spellings, with the private half unreachable from any ini.
    return cardBorderY() + pad * L.cellW * PluginConstants::UI_ASPECT_RATIO * m_fScale;
}

float SettingsHud::cardPadBotY() const {
    const ThemeAsset* th = activeTheme();
    const LayoutMetrics& L = layout();
    const float pad = static_cast<float>(th->boxContentPadding.set   // see cardPadTopY
                                             ? th->boxContentPadding.v.b
                                             : L.boxContentPadding.b);
    return cardBorderY() + pad * L.cellW * PluginConstants::UI_ASPECT_RATIO * m_fScale;
}


// THE BOX TERM ALONE, both sides — the horizontal twin of cardPadTopY/BotY, and
// the same rule: no private lead-in composed under it, or the clearance a themed
// card keeps from its rows becomes a constant that [content] padding can only
// ever widen.
float SettingsHud::cardPadLeftCells() const {
    const ThemeAsset* th = activeTheme();
    return static_cast<float>(th->boxContentPadding.set ? th->boxContentPadding.v.l
                                                        : layout().boxContentPadding.l);
}






#if defined(MXBMRP3_TEST_BUILD)
// DEFINED HERE, not beside the other test seams in settings_hud_input.cpp: the
// registry is declared in the header with an unspecified size and defined in THIS
// file, so it is the only translation unit that can walk it.
// Every SELECTABLE tab, hidden ones included. Defined here rather than inline in
// the header because s_tabRegistry is only complete in this TU.
const char* SettingsHud::testAnyTabNameAt(int i) const {
    if (i < 0) return nullptr;
    for (const TabDescriptor& row : s_tabRegistry) {
        if (row.tabId < 0) continue;                 // a section header, not a tab
        if (!isTabAvailable(row.tabId)) continue;
        if (i-- == 0) return getTabName(row.tabId);
    }
    return nullptr;
}

const char* SettingsHud::testTabNameAt(int i) const {
    // The tab LIST's own order and its own availability rule, so a game-gated tab
    // is absent here for the same reason it is absent on screen. Tabs scrolled out
    // of the Session list's view are listed too: they are in the list.
    if (i < 0) return nullptr;
    for (const TabDescriptor& row : s_tabRegistry) {
        if (row.tabId < 0) continue;                 // a section header, not a tab
        if (row.hidden) continue;                    // not in the list (About)
        if (!isTabAvailable(row.tabId)) continue;
        if (i-- == 0) return getTabName(row.tabId);
    }
    return nullptr;
}
#endif

// THE TALLEST TAB, IN ROWS -- laid out, measured, and cached until something that
// could change it changes.
//
// WHY IT IS MEASURED AT ALL: a tab renderer DRAWS AS IT MEASURES. Each control emits
// its quads and strings and advances a cursor, so there is no cheap "how tall would
// you be" to ask one. A HUD like Records sidesteps this by DECLARING its content size
// to planPanel before drawing; a settings tab cannot, because its height would then
// be a second expression per tab file, sitting beside the drawing code and required
// to agree with it. One per tab is one chance per tab to disagree.
//
// SO IT DRAWS AND THROWS THE DRAWING AWAY, rather than running the renderers in a
// "measure only" mode. A mode is a flag every add* helper in the layout context has
// to honour, and the first one that forgets reports a short tab and clips it -- which
// is the exact failure this exists to remove. Discarding output needs nothing to be
// honoured by anybody.
//
// AND IT RUNS ONCE PER LAYOUT, not once per rebuild. The panel rebuilds on hover, so
// laying every tab out per rebuild would be absurd; the answer only moves when the
// theme, the scale, the fonts or the set of available tabs moves, and all of those
// arrive as a LAYOUT dirty. invalidateTallestTab() is called from show(), and a scale
// or theme change misses the MetricsKey instead, so the cost is paid on opening the
// menu and on changing a theme.
//
// THE STALE WINDOW is live data: a tab whose rows follow the session (Riders lists
// entries) can grow while the menu is open without dirtying the layout, and the
// height then lags until the menu is reopened. The overflow warning in
// rebuildRenderData still fires if that ever bites, which is the honest trade for not
// re-measuring every tab every time a rider joins.
// LAY ONE TAB OUT WITH NO INTENTION OF DRAWING IT, and hand back what the pass
// learned. Two callers want different halves of the same walk -- the tallest-tab
// sweep wants where the cursor ended, the panel's own declaration wants the
// section list -- and running the renderer is the only way to learn either, so
// they share the walk rather than each having one.
//
// Everything the pass emits is scaffolding, cleared before returning: the click
// regions especially, which are hit-tested against the cursor and would otherwise
// carry a provisional tab's controls at a provisional origin.
SettingsHud::TabMeasure SettingsHud::measureTab(int tabId, const ScaledDimensions& dim,
                                                float labelX, float controlX,
                                                float rightColumnX,
                                                float contentAreaStartX,
                                                float contentAreaWidth,
                                                float panelContentRightX, bool keep) {
    TabMeasure out;
    const TabDescriptor* desc = findTabDescriptor(tabId);
    if (!desc || !desc->render) return out;

    const int savedTab = m_activeTab;
    // Set DIRECTLY, never through setActiveTabByName: that one rebuilds the panel
    // (it is the same event as a tab click), and rebuilding from inside the
    // measurement is unbounded recursion.
    m_activeTab = tabId;
    SettingsLayoutContext ctx(this, dim, labelX, controlX, rightColumnX,
                              contentAreaStartX, contentAreaWidth,
                              panelContentRightX, /*currentY=*/0.0f);
    desc->render(ctx);
    out.endList = ctx.listAtEnd();
    ctx.finishSections();
    out.endY = ctx.currentY;
    out.sections = ctx.measuredSections;
    m_activeTab = savedTab;

    if (!keep) discardBuild();
    return out;
}

void SettingsHud::discardBuild() {
    clearStrings();
    m_quads.clear();
    BrappedButton::forget();
    m_clickRegions.clear();
    m_cycleControls.clear();
    m_sliders.clear();
    m_dropdown.firstRegion = -1;
    for (ScrollView::State& s : m_scrolls) s.laidOut = false;   // input reads the real build's lists only
}

// THE SIDEBAR AS SECTIONS -- one per tab-list section (card), content height each,
// in the order the registry lists them. The engine lays the column out from these
// exactly as it lays the content column out from a tab's; the air BETWEEN sections
// is the same seam it puts between any two sibling cards, which is why none of it
// appears here.
//
// The registry is walked the same way buildTabBar walks it, so a game-gated tab
// moves both without either being told: a section marker closes the running card
// and opens the next, a listed tab is one line, and each section's caption pays
// for itself (see buildTabBar).
//
// THE SESSION CARD ASKS FOR ITS LIST'S SHORTEST, not its length: the caption, the
// picker and one step of the list (ScrollView::STEP_LINES), then planSettingsPanel
// grows it to the footer. So the sidebar never sets the panel's height -- the
// tallest TAB does -- and the panel does not change with the number of tabs.
std::vector<float> SettingsHud::measureTabGroups(const ScaledDimensions& dim) const {
    std::vector<float> rows;          // per section
    bool listed = false;              // in the Session card: its tabs scroll, so they ask nothing each
    const int registrySize = static_cast<int>(std::size(s_tabRegistry));
    for (int r = 0; r < registrySize; ++r) {
        const TabDescriptor& row = s_tabRegistry[r];
        if (row.tabId >= 0) {
            // Hidden tabs cost the sidebar nothing -- that is the point of them.
            if (listed || row.hidden || !isTabAvailable(row.tabId) || rows.empty()) continue;
            rows.back() += 1.0f;
            continue;
        }
        rows.push_back(1.0f);                                    // the section's caption
        if (row.tabId == TAB_SECTION_PROFILE) {
            rows.back() += 1.0f + ScrollView::STEP_LINES;        // ...its picker and its list's shortest
            listed = true;
        }
    }

    std::vector<float> out;
    out.reserve(rows.size());
    for (float r : rows) out.push_back(r * dim.lineHeightNormal);
    return out;
}

float SettingsHud::measureTallestBodyH(const ScaledDimensions& dim,
                                       float labelX, float controlX,
                                       float rightColumnX,
                                       float contentAreaStartX,
                                       float contentAreaWidth,
                                       float panelContentRightX,
                                       float sidebarAsk, float contentAsk,
                                       const std::vector<float>& tabGroups) {
    // KEYED, not merely cached: see MetricsKey. A drag re-enters here every frame
    // and must find a hit, or the panel re-lays every tab to answer a question
    // whose inputs have not moved.
    const MetricsKey key = MetricsKey::of(dim);
    if (m_tallestContentRows >= 0.0f && key == m_tallestKey) return m_tallestContentRows;

    float tallest = 0.0f;
    int tallestTab = -1;
    for (const TabDescriptor& row : s_tabRegistry) {
        if (row.tabId < 0 || !row.render) continue;      // a section header, not a tab
        // NO `hidden` skip here, and the asymmetry is the load-bearing part: a hidden
        // tab draws no sidebar row but its CONTENT still has to fit the panel, which
        // does not resize when you open it. Skipping it here would let About overflow
        // the one panel a player cannot scroll.
        if (!isTabAvailable(row.tabId)) continue;
        m_measuringTallest = true;
        const TabMeasure m = measureTab(row.tabId, dim, labelX, controlX, rightColumnX,
                                        contentAreaStartX, contentAreaWidth,
                                        panelContentRightX);
        m_measuringTallest = false;

        // The SAME want the panel below declares, with this tab's sections and no
        // floor -- so what comes back is the height this tab would really occupy,
        // card chrome and seams included, in the engine's own arithmetic.
        PanelWant w;
        w.tier = TitleTier::Large;
        const char* const title = settingsTitle();
        w.captionW = planTitleWidth(dim, title, TitleTier::Large);
        PanelWant::BandWant band;
        band.columns.push_back({ sidebarAsk, tabGroups });
        band.columns.push_back({ contentAsk, m.sections });
        w.bands.push_back(std::move(band));
        w.buttons = 3;
        w.buttonW = PluginUtils::calculateMonospaceTextWidth(5, dim.fontSize);
        w.buttonH = dim.lineHeightNormal;

        const float bodyH = planBodyHeight(dim, w);
        if (bodyH > tallest) {
            tallest = bodyH;
            tallestTab = row.tabId;
        }
    }

    // One line per measure (a measure is per key, not per frame): the number a tab
    // must stay under is whichever tab binds, and nothing else reports it --
    // theme_geometry_test says only that the panel overflows.
    DEBUG_INFO_F("Settings panel measures %.2f body rows (tallest: tab %d)",
                 tallest / dim.lineHeightNormal, tallestTab);

    m_tallestContentRows = tallest;
    m_tallestKey = key;
    return tallest;
}

bool SettingsHud::isTabAvailable(int tabId) const {
    if (tabId < 0 || tabId >= TAB_COUNT) return false;
    const TabDescriptor* tabDesc = findTabDescriptor(tabId);
    if (!tabDesc) return false;
    // Game-gated tabs (Records/FMX/Friends/Achievements): selectable only when their backing HUD is
    // registered on this build. The tab-list render loop and the persisted-tab restore
    // both route through here, so they can't drift.
    // `hud` names the tab's HUD where the sidebar draws a checkbox for it,
    // `previewHud` where it does not (Achievements owns the toast widget).
    auto* backing = tabDesc->hud ? tabDesc->hud : tabDesc->previewHud;
    if (tabDesc->gameGated && !(backing && backing(*this))) return false;
    return true;
}

void SettingsHud::recordTabOpened(int tabId) const {
    if (!isTabListed(tabId)) return;   // About is available but not in the list
    const char* listed[TAB_COUNT] = {};
    int count = 0;
    for (int t = 0; t < TAB_COUNT; ++t) {
        if (isTabListed(t)) listed[count++] = getTabName(t);
    }
    StatsManager::getInstance().exploration().onTabOpened(getTabName(tabId), listed, count);
}

void SettingsHud::rebuildRenderData() {
    if (!m_bVisible) return;  // vis-gate: menu is active-surface-only (see show())

    clearStrings();
    m_quads.clear();
    BrappedButton::forget();    // placed again when the title band draws the button
    m_clickRegions.clear();
    m_cycleControls.clear();    // rebuilt in lockstep with the click regions
    m_sliders.clear();          // ...and so are these
    m_dropdown.anchored = false;   // set again by the open dropdown's box, if drawn
    m_dropdown.firstRegion = -1;   // ...and its entries, by buildDropdownPopup

    // The Gate::Unlocked markers' state, refreshed HERE because this is the one
    // place that runs before both readers -- the sidebar's "New" tag and the
    // tab body's row band -- and because whats_new.cpp deliberately knows about
    // no manager it could ask itself.
    // ...and never on a game without achievements: the widget is not created
    // there, so developer mode - the second key on that lock - would otherwise
    // tag the Widgets tab for a row it has no way to show.
    WhatsNew::setUnlocked(GAME_HAS_ACHIEVEMENTS && PrestigeWidget::isUnlocked());

    // Update cached window size (use actual pixel dimensions)
    const InputManager& input = InputManager::getInstance();
    m_cachedWindowWidth = input.getWindowWidth();
    m_cachedWindowHeight = input.getWindowHeight();

    auto dim = getScaledDimensions();
    if (m_activeTab == TAB_FIND && m_find.indexStale) buildFindIndex(dim);   // before anything is drawn

    constexpr float sectionSpacing = 0.0150f;

    // DECLARE (the asks and the plan -- see planSettingsPanel), THEN DRAW.
    float sidebarAsk = 0.0f, contentAsk = 0.0f, labelToControl = 0.0f, labelToRight = 0.0f;
    ScrollView::Fill fill;
    PanelPlan& plan = planSettingsPanel(dim, sidebarAsk, contentAsk, labelToControl, labelToRight, fill);
    const PanelBox::ColumnGeom& sideCol = plan.col(0, 0);
    const PanelBox::ColumnGeom& mainCol = plan.col(0, 1);

    // CENTRED ON THE CONTENT, which is this panel's one layout privilege: it has
    // no stored default position, so its build origin places itself (a drag is an
    // offset on top) -- and what it centres is the
    // character lattice (sidebar + content asks), NOT the panel box. Centring
    // the box splits every theme-dependent term in half and pushes that half
    // into the content, which walks the row controls sideways as themes are
    // cycled (theme_geometry_test contract 1). The theme's air and borders hang
    // off the anchored content, so only the panel's outer edges may move.
    // startX is then derived: where the panel's left edge must be for the
    // content column's rows to land on the anchor. It stays on the lattice
    // because every term in between is whole cells (see the sidebar ask).
    const float panelWidth = plan.width();
    const float backgroundHeight = plan.height();
    const float contentAnchorX =
        snapEdgeX(0.5f + (sidebarAsk - contentAsk) / 2.0f);
    const float startX = contentAnchorX - plan.W(mainCol.rowsLeft);
    const float startY = snapEdgeY((1.0f - backgroundHeight) / 2.0f);

    // The frame, the caption's band and one card per section of BOTH columns --
    // except a list of group cards' (scrollGroup):
    // that section keeps its box, drawn bare, for what sits in it to draw on.
    const bool bareLast = HudGroupList::of(m_activeTab) != nullptr || m_activeTab == TAB_ACHIEVEMENTS || (m_activeTab == TAB_FIND && m_find.listed);
    const PanelBox::SectionGeom* backSection = bareLast && !mainCol.sections.empty() ? &mainCol.sections.back() : nullptr;
    addPlanBackground(plan, startX, startY, backSection);
    // UNTHEMED SECTIONS. A theme paints a card per section; without one the
    // sections were only air, and with rows now side by side the panel read as
    // one block of text. A faint tint of the primary colour per section box (both
    // columns), reaching past the rows and a little into each seam, groups them
    // with no art -- one solid quad per section, behind every row. Sideways it
    // takes at most a quarter of the gutter from each side, so the sidebar and
    // the content keep a gap between them, as a theme's cards do.
    // A grouped list's group cards take the same tint (endScroll).
    {
        const float gutter = plan.X(mainCol.cardLeft) - plan.X(sideCol.cardLeft + sideCol.cardW);
        m_tintPadX = std::max(0.0f, std::min(
            PluginUtils::calculateMonospaceTextWidth(1, dim.fontSize) * 0.5f, gutter * 0.25f));
        m_tintPadY = dim.lineHeightNormal * 0.15f;
    }
    if (!plan.g.hasCard) {
        for (const PanelBox::BandGeom& band : plan.g.bands) {
            for (const PanelBox::ColumnGeom& col : band.columns) {
                for (const PanelBox::SectionGeom& sec : col.sections) {
                    if (&sec == backSection) continue;
                    const float w = plan.W(col.cardW), h = plan.H(sec.bot - sec.top);
                    if (w <= 0.0f || h <= 0.0f) continue;
                    SPluginQuad_t q;
                    SettingsLayoutContext::placeTint(*this, q, plan.X(col.cardLeft), plan.Y(sec.top), w, h);
                    m_quads.push_back(q);
                }
            }
        }
    }
    setBounds(startX, startY, startX + panelWidth, startY + backgroundHeight);
    addPlanTitle(plan, settingsTitle(),
                 ColorConfig::getInstance().getPrimary());

    // ---- the columns, in the engine's coordinates ------------------------
    const float tabStartX = plan.colContentX(sideCol);
    const float tabWidth = sidebarAsk;
    const float contentAreaStartX = plan.colContentX(mainCol);
    const float leftColumnX = contentAreaStartX;
    const float rightColumnX = contentAreaStartX + labelToRight;
    const float controlX = leftColumnX + labelToControl;
    const float contentAreaWidth = plan.colContentW(mainCol);
    // A row ends where its own column ends: the card is the column's own box, so
    // there is no inset for the row to give back.
    const float panelContentRightX = contentAreaStartX + contentAreaWidth;
    float currentY = plan.colContentY(mainCol, 0);
    float checkboxWidth = PluginUtils::calculateMonospaceTextWidth(SIDEBAR_ICON_CHARS, dim.fontSize);

    // The sidebar draws into its OWN column's sections -- one per tab-list group,
    // at the origins the engine placed them.
    buildTabBar(dim, plan, sideCol, tabStartX, tabWidth, checkboxWidth);

    SettingsLayoutContext layoutCtx(this, dim, leftColumnX, controlX, rightColumnX,
                                     contentAreaStartX, contentAreaWidth,
                                     panelContentRightX, currentY);
    // WHERE THE ENGINE PUT THIS TAB'S SECTIONS: the draw puts them where they were
    // planned instead of laying them out again and hoping it matches the measure.
    for (const PanelBox::SectionGeom& sec : mainCol.sections)
        layoutCtx.planSectionY.push_back(plan.Y(sec.rowsTop));
    layoutCtx.planCardLeftX = plan.X(mainCol.cardLeft);
    layoutCtx.listFill = fill;
    layoutCtx.planPanelRightX = plan.x0 + plan.width();

#if defined(MXBMRP3_TEST_BUILD)
    recordTestAnchors(plan, sideCol, mainCol, leftColumnX, controlX, layoutCtx);
#endif

    // NOT marked for Motion: a tab switch draws the new tab at once. Faded, the
    // tab's list cards went see-through, because the panel fill is cut away
    // under every card (motion_test pins the switch as an instant frame).
    currentY = renderActiveTab(layoutCtx, plan, mainCol, dim, currentY);

    currentY += sectionSpacing;

    // Draw hover highlight for TOOLTIP_ROW regions
    addHoveredRowHighlight(plan, mainCol);

    // Render description or tooltip at the reserved position (replaces each other).
    renderTooltipText(layoutCtx, dim);

    // Bottom button row: [Reset <Tab>] ... [Save/Saved] [Close] ... [About]
    // (settings_hud_footer.cpp).
    buildFooterButtons(dim, plan, sideCol, mainCol, startX, panelWidth);
    buildFindField(dim, plan, mainCol);
    buildBrappedButton(dim, plan, sideCol);

    // This panel rebuilds DIRECTLY from its ~30 interaction sites rather than
    // through processDirtyFlags, which is where every other HUD's fill gets cut
    // -- so without this the sweep never runs here, the centre slice keeps covering
    // the whole interior, and every card (and the title band) sits on it at double
    // opacity, reading darker than the panel. Consumes m_fillFirst, so the
    // dirty-flag path finalizing again is a no-op, not a double cut.
    finalizeThemedFill();

    // The open dropdown list, over everything (settings_controls.cpp).
    buildDropdownPopup(startX, startY, startX + panelWidth, startY + backgroundHeight);
}

// The panel's plan: both columns' asks, the active tab's measured sections and
// the tallest tab's body as the floor, plus the footer's three buttons.
PanelPlan& SettingsHud::planSettingsPanel(const ScaledDimensions& dim, float& sidebarAsk, float& contentAsk,
                                          float& labelToControl, float& labelToRight, ScrollView::Fill& fill) {
    // The panel's columns, COMPOSED: sidebar ask + trough (the seam read,
    // sectionGap + gap, as contentGapCells) + content ask, in characters —
    // fractional once the terms enter, so the width is built from one
    // character's width rather than the int-only helper.
    const float charW = PluginUtils::calculateMonospaceTextWidth(1, dim.fontSize);

    // ======================================================================
    // DECLARE, THEN DRAW -- the two steps every HUD and widget takes.
    //
    // This panel keeps no X and Y chains of its own -- no overhang stack, caption
    // block, per-card pads, tallest-tab row count or hand-built button row. Each
    // would be a second spelling of something PanelBox already computes for every
    // other panel in the tree, and every divergence between such a spelling and
    // the engine's is a geometry fault: [content] margin acting on one axis,
    // [content] border acting on none, a caption block twice the height of a
    // HUD's, a band that reserves a border it does not draw. None of them is
    // expressible here: there is one owner, and this panel asks it.
    //
    // THE ONLY THINGS STATED HERE ARE ASKS -- how wide each column's content is
    // in characters, how tall each section is in rows, how many buttons. Air,
    // borders, seams, the ceil and the panel's own size are the engine's.
    // ======================================================================

    // The two columns' content widths. Character counts, so neither depends on
    // the theme -- which is what lets the measure below run before the plan and
    // keeps switching themes from moving any text.
    //
    // The sidebar's ask is rounded UP TO A WHOLE CELL: every other term between
    // the panel's left edge and the content column's rows (frame, paddings,
    // borders, the gap) is whole cells, so with this one quantized too the
    // content-anchored startX below still lands the panel's edge on the
    // lattice. The rounding is at most one cell of air on the sidebar's right.
    sidebarAsk = std::ceil(
        charW * static_cast<float>(layout().settingsSidebarWidth) / dim.cellW - 1e-4f)
        * dim.cellW;
    contentAsk = charW * static_cast<float>(layout().settingsContentAreaChars());

    // MEASURED AT THE ORIGIN, with the same RELATIVE columns the draw will use.
    // A section's height depends on its rows and on how far prose wraps, and
    // wrapping is a character count -- never on where the column sits. Measuring
    // at 0 says so, and needs no provisional-origin pass.
    labelToControl = PluginUtils::calculateMonospaceTextWidth(SETTINGS_CONTROL_COLUMN, dim.fontSize);
    labelToRight = PluginUtils::calculateMonospaceTextWidth(
        layout().settingsControlColumn - layout().settingsLabelColumn, dim.fontSize);

    const TabMeasure active = measureTab(m_activeTab, dim, /*labelX=*/0.0f,
                                         /*controlX=*/labelToControl,
                                         /*rightColumnX=*/labelToRight,
                                         /*contentAreaStartX=*/0.0f,
                                         /*contentAreaWidth=*/contentAsk,
                                         /*panelContentRightX=*/contentAsk);

    PanelWant want;
    want.tier = TitleTier::Large;
    const char* const title = settingsTitle();
    want.captionW = planTitleWidth(dim, title, TitleTier::Large);
    PanelWant::BandWant band;
    band.columns.push_back({ sidebarAsk, measureTabGroups(dim) });
    band.columns.push_back({ contentAsk, active.sections });
    want.bands.push_back(std::move(band));
    // THE PANEL'S HEIGHT IS THE TALLEST TAB'S, not this one's -- so Save and
    // Close hold still while you flick tabs. Stated as a floor under the body
    // (Spec::minBodyH) rather than by padding the last section, which would size
    // the panel right and draw one visibly stretched card.
    //
    // A HEIGHT, in the engine's own arithmetic, not a row count: the body a column
    // produces is sum(sections) plus per-section card chrome plus a seam between each
    // pair, and only the first of those three scales with a cursor. Measuring the
    // flow instead lets a tab with more sections outgrow the floor, and the panel
    // then changes height between tabs.
    want.minBodyH = measureTallestBodyH(
        dim, /*labelX=*/0.0f, labelToControl, labelToRight,
        /*contentAreaStartX=*/0.0f, contentAsk, contentAsk,
        sidebarAsk, contentAsk, measureTabGroups(dim));
    // Save, Close and the per-tab Reset. Five characters is the widest label
    // ("Saved" / "Close"); the row's height is one ordinary row.
    want.buttons = 3;
    want.buttonW = PluginUtils::calculateMonospaceTextWidth(5, dim.fontSize);
    want.buttonH = dim.lineHeightNormal;
    return SettingsLayoutContext::planFilled(*this, dim, want, active.endList, active.sections, fill);
}

void SettingsHud::renderTooltipText(const SettingsLayoutContext& layoutCtx, const ScaledDimensions& dim) {
    // The description/tooltip box spans from the label column to the content edge — a whole number of
    // character cells, so take it from LayoutMetrics rather than dividing the
    // emitted float span by one character's width. That round-trip returns one
    // char FEWER at HUD scale 0.70 (float rounding), silently narrowing the box at
    // one scale only; the integer form is exact at every scale, and is the same
    // value tests/unit/test_tooltip_length.cpp measures shipped tooltips against.
    const int maxCharsPerLine = layout().settingsTooltipCharsPerLine(hasThemedCard());

    // Helper lambda to render up to 2 lines of word-wrapped text. The wrapping
    // itself is TextWrap::wrap (settings/text_wrap.h) — pure and unit-tested, and
    // the same function tests/unit/test_tooltip_length.cpp runs every shipped
    // tooltip through to prove none of them render cut off.
    auto renderWrappedText = [&](const std::string& text, unsigned long color) {
        float lineY = layoutCtx.tooltipY;
        const auto wrapped = TextWrap::wrap(text, maxCharsPerLine, TextWrap::TOOLTIP_LINES);
        for (const std::string& line : wrapped.lines) {
            addString(line.c_str(), layoutCtx.labelX, lineY, Justify::LEFT,
                Fonts::getNormal(), color, dim.fontSize);
            lineY += dim.lineHeightNormal;
        }
    };

    if (!m_hoveredTooltipId.empty()) {
        // Check if hovering a TAB region - show tab description instead of control tooltip
        bool isTabHover = (m_hoveredRegionIndex >= 0 &&
                          m_hoveredRegionIndex < static_cast<int>(m_clickRegions.size()) &&
                          m_clickRegions[m_hoveredRegionIndex].type == ClickRegion::TAB);

        if (isTabHover) {
            // Show tab tooltip for hovered tab
            const char* tabTooltip = TooltipManager::getInstance().getTabTooltip(m_hoveredTooltipId.c_str());
            if (tabTooltip && tabTooltip[0] != '\0') {
                renderWrappedText(std::string(tabTooltip), ColorConfig::getInstance().getMuted());
            }
        } else {
            // Show control tooltip (a warning one in its tone); a row named after a TAB
            // shows that tab's description.
            const char* tooltipText = TooltipManager::getInstance().getControlTooltip(m_hoveredTooltipId.c_str());
            if (!tooltipText || tooltipText[0] == '\0')
                tooltipText = TooltipManager::getInstance().getTabTooltip(m_hoveredTooltipId.c_str());
            if (tooltipText && tooltipText[0] != '\0') {
                renderWrappedText(std::string(tooltipText), TooltipManager::isWarningTooltip(m_hoveredTooltipId.c_str()) ? ColorConfig::getInstance().getWarning() : ColorConfig::getInstance().getMuted());
            }
        }
    } else if (!layoutCtx.currentTabId.empty()) {
        // Show tab tooltip (when not hovering)
        const char* tabTooltip = TooltipManager::getInstance().getTabTooltip(layoutCtx.currentTabId.c_str());
        if (tabTooltip && tabTooltip[0] != '\0') {
            renderWrappedText(std::string(tabTooltip), ColorConfig::getInstance().getMuted());
        }
    }
}

// The active tab's own rows (via the registry), then the what's-new bands and the
// overflow check over what it drew. Returns the cursor after the tab.
float SettingsHud::renderActiveTab(SettingsLayoutContext& layoutCtx, const PanelPlan& plan,
                                   const PanelBox::ColumnGeom& mainCol, const ScaledDimensions& dim,
                                   float currentY) {
    if (const TabDescriptor* tabDesc = findTabDescriptor(m_activeTab); tabDesc && tabDesc->render) {
#if defined(MXBMRP3_TEST_BUILD)
        // Where the TAB'S OWN controls start. Everything emitted before this point is
        // the sidebar - the tab list carries a checkbox per row, so the master toggle
        // of every other tab is a click region on this one, and a sweep that treated
        // them as this tab's controls would demand its Reset restore them.
        // See SettingsHud::testPerturbActiveTab.
        m_testContentRegionBegin = static_cast<int>(m_clickRegions.size());
#endif
        // Route to the extracted per-tab renderer (settings_tab_*.cpp) via the registry.
        layoutCtx.currentY = currentY;   // Sync context cursor
        tabDesc->render(layoutCtx);
        layoutCtx.finishSections();
        currentY = layoutCtx.currentY;   // Sync local cursor back

        addWhatsNewRowBands(plan, mainCol);
        checkTabOverflow(plan, mainCol, dim, currentY);
    } else {
        DEBUG_WARN_F("Invalid tab index: %d, defaulting to TAB_STANDINGS", m_activeTab);
    }
    return currentY;
}

#if defined(MXBMRP3_TEST_BUILD)
void SettingsHud::recordTestAnchors(const PanelPlan& plan, const PanelBox::ColumnGeom& sideCol,
                                    const PanelBox::ColumnGeom& mainCol, float leftColumnX, float controlX,
                                    const SettingsLayoutContext& layoutCtx) {
    // The two column edges the symmetry test reads; see SettingsHud::testColumnEdgesX.
    // Themed these are the two columns' CARD edges (a card overhangs its column by one
    // inner border at each end); unthemed the border is 0 and they are the tab
    // highlight's left and the row highlight's right.
    // The CARD edges, straight off the engine -- the outer edge of the sidebar's
    // card and of the content column's, which is what the symmetry test compares.
    m_testColumnLeftX  = plan.X(sideCol.cardLeft);
    m_testColumnRightX = plan.X(mainCol.cardLeft + mainCol.cardW);

    // The three anchors the theme-invariance test reads; see testContentColumnX().
    // The row's RIGHT EDGE, not the panel's inner edge: right-aligned glyphs are
    // placed against the row, and it is the row that has to stand still.
    m_testLabelX    = leftColumnX;
    m_testControlX  = controlX;
    m_testCharWidth = PluginUtils::calculateMonospaceTextWidth(1, layoutCtx.fontSize);
    m_testRowRightX = leftColumnX + layoutCtx.rowSpanWidth();

    // The two card edges bounding the GUTTER, straight off the engine's boxes --
    // what testCardEdgesX() reports for the gutter==seam contract. The content
    // side is re-stamped per section by closeSectionCard from the same plan.
    m_testSidebarCardRightX = plan.X(sideCol.cardLeft + sideCol.cardW);
}
#endif

// ============================================================================
// hud/settings/settings_tab_standings.cpp
// Tab renderer for Standings HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../standings_hud.h"
#include "../../core/settings_manager.h"
#include "../../core/plugin_data.h"
#include "../../core/color_config.h"
#include "../../core/plugin_constants.h"

#include <algorithm>
#include <chrono>
#include <string>

// Static member function of SettingsHud - inherits friend access to StandingsHud
BaseHud* SettingsHud::renderTabStandings(SettingsLayoutContext& ctx) {
    StandingsHud* hud = ctx.parent->getStandingsHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("standings");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));
    ctx.beginToggles(2);
    // Colored moves: a row sliding to a new place (Motion on, Appearance) is
    // tinted green or red for the place it gained or lost. Live updates moved
    // to General, as the Position widget, the Dash and the decks follow it too.
    ctx.addToggleControl(TR("Colored moves"), SettingsHud::CycleControl::boolMember(&hud->m_bColoredMoves, hud),
        true, "standings.colored_moves");

    // DNS filter toggle (global setting stored in PluginData)
    PluginData& data = PluginData::getInstance();
    ctx.addToggleControl(TR("Hide DNS riders"),
        SettingsHud::CycleControl::onOff(&data, &PluginData::isFilterDnsRiders, &PluginData::setFilterDnsRiders),
        true, "standings.filter_dns");
    ctx.endColumns();
    ctx.beginColumns(2, 5);   // side by side (beginColumns)

    // Show mode (Always / At laps / At splits) and its hold, as on the Pitboard tab
    static const char* const kShowModes[] = { N_("Always"), N_("At laps"), N_("At splits") };
    static_assert(sizeof(kShowModes) / sizeof(kShowModes[0]) == StandingsHud::SHOW_COUNT,
                  "one name per show mode");
    ctx.addCycleControl(TR("Show mode"), cycleName(kShowModes, hud->m_showMode),
        SettingsHud::CycleControl::enumMember(hud, &StandingsHud::m_showMode,
            StandingsHud::SHOW_COUNT, hud, kShowModes),
        hud, true, false, "standings.show_mode");
    ctx.addFreezeControl(TR("Freeze"), &hud->m_freezeDurationMs, false, hud,
        hud->m_showMode != StandingsHud::SHOW_ALWAYS, "standings.freeze");

    // Row count: a slider on a step of 2, the same control the Charts tab
    // builds. postStep keeps the pinned top-N no larger than the total rows shown.
    char rowCountValue[8];
    snprintf(rowCountValue, sizeof(rowCountValue), "%d", hud->m_displayRowCount);
    SettingsHud::SteppedControl rowsControl = SettingsHud::SteppedControl::intRange(
        &hud->m_displayRowCount, 2,
        StandingsHud::MIN_ROW_COUNT, StandingsHud::MAX_ROW_COUNT, hud);
    rowsControl.postStep = [hud]() {
        hud->m_topPositionsCount = std::min(hud->m_topPositionsCount, hud->m_displayRowCount);
    };
    ctx.addSteppedControl(TR("Rows to show"), rowCountValue, rowsControl,
        hud, true, false, "standings.rows");

    // Top positions always pinned (0..min(10, rows)) — the leaders stay on screen
    // even when the window is centered on the player. (Same feature as the Charts HUD.)
    // The upper bound tracks the rows drawn; it's re-resolved on every rebuild.
    char topPosValue[8];
    snprintf(topPosValue, sizeof(topPosValue), "%d", hud->m_topPositionsCount);
    ctx.addSteppedControl(TR("Top positions"), topPosValue,
        SettingsHud::SteppedControl::intRange(&hud->m_topPositionsCount, 1, 0,
            std::min(StandingsHud::MAX_TOP_POSITIONS, hud->m_displayRowCount), hud),
        hud, true, false, "standings.top_positions");

    // Gap reference toggle (Leader/Player/Auto) - muted when gap column is off
    {
        const bool refRelevant = (hud->m_gapMode != StandingsHud::GapMode::OFF);
        // Initialized at the declaration:
        // without a `default:` the compiler cannot prove the variable is written
        // (the enum could hold an out-of-range value), and -Werror=maybe-
        // uninitialized fails the cross-build. Initializing is what buys the
        // exhaustive switch — a new reference mode now trips -Wswitch here
        // instead of rendering silently as "Leader".
        const char* gapRefValue = TR("Leader");
        switch (hud->m_gapReferenceMode) {
            case StandingsHud::GapReferenceMode::LEADER:      gapRefValue = TR("Leader"); break;
            case StandingsHud::GapReferenceMode::PLAYER:      gapRefValue = TR("Player"); break;
            case StandingsHud::GapReferenceMode::ALTERNATING: gapRefValue = TR("Auto");   break;
            // Not a real mode — listed so the switch stays EXHAUSTIVE.
            case StandingsHud::GapReferenceMode::COUNT:                               break;
        }
        // Auto starts on Leader with a fresh timer, whichever way it is reached.
        static const char* const kGapRefs[] = { N_("Leader"), N_("Player"), N_("Auto") };
        static_assert(sizeof(kGapRefs) / sizeof(kGapRefs[0]) ==
                      static_cast<size_t>(StandingsHud::GapReferenceMode::COUNT), "one name per reference");
        SettingsHud::CycleControl gapRefCycle = SettingsHud::CycleControl::enumMember(
            hud, &StandingsHud::m_gapReferenceMode,
            static_cast<int>(StandingsHud::GapReferenceMode::COUNT), hud, kGapRefs);
        gapRefCycle.postStep = [hud]() {
            if (hud->m_gapReferenceMode == StandingsHud::GapReferenceMode::ALTERNATING) {
                hud->m_lastGapRefToggle = std::chrono::steady_clock::now();
                hud->m_alternatingCurrent = StandingsHud::GapReferenceMode::LEADER;
            }
        };
        ctx.addCycleControl(TR("Gap reference"), gapRefValue, gapRefCycle,
            hud, refRelevant, false, "standings.gap_reference");
    }
    ctx.endColumns();
    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));
    // The columns' boxes first, then the columns that are a choice of mode, on
    // the same two columns.
    ctx.beginToggles(10);

    // Session-info row (live clock / leader laps / overtime label) below the title.
    ctx.addToggleControl(TR("Session info"),
        SettingsHud::CycleControl::boolMember(&hud->m_bShowSessionInfo, hud),
        true, "standings.session_info");

    // Column-header row labeling each enabled column.
    ctx.addToggleControl(TR("Column headers"),
        SettingsHud::CycleControl::boolMember(&hud->m_bShowHeaders, hud),
        true, "standings.headers");

    // Column toggles - using addToggleControl with tooltips
    ctx.addToggleControl(TR("Status icon"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_TRACKED, hud), true, "standings.col_tracked");
    ctx.addToggleControl(TR("Position"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_POS, hud), true, "standings.col_pos");
    ctx.addToggleControl(TR("Race number"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_RACENUM, hud), true, "standings.col_racenum");
    ctx.addToggleControl(TR("Class"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_CATEGORY, hud), true, "standings.col_category");
    ctx.addToggleControl(TR("Bike model"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_BIKE, hud), true, "standings.col_bike");
    ctx.addToggleControl(TR("Best lap time"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_BEST_LAP, hud), true, "standings.col_bestlap");
    ctx.addToggleControl(TR("Last lap time"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_LAST_LAP, hud), true, "standings.col_lastlap");

    ctx.addToggleControl(TR("Penalty"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, StandingsHud::COL_PENALTY, hud), true, "standings.col_penalty");
    ctx.endColumns();

    ctx.beginColumns(2, 3);
    // Positions gained/lost mode list (Off / Sector / Lap / Race). Labels name the
    // scope the delta covers: RACE_START = the whole race, LAST_SF = the current lap,
    // LAST_SPLIT = the current sector. Bare nouns keep them parallel.
    {
        const char* posGainValue;
        switch (hud->m_posGainMode) {
            case StandingsHud::PosGainMode::RACE_START: posGainValue = TR("Race");   break;
            case StandingsHud::PosGainMode::LAST_SF:    posGainValue = TR("Lap");    break;
            case StandingsHud::PosGainMode::LAST_SPLIT: posGainValue = TR("Sector"); break;
            case StandingsHud::PosGainMode::OFF:
            default:                                    posGainValue = TR("Off");    break;
        }
        // The VISUAL cycle order (Off -> Sector -> Lap -> Race) is the reverse of
        // the enum's numeric order (OFF, RACE_START, LAST_SF, LAST_SPLIT), so the
        // get/set lambdas map through visual index v = (4 - enum) % 4 - a
        // self-inverse mapping, hence identical in both directions.
        SettingsHud::CycleControl posGainCycle;
        posGainCycle.get = [hud]() {
            return (4 - static_cast<int>(hud->m_posGainMode)) % 4;
        };
        posGainCycle.set = [hud](int v) {
            hud->m_posGainMode = static_cast<StandingsHud::PosGainMode>((4 - v) % 4);
        };
        posGainCycle.count = 4;
        posGainCycle.nameOf = [](int v) {
            static const char* const kNames[] = { N_("Off"), N_("Sector"), N_("Lap"), N_("Race") };
            return std::string(I18n::tr(kNames[v]));
        };
        posGainCycle.dirtyHud = hud;
        ctx.addCycleControl(TR("Gained/lost"), posGainValue, posGainCycle,
            hud, true, hud->m_posGainMode == StandingsHud::PosGainMode::OFF,
            "standings.col_posgain");
    }
    // Rider name mode (Off/Short/Long) - uses toggle with display value like gap scope
    {
        static const char* const kNameModes[] = { N_("Off"), N_("Short"), N_("Long") };
        ctx.addCycleControl(TR("Rider name"), cycleName(kNameModes, static_cast<int>(hud->m_nameMode)),
            SettingsHud::CycleControl::enumMember(hud, &StandingsHud::m_nameMode, 3, hud, kNameModes),
            hud, true, hud->m_nameMode == StandingsHud::NameMode::OFF,
            "standings.col_name");
    }
    // Gap mode list (Off / Player / Adjacent / All)
    {
        static const char* const kGapModes[] = { N_("Off"), N_("Player"), N_("Adjacent"), N_("All") };
        // One name per mode, so a new mode trips here instead of drawing blank.
        static_assert(sizeof(kGapModes) / sizeof(kGapModes[0]) ==
                      static_cast<size_t>(StandingsHud::GapMode::COUNT), "one name per gap mode");
        const bool isOff = (hud->m_gapMode == StandingsHud::GapMode::OFF);
        ctx.addCycleControl(TR("Gap column"), cycleName(kGapModes, static_cast<int>(hud->m_gapMode)),
            // Modulus from the enum, not a literal, so a new mode cannot leave a
            // stale count behind with nothing to catch it.
            SettingsHud::CycleControl::enumMember(hud, &StandingsHud::m_gapMode,
                static_cast<int>(StandingsHud::GapMode::COUNT), hud, kGapModes),
            hud, true, isOff, "standings.gap_mode");
    }
    ctx.endColumns();

    return hud;
}

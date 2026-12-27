// ============================================================================
// core/hud_manager_input.cpp
// HudManager keyboard/button input handling — the director & settings corner
// buttons and processKeyboardInput (hotkey dispatch, drag routing, settings
// toggle). Extracted verbatim from hud_manager.cpp when that file grew past
// ~1.6k lines; class definition, members, and public API are unchanged — only
// where these method bodies live moves. Same byte-identical-extraction pattern
// as the plugin_data / http_server splits. The include set mirrors
// hud_manager.cpp's so every referenced HUD type stays visible.
// ============================================================================

#include "hud_manager.h"
#include "../hud/deck_hud.h"
#include "stats_manager.h"
#include "../diagnostics/logger.h"
#include "../diagnostics/timer.h"
#include "asset_manager.h"
#include "companion_window.h"
#include "input_manager.h"
#include "xinput_reader.h"
#include "plugin_data.h"
#include "plugin_manager.h"
#include "settings_manager.h"
#include "spotter_manager.h"  // RELOAD_CONFIG re-reads the active cue pack
#include "i18n.h"             // ... and the active language pack
#include "achievement_manager.h"  // RELOAD_CONFIG counts toward Tinkerer
#include "director_manager.h"
#include "profile_manager.h"
#include "ui_config.h"
#include "../hud/base_hud.h"
#include "../hud/standings_hud.h"
#include "../hud/performance_hud.h"
#include "../hud/telemetry_hud.h"
#include "../hud/ideal_lap_hud.h"
#include "../hud/lap_log_hud.h"
#include "../hud/friends_hud.h"
#include "../hud/time_widget.h"
#include "../hud/position_widget.h"
#include "../hud/lap_widget.h"
#include "../hud/session_hud.h"
#include "../hud/speed_widget.h"
#include "../hud/gear_widget.h"
#include "../hud/crash_widget.h"
#include "../hud/speedo_widget.h"
#include "../hud/tacho_widget.h"
#include "../hud/timing_hud.h"
#include "../hud/bars_widget.h"
#include "../hud/notices_hud.h"
#include "../hud/settings_hud.h"
#include "../hud/map_hud.h"
#include "../hud/radar_hud.h"
#include "../hud/pitboard_hud.h"
#include "../hud/fuel_widget.h"
#if GAME_HAS_RECORDS_PROVIDER
#include "../hud/records_hud.h"
#endif
#include "../hud/gap_bar_hud.h"
#include "../hud/pointer_widget.h"
#include "../hud/rumble_hud.h"
#include "../hud/gamepad_widget.h"
#include "../hud/lean_widget.h"
#include "../hud/gforce_widget.h"
#include "../hud/compass_widget.h"
#include "../hud/clock_widget.h"
#if GAME_HAS_TYRE_TEMP
#include "../hud/tyre_temp_widget.h"
#endif
#if GAME_HAS_ECU
#include "../hud/ecu_widget.h"
#endif
#include "../hud/session_charts_hud.h"
#include "../hud/helmet_overlay_hud.h"
#include "../hud/fmx_hud.h"
#include "../hud/stats_hud.h"
#include "../hud/event_log_hud.h"
#include "../hud/stream_chat_hud.h"
#include "../hud/delta_trace_hud.h"
#include "../hud/dash_hud.h"
#include "../hud/benchmark_widget.h"
#include "../hud/achievement_widget.h"
#include "../hud/spotter_widget.h"
#include "../hud/gl_confirm_hud.h"
#include "../hud/toggle_strip_widget.h"
#include "hotkey_manager.h"
#include "system_messages.h"
#include "settings_manager_internal.h"
#if GAME_HAS_HTTP_SERVER
#include "http_server.h"
#endif
#include "../handlers/draw_handler.h"
#include "color_config.h"
#include <windows.h>
#include <algorithm>
#include <memory>
#include <cstring>
#if defined(MXBMRP3_TEST_BUILD)
#include <atomic>
#endif

void HudManager::persistDirectorEnabled() {
    // Mark settings dirty; the write is deferred to a leave-track transition / Save button.
    SettingsManager::getInstance().markDirty();
}

// The Toggles strip. Settings opens/closes the menu. A switch is that tab's
// sidebar checkbox, through SettingsHud's own dispatch, so it saves (and
// refreshes the menu) the same way -- the Director's included.
void HudManager::handleToggleStrip() {
    if (!m_pToggleStrip || !m_pSettingsHud) return;
    int tabId = -1;
    switch (m_pToggleStrip->clicked(&tabId)) {
        case ToggleStripWidget::Click::Settings:
            if (m_pSettingsHud->isVisible()) {
                m_pSettingsHud->hide();
                DEBUG_INFO("SettingsHud hidden (Toggles strip)");
            } else {
                m_pSettingsHud->show();
                DEBUG_INFO("SettingsHud shown (Toggles strip)");
            }
            break;
        case ToggleStripWidget::Click::Collapse:
            m_pToggleStrip->setCollapsed(!m_pToggleStrip->isCollapsed());
            SettingsManager::getInstance().markDirty();
            break;
        case ToggleStripWidget::Click::Tab:
            m_pSettingsHud->toggleTab(tabId);
            break;
        case ToggleStripWidget::Click::None:
            break;
    }
}

// The settings key, pressed this frame. ` and \\ without modifiers are read by
// position as well as by VK (keyboard layouts differ); any other key through
// HotkeyManager; a cleared binding never fires.
bool HudManager::settingsKeyTriggered(HotkeyManager& hotkeyMgr) const {
    const HotkeyBinding& settingsBinding = hotkeyMgr.getBinding(HotkeyAction::TOGGLE_SETTINGS);
    const uint8_t configuredKey = settingsBinding.keyboard.keyCode;
    bool settingsTriggered = false;

    if ((configuredKey == VK_OEM_3 || configuredKey == VK_OEM_5) &&
        settingsBinding.keyboard.modifiers == ModifierFlags::NONE) {
        // For ` and \ keys without modifiers, use InputManager directly (handles keyboard layout differences):
        // either VK, or the key under Esc by position, which on UK and French
        // layouts is neither. Only trigger if no modifiers are held.
        const InputManager& input = InputManager::getInstance();
        const bool noModifiers = !input.isKeyDown(VK_CONTROL) &&
                                 !input.isKeyDown(VK_SHIFT) &&
                                 !input.isKeyDown(VK_MENU);  // VK_MENU = Alt
        if (noModifiers &&
            (input.getOem3Key().isClicked() || input.getOem5Key().isClicked() ||
             input.getKeyUnderEsc().isClicked())) {
            settingsTriggered = true;
        }
    } else if (configuredKey != 0) {
        // For other keys, use HotkeyManager
        settingsTriggered = hotkeyMgr.wasActionTriggered(HotkeyAction::TOGGLE_SETTINGS);
    }
    // If cleared (configuredKey == 0), nothing triggers

    return settingsTriggered;
}

// One HUD's own hotkey: flip it, log it, and say so in a toast.
void HudManager::toggleHudByHotkey(HotkeyAction action, BaseHud* hud, const char* name, int tab) {
    if (!hud || !HotkeyManager::getInstance().wasActionTriggered(action)) return;
    hud->setVisible(!hud->isVisible());
    DEBUG_INFO_F("Hotkey: %s %s", name, hud->isVisible() ? "shown" : "hidden");
    announceHudToggle(action, *hud, tab);
}

void HudManager::stepDashAndCarousel(HotkeyManager& hotkeyMgr) {
    // The page showing is a saved setting, so a step is a settings change. Only
    // while the Dash is up: with it off, its shipped keys stay the player's.
    // Also while shown for a message with its switch off: a step answers it.
    // Not a hover sample (BaseHud::isSampled): that is drawn, not switched on.
    const bool dashUp = m_pDash && ((m_pDash->isVisibleAnySurface() && !m_pDash->isSampled()) || m_pDash->isBorrowed());
    if (dashUp && hotkeyMgr.wasActionTriggered(HotkeyAction::DASH_NEXT)) {
        m_pDash->step(+1);
        SettingsManager::getInstance().markDirty();
    }
    if (dashUp && hotkeyMgr.wasActionTriggered(HotkeyAction::DASH_PREV)) {
        m_pDash->step(-1);
        SettingsManager::getInstance().markDirty();
    }
    // The carousel deck, likewise only while it is up. Which deck shows is not
    // saved: the Auto clock would dirty the settings every few seconds.
    DeckHud* carousel = m_pDecks[DeckHud::CAROUSEL_SLOT];
    const bool carouselUp = carousel && carousel->isVisibleAnySurface() && !carousel->isSampled() && !isHeldBack(carousel);
    if (carouselUp && hotkeyMgr.wasActionTriggered(HotkeyAction::DECK_NEXT)) carousel->carouselStep(+1, true);
    if (carouselUp && hotkeyMgr.wasActionTriggered(HotkeyAction::DECK_PREV)) carousel->carouselStep(-1, true);
}

void HudManager::observeHotkeyToggles(HotkeyManager& hotkeyMgr) {
    // A HUD switched on by hotkey counts for Tyre Kicker as it is switched on,
    // like one switched on in the menu (SettingsHud::markSettingsDirty). AFTER
    // the last toggle above: the walk reads visibility, so it must follow them all.
    {
        static constexpr HotkeyAction kHudToggles[] = {
            HotkeyAction::TOGGLE_STANDINGS, HotkeyAction::TOGGLE_MAP, HotkeyAction::TOGGLE_RADAR,
            HotkeyAction::TOGGLE_LAP_LOG, HotkeyAction::TOGGLE_IDEAL_LAP, HotkeyAction::TOGGLE_TELEMETRY,
            HotkeyAction::TOGGLE_RECORDS, HotkeyAction::TOGGLE_PITBOARD, HotkeyAction::TOGGLE_TIMING,
            HotkeyAction::TOGGLE_GAP_BAR, HotkeyAction::TOGGLE_PERFORMANCE, HotkeyAction::TOGGLE_RUMBLE,
            HotkeyAction::TOGGLE_EVENT_LOG, HotkeyAction::TOGGLE_FRIENDS, HotkeyAction::TOGGLE_HELMET,
            HotkeyAction::TOGGLE_SESSION_CHARTS, HotkeyAction::TOGGLE_FMX, HotkeyAction::TOGGLE_STATS,
            HotkeyAction::TOGGLE_SESSION, HotkeyAction::TOGGLE_NOTICES, HotkeyAction::TOGGLE_STREAM_CHAT,
            HotkeyAction::TOGGLE_DELTA_TRACE, HotkeyAction::TOGGLE_DASH,
        };
        for (HotkeyAction a : kHudToggles) {
            if (!hotkeyMgr.wasActionTriggered(a)) continue;
            StatsManager::getInstance().exploration().observeSettings(*this);
            break;
        }
    }
}

// The action hotkeys that switch nothing on screen: director, spotter cue,
// crash tally, segment points and the web overlay's forced panels.
void HudManager::runActionHotkeys(HotkeyManager& hotkeyMgr) {
    // Auto-director (spectate broadcast tool): toggle on/off, and hold current shot.
    if (hotkeyMgr.wasActionTriggered(HotkeyAction::DIRECTOR_TOGGLE)) {
        DirectorManager::getInstance().toggleEnabled();
        if (m_pSettingsHud) m_pSettingsHud->setDataDirty();  // refresh the tab checkbox if open
        persistDirectorEnabled();  // enabled is a persisted mode, unlike the lock below
    }
    if (hotkeyMgr.wasActionTriggered(HotkeyAction::DIRECTOR_LOCK)) {
        DirectorManager::getInstance().toggleLock();  // transient - not persisted
    }

    // Spotter: speak the pack's `hotkey_triggered` line. Silent until a pack
    // defines one, so an unbound-by-default key that nobody has written a
    // line for does nothing rather than saying something we chose.
    if (hotkeyMgr.wasActionTriggered(HotkeyAction::SPOTTER_CUE)) {
        SpotterManager::getInstance().speakHotkeyCue();
    }

    // Crash counter: zero the streaming tally. Bound rather than button-only
    // because the number is watched live on stream -- reaching for the mouse to
    // open a cursor is the part a rider on the gate cannot do.
    if (hotkeyMgr.wasActionTriggered(HotkeyAction::CRASH_RESET)) {
        if (m_pCrash) m_pCrash->resetCounter();
        DEBUG_INFO("Hotkey: Crash tally reset");
    }

    // Custom segment timer: Add drops a boundary point at the current position,
    // Remove deletes the last one. PluginData owns the state and emits the notice.
    // Nudge the map so the boundary markers appear/clear immediately (it only
    // rebuilds on dirty; changing the points otherwise wouldn't trigger it).
    if (hotkeyMgr.wasActionTriggered(HotkeyAction::SEGMENT_ADD)) {
        PluginData::getInstance().addSegmentPoint();
        if (m_pMapHud) m_pMapHud->setDataDirty();
        DEBUG_INFO("Hotkey: Segment point added");
    }
    if (hotkeyMgr.wasActionTriggered(HotkeyAction::SEGMENT_REMOVE)) {
        PluginData::getInstance().removeSegmentPoint();
        if (m_pMapHud) m_pMapHud->setDataDirty();
        DEBUG_INFO("Hotkey: Segment point removed");
    }

#if GAME_HAS_HTTP_SERVER
    // Web overlay broadcaster controls: force a bottom-slot panel to slide in now.
    {
        using OP = HttpServer::OverlayPanel;
        struct { HotkeyAction action; OP panel; const char* name; } kOverlayForces[] = {
            { HotkeyAction::OVERLAY_FORCE_LAST_LAP,    OP::LAST_LAP,    "fastest-last-lap" },
            { HotkeyAction::OVERLAY_FORCE_FASTEST_LAP, OP::FASTEST_LAP, "session-best" },
            { HotkeyAction::OVERLAY_FORCE_DOWN_ORDER,  OP::DOWN_ORDER,  "down-the-order" },
            { HotkeyAction::OVERLAY_FORCE_SECTORS,     OP::SECTORS,     "best-sectors" },
            { HotkeyAction::OVERLAY_FORCE_CHARTS,      OP::CHARTS,      "session-charts" },
        };
        for (const auto& f : kOverlayForces) {
            if (hotkeyMgr.wasActionTriggered(f.action)) {
                HttpServer::getInstance().forceOverlayPanel(f.panel);
                DEBUG_INFO_F("Hotkey: Overlay force %s", f.name);
            }
        }
    }
#endif
}

void HudManager::reloadConfigByHotkey() {
    // Reload config from file
    {
        SettingsManager& settingsMgr = SettingsManager::getInstance();
        const std::string& savePath = settingsMgr.getSavePath();
        if (!savePath.empty()) {
            DEBUG_INFO("Hotkey: Reloading config from file");
            settingsMgr.loadSettings(*this, savePath.c_str());
            DeckHud::warmFonts();
            // Nothing on screen says a reload happened unless a value changed.
            SystemMessages::Toast t;
            snprintf(t.title, sizeof(t.title), "%s", TR("Settings reloaded"));
            snprintf(t.detail, sizeof(t.detail), TR("From %s"), SettingsInternal::SETTINGS_FILENAME);
            snprintf(t.icon, sizeof(t.icon), "arrow-rotate-right");
            t.key = SystemMessages::KEY_SETTINGS_RELOADED;
            SystemMessages::getInstance().post(t);
        }

        // The reload is itself an achievement feed (Tinkerer), and -- with the
        // hidden devToast key -- the way to put a toast on screen on demand. After
        // loadSettings, so a devToast=1 just written to the INI counts this press.
        AchievementManager::getInstance().onConfigReloaded();

        // OUTSIDE the savePath guard, deliberately. The layout files live in
        // mxbmrp3_data/themes/, not in the settings INI, so a missing or unset save
        // path has nothing to do with whether they can be re-read -- nesting this
        // inside would make the hotkey silently do nothing for the one user whose
        // settings path failed to resolve, on the feature most likely to be in use
        // while something else is misconfigured.
        //
        // Re-reads each theme's own theme.ini: its slice sizes, switches, palette
        // and font set. The layout vocabulary is NOT re-read, because there is no
        // longer a file holding it -- uiFontSize / uiLineHeight come from [Advanced]
        // and are picked up by the loadSettings() call above.
        //
        // Sprites are NOT re-registered. Their indices are pushed to the game once
        // at init and everything holds them by number, so a theme that ADDED or
        // REMOVED a .tga needs a restart; only the numbers are live. Full
        // re-discovery here would renumber under the game.
        AssetManager::getInstance().reloadThemeLayouts();

        // Re-read the active spotter cue pack from disk, whether or not the
        // settings INI named it again above — a pack author's edit-reload-listen
        // loop must work even when the pack NAME didn't change. The call above
        // has just re-copied every pack folder from the user's Documents, so
        // this reads the edit they actually made.
        //
        // A voice pack reloads MORE completely than a theme does, and the
        // asymmetry is worth knowing: changed .wav files are live here too.
        // Audio has no sprite indices — the worker opens each clip by path as
        // it plays a cue — so the restart-for-new-art rule above simply does
        // not apply to a voice.
        SpotterManager::getInstance().reloadCuePack();

        // The language pack, the same way: re-listed and re-read from the copy the
        // pass above made, so a translator's edit-reload-look loop works even when
        // the language NAME did not change.
        I18n::reload();

        // A CHANGED .tga is a different matter, on one surface. The companion's
        // software renderer opens each file itself, so it can be told to re-read
        // them -- which is what makes iterating on theme art a hotkey rather than a
        // restart. In-game art is unchanged until the next launch, deliberately and
        // unavoidably; the window thread logs that when it acts on this.
        CompanionWindow::getInstance().requestArtReload();
        requestGlArtReload();   // the in-context GL backend caches art too

        // Every HUD, not just the three below: a layout change moves every panel,
        // and a HUD that skipped its rebuild would render at the old spacing until
        // something else happened to dirty it. setDataDirty (not layout-dirty) is
        // what matters -- only the FULL rebuild re-reads getScaledDimensions(), and
        // the layout fast path would reposition strings at the old metrics.
        for (const std::unique_ptr<BaseHud>& hud : m_huds) {
            if (hud) hud->setDataDirty();
        }
        // Mark HUDs with per-texture layouts dirty to force rebuild. Kept even
        // though the loop above covers m_huds: SettingsHud and PointerWidget are
        // composed by hand rather than through createHud(), so whether they are in
        // m_huds is a detail of HudManager::initialize() rather than a guarantee.
        if (m_pGamepad) m_pGamepad->setDataDirty();
        if (m_pPitboard) m_pPitboard->setDataDirty();
        if (m_pSettingsHud) m_pSettingsHud->setDataDirty();
    }
}

void HudManager::refreshSettingsAfterHotkeys(HotkeyManager& hotkeyMgr) {
    // If any visibility toggle happened while settings is open, refresh it
    if (m_pSettingsHud && m_pSettingsHud->isVisible()) {
        for (uint8_t i = 0; i < static_cast<uint8_t>(HotkeyAction::COUNT); ++i) {
            auto action = static_cast<HotkeyAction>(i);
            if (action == HotkeyAction::TOGGLE_SETTINGS ||
                action == HotkeyAction::RELOAD_CONFIG) continue;
            if (hotkeyMgr.wasActionTriggered(action)) {
                m_pSettingsHud->setDataDirty();
                break;
            }
        }

        // Refresh when controller connection state changes
        if (XInputReader::getInstance().didConnectionStateChange()) {
            m_pSettingsHud->setDataDirty();
        }
    }
}

void HudManager::processKeyboardInput() {
    // Skip hotkey processing if in capture mode or if capture just completed this frame
    // Use didCaptureCompleteThisFrame() to avoid consuming the flag (settings UI needs it)
    HotkeyManager& hotkeyMgr = HotkeyManager::getInstance();
    // Belt to SettingsHud::hide()'s braces. A capture armed with the panel gone
    // is a total hotkey lockout (see the comment there), so rather than trust
    // every present and future close path to disarm it, treat "capturing while
    // the menu is not open" as impossible and end it here. Costs one bool test
    // on a path that already reads this manager.
    if (hotkeyMgr.isCapturing() && (!m_pSettingsHud || !m_pSettingsHud->isVisible())) {
        DEBUG_WARN("HotkeyManager: capture was armed with the settings menu closed - cancelled");
        hotkeyMgr.cancelCapture();
    }
    if (hotkeyMgr.isCapturing() || hotkeyMgr.didCaptureCompleteThisFrame()) {
        return;
    }

    const uint8_t configuredKey = hotkeyMgr.getBinding(HotkeyAction::TOGGLE_SETTINGS).keyboard.keyCode;
    if (settingsKeyTriggered(hotkeyMgr) && m_pSettingsHud) {
        if (m_pSettingsHud->isVisible()) {
            m_pSettingsHud->hide();
            DEBUG_INFO("Hotkey: Settings hidden");
        } else {
            m_pSettingsHud->show();
            DEBUG_INFO("Hotkey: Settings shown");
        }
    }

    keepWayIntoSettings(configuredKey);

    if (hotkeyMgr.wasActionTriggered(HotkeyAction::TOGGLE_ALL_HUDS)) {
        m_bAllHudsToggledOff = !m_bAllHudsToggledOff;
        DEBUG_INFO_F("Hotkey: All HUDs temporarily %s", m_bAllHudsToggledOff ? "hidden" : "shown");
        announceMasterToggle(HotkeyAction::TOGGLE_ALL_HUDS, !m_bAllHudsToggledOff);
    }

    toggleHudByHotkey(HotkeyAction::TOGGLE_STANDINGS, m_pStandings, "Standings", SettingsHud::TAB_STANDINGS);
    toggleHudByHotkey(HotkeyAction::TOGGLE_MAP, m_pMapHud, "Map", SettingsHud::TAB_MAP);
    toggleHudByHotkey(HotkeyAction::TOGGLE_RADAR, m_pRadarHud, "Radar", SettingsHud::TAB_RADAR);
    toggleHudByHotkey(HotkeyAction::TOGGLE_LAP_LOG, m_pLapLog, "Lap Log", SettingsHud::TAB_LAP_LOG);
    toggleHudByHotkey(HotkeyAction::TOGGLE_IDEAL_LAP, m_pIdealLap, "Ideal Lap", SettingsHud::TAB_IDEAL_LAP);
    toggleHudByHotkey(HotkeyAction::TOGGLE_TELEMETRY, m_pTelemetry, "Telemetry", SettingsHud::TAB_TELEMETRY);

    // TOGGLE_INPUT removed - individual widget toggles not supported (use TOGGLE_WIDGETS)

#if GAME_HAS_RECORDS_PROVIDER
    toggleHudByHotkey(HotkeyAction::TOGGLE_RECORDS, m_pRecords, "Records", SettingsHud::TAB_RECORDS);
#endif

    for (int g = 0; g < MASTER_GROUP_COUNT; ++g) {
        const HotkeyAction action = masterGroupInfo(static_cast<MasterGroup>(g)).hotkey;
        if (!hotkeyMgr.wasActionTriggered(action)) continue;
        m_groupOff[g] = !m_groupOff[g];
        DEBUG_INFO_F("Hotkey: master group %d %s", g, m_groupOff[g] ? "hidden" : "shown");
        announceMasterToggle(action, !m_groupOff[g]);
    }

    toggleHudByHotkey(HotkeyAction::TOGGLE_PITBOARD, m_pPitboard, "Pitboard", SettingsHud::TAB_PITBOARD);
    toggleHudByHotkey(HotkeyAction::TOGGLE_TIMING, m_pTiming, "Timing", SettingsHud::TAB_TIMING);
    toggleHudByHotkey(HotkeyAction::TOGGLE_GAP_BAR, m_pGapBar, "Gap Bar", SettingsHud::TAB_GAP_BAR);
    toggleHudByHotkey(HotkeyAction::TOGGLE_PERFORMANCE, m_pPerformance, "Performance", SettingsHud::TAB_PERFORMANCE);
    toggleHudByHotkey(HotkeyAction::TOGGLE_RUMBLE, m_pRumble, "Rumble", SettingsHud::TAB_RUMBLE);
    toggleHudByHotkey(HotkeyAction::TOGGLE_SESSION_CHARTS, m_pSessionCharts, "Session Charts", SettingsHud::TAB_SESSION_CHARTS);
    toggleHudByHotkey(HotkeyAction::TOGGLE_FMX, m_pFmxHud, "FMX", SettingsHud::TAB_FMX);
    toggleHudByHotkey(HotkeyAction::TOGGLE_STATS, m_pStatsHud, "Stats", SettingsHud::TAB_STATS);
    toggleHudByHotkey(HotkeyAction::TOGGLE_SESSION, m_pSession, "Session", SettingsHud::TAB_SESSION);
    toggleHudByHotkey(HotkeyAction::TOGGLE_NOTICES, m_pNotices, "Notices", SettingsHud::TAB_NOTICES);
    toggleHudByHotkey(HotkeyAction::TOGGLE_EVENT_LOG, m_pEventLog, "Event Log", SettingsHud::TAB_EVENT_LOG);
    toggleHudByHotkey(HotkeyAction::TOGGLE_HELMET, m_pHelmetOverlay, "Helmet", SettingsHud::TAB_HELMET);

    // Hiding only hides: the chat stays connected (each platform manager's switch).
    toggleHudByHotkey(HotkeyAction::TOGGLE_STREAM_CHAT, m_pStreamChat, "Stream Chat", SettingsHud::TAB_STREAM_CHAT);
    toggleHudByHotkey(HotkeyAction::TOGGLE_DELTA_TRACE, m_pDeltaTrace, "Delta Trace", SettingsHud::TAB_DELTA_TRACE);
    toggleHudByHotkey(HotkeyAction::TOGGLE_DASH, m_pDash, "Dash", SettingsHud::TAB_DASH);
    stepDashAndCarousel(hotkeyMgr);

    toggleHudByHotkey(HotkeyAction::TOGGLE_FRIENDS, m_pFriends, "Friends", SettingsHud::TAB_FRIENDS);

    observeHotkeyToggles(hotkeyMgr);

    runActionHotkeys(hotkeyMgr);

    if (hotkeyMgr.wasActionTriggered(HotkeyAction::RELOAD_CONFIG)) reloadConfigByHotkey();

    refreshSettingsAfterHotkeys(hotkeyMgr);
}

bool HudManager::isSettingsVisible() const {
    return m_pSettingsHud && m_pSettingsHud->isVisible();
}

// ---- system toasts for hotkeys (core/system_messages.h) --------------------

// "Press F3 to show it again": the binding that just fired, keyboard first.
// Empty when the action has no binding (a test hook can fire one).
// `format` is the whole translated sentence, its one %s the key: "Press %s to
// show it again" (a sentence split around the key would not translate).
static void formatHotkeyHint(HotkeyAction action, const char* format, char* out, size_t cap) {
    const HotkeyBinding& b = HotkeyManager::getInstance().getBinding(action);
    char key[32] = {};
    if (b.hasKeyboard()) formatKeyBinding(b.keyboard, key, sizeof(key));
    else if (b.hasController()) snprintf(key, sizeof(key), "%s", getControllerButtonName(b.controller));
    if (key[0]) snprintf(out, cap, format, key);
    else out[0] = '\0';
}

// NEVER A DEAD END. With no keyboard key for the menu, the Toggles strip's
// Settings icon is the only way in, so it cannot be off on the game window:
// switching it off, clearing the key while it is off, a profile switch to one
// where it is off, or a hand-edited INI all put it straight back, with a card
// saying why. A player once had to reinstall (and lose every setting) to get
// the menu back. Pinned by settings_lockout_test.cpp. Costs two tests a frame.
void HudManager::keepWayIntoSettings(uint8_t settingsKey) {
    if (settingsKey != 0 || !m_pToggleStrip) return;
    if (m_pToggleStrip->isVisible()) return;   // vis-gate: the way in is the strip on the game window
    m_pToggleStrip->setVisible(true);
    SettingsManager::getInstance().markDirty();
    if (m_pSettingsHud && m_pSettingsHud->isVisible()) m_pSettingsHud->setDataDirty();
    DEBUG_INFO("Toggles strip switched back on: no key opens the settings menu without it");

    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), "%s", TR("Toggles kept on"));
    snprintf(t.detail, sizeof(t.detail), "%s", TR("Bind a settings key to switch it off"));
    snprintf(t.icon, sizeof(t.icon), "keyboard");
    t.key = SystemMessages::KEY_SETTINGS_WAY_BACK;
    t.tab = SettingsHud::TAB_HOTKEYS;
    SystemMessages::getInstance().post(t);
}

void HudManager::announceLayoutLocked() {
    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), "%s", TR("Layout locked"));
    snprintf(t.detail, sizeof(t.detail), "%s", TR("Unlock in Settings > General"));
    snprintf(t.icon, sizeof(t.icon), "lock");
    t.key = SystemMessages::KEY_LAYOUT_LOCKED;
    t.tab = SettingsHud::TAB_GENERAL;
    SystemMessages::getInstance().post(t);
}

// A HUD switched OFF by its hotkey vanishes, which leaves a player wondering
// what they pressed, so it gets a card naming the HUD and the way back. One
// switched ON appears, which is its own confirmation: no card, and a "hidden"
// card still up for it is withdrawn.
void HudManager::announceHudToggle(HotkeyAction action, const BaseHud& hud, int tab) {
    SystemMessages& sys = SystemMessages::getInstance();
    const int key = SystemMessages::KEY_HOTKEY_BASE + static_cast<int>(action);
    if (hud.isVisible()) {   // vis-gate: the hotkey toggles the game-surface flag
        sys.cancel(key);
        return;
    }
    SystemMessages::Toast t;
    const char* name = m_pSettingsHud ? m_pSettingsHud->tabTitle(tab) : "HUD";
    snprintf(t.title, sizeof(t.title), TR("%s hidden"), name);
    formatHotkeyHint(action, TR("Press %s to show it again"), t.detail, sizeof(t.detail));
    snprintf(t.icon, sizeof(t.icon), "eye-slash");   // every "hidden" card wears the same glyph
    t.key = key;
    t.tab = tab;
    sys.post(t);
}

// The Widgets, Decks and hide-all hotkeys, the same rule: a card on hide, none on show.
// The hide-all card is the one toast drawn through that hotkey (see
// SystemMessages::Toast::throughHideAll), and points at no tab: the menu is not
// what brings the HUD back, the key is.
void HudManager::announceMasterToggle(HotkeyAction action, bool nowShown) {
    SystemMessages& sys = SystemMessages::getInstance();
    const int key = SystemMessages::KEY_HOTKEY_BASE + static_cast<int>(action);
    if (nowShown) {
        sys.cancel(key);
        return;
    }
    const bool all = action == HotkeyAction::TOGGLE_ALL_HUDS;
    const bool decks = action == HotkeyAction::TOGGLE_DECKS;
    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), "%s",
             all ? TR("All HUDs hidden") : decks ? TR("Decks hidden") : TR("Widgets hidden"));
    formatHotkeyHint(action, TR("Press %s to show them again"), t.detail, sizeof(t.detail));
    snprintf(t.icon, sizeof(t.icon), "eye-slash");
    t.key = key;
    t.tab = all ? -1 : masterGroupInfo(decks ? MasterGroup::Decks : MasterGroup::Widgets).tab;
    t.throughHideAll = all;
    sys.post(t);
}

// A game started with every HUD switched off draws nothing at all, which reads
// as the plugin not loading. It may be deliberate, so this is said ONCE per
// game session, at the first Draw, never on later returns to the track.
// "Every HUD" is what the player switches on to see something while riding:
// the settings chrome (the menu and the Toggles strip) and pointer are how the
// HUDs come back (the hide-all hotkey spares them too), and the card, Notices,
// Spotter subtitles and the GL confirm only appear when something happens. A
// widget under the Widgets master switch (saved) draws nothing either. The
// companion counts: a HUD shown only there is a deliberate setup.
void HudManager::announceAllHiddenAtStart() {
    for (const auto& hud : m_huds) {
        const BaseHud* h = hud.get();
        if (!h || h == m_pSettingsHud || h == m_pToggleStrip || h == m_pPointer ||
            h == m_pAchievement || h == m_pNotices || h == m_pSpotter ||
            h == m_pGlConfirm) continue;
        if (heldByGroup(h)) continue;   // a saved master switch (Widgets, Decks)
        if (h->isVisibleAnySurface()) return;
    }
    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), "%s", TR("All HUDs hidden"));
    HotkeyManager::getInstance().formatOpenSettingsHint(t.detail, sizeof(t.detail));
    snprintf(t.icon, sizeof(t.icon), "eye-slash");
    t.key = SystemMessages::KEY_ALL_HIDDEN_AT_START;
    t.tab = SettingsHud::TAB_GENERAL;
    t.durationMs = SystemMessages::WARNING_DURATION_MS;   // said once, so held a little longer
    SystemMessages::getInstance().post(t);
    DEBUG_INFO("Startup: every HUD is switched off");
}

// Things that went wrong while loading, where nothing on screen would say so: the
// settings file was unreadable, the stats file would not load (StatsManager::keepUnreadableFile kept the old one),
// and the web overlay, switched on, could not open its port -- that one is only
// an "Error" on a settings row a player who is not looking never sees. Once, at
// the first Draw.
void HudManager::announceStartupProblems() {
    const SettingsManager& settings = SettingsManager::getInstance();
    if (settings.lastLoadUnreadable()) {
        SystemMessages::Toast t;
        snprintf(t.title, sizeof(t.title), "%s", TR("Settings file unreadable"));
        snprintf(t.detail, sizeof(t.detail), "%s",
                 settings.writesBlocked() ? TR("Left as it is. Settings are not saved this session")
                                          : TR("Started fresh. A copy is kept in the mxbmrp3 folder"));
        snprintf(t.icon, sizeof(t.icon), "triangle-exclamation");
        t.key = SystemMessages::KEY_SETTINGS_UNREADABLE;
        t.severity = SystemMessages::Severity::Warning;
        t.durationMs = SystemMessages::WARNING_DURATION_MS;
        SystemMessages::getInstance().post(t);
    }
    const StatsManager& stats = StatsManager::getInstance();
    if (stats.lastLoadUnreadable()) {
        SystemMessages::Toast t;
        snprintf(t.title, sizeof(t.title), "%s", TR("Stats file unreadable"));
        snprintf(t.detail, sizeof(t.detail), "%s",
                 stats.writesBlocked() ? TR("Left as it is. Stats are not saved this session")
                                       : TR("Started fresh. A copy is kept in the mxbmrp3 folder"));
        snprintf(t.icon, sizeof(t.icon), "triangle-exclamation");
        t.key = SystemMessages::KEY_STATS_UNREADABLE;
        t.severity = SystemMessages::Severity::Warning;
        t.durationMs = SystemMessages::WARNING_DURATION_MS;
        SystemMessages::getInstance().post(t);
    }
#if GAME_HAS_HTTP_SERVER
    const HttpServer& server = HttpServer::getInstance();
    if (server.isEnabled() && !server.isRunning()) {
        SystemMessages::Toast t;
        snprintf(t.title, sizeof(t.title), "%s", TR("Web overlay not started"));
        snprintf(t.detail, sizeof(t.detail), TR("Could not open port %d. Is it in use?"), server.getPort());
        snprintf(t.icon, sizeof(t.icon), "triangle-exclamation");
        t.key = SystemMessages::KEY_WEB_OVERLAY_FAILED;
        t.tab = SettingsHud::TAB_GENERAL;
        t.severity = SystemMessages::Severity::Warning;
        t.durationMs = SystemMessages::WARNING_DURATION_MS;
        SystemMessages::getInstance().post(t);
    }
#endif
}

// Brapped's one call to action (core/brapped.h): a toast, once a season, that
// opens Settings, whose title band carries the button (brapped_button.h). Never the browser itself: a click on a
// notice must not switch the player out of the game.
void HudManager::announceBrapped() {
    StatsManager& stats = StatsManager::getInstance();
    if (!stats.claimBrappedAnnouncement()) return;
    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), TR("Your %d Brapped is ready"), stats.brappedSummary().year);
    snprintf(t.detail, sizeof(t.detail), "%s", TR("Share cards of your year, top left in Settings"));
    snprintf(t.icon, sizeof(t.icon), "calendar-days");
    t.key = SystemMessages::KEY_BRAPPED_READY;
    t.tab = SettingsHud::TAB_STATS;
    t.durationMs = SystemMessages::WARNING_DURATION_MS;   // said once a year, so held a little longer
    SystemMessages::getInstance().post(t);
}

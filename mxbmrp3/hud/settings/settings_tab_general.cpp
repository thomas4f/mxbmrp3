// ============================================================================
// hud/settings/settings_tab_general.cpp
// Tab renderer for General settings (preferences, profiles, reset)
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../../core/plugin_utils.h"
#include "../../core/plugin_constants.h"
#include "../../core/profile_manager.h"
#include "../../core/settings_manager.h"
#include "../../core/hud_manager.h"
#include "../gl_confirm_hud.h"
#include "../freeze_duration.h"
#include "../../core/pb_gap_tracker.h"
#include "../../core/plugin_data.h"
#include "../../core/xinput_reader.h"
#include "../../core/color_config.h"
#include "../../core/ui_config.h"
#include "../../core/system_messages.h"
#include "../../core/i18n.h"
#include "../../core/hotkey_manager.h"
#include "../../core/media_manager.h"
#include "../../core/platform_caps.h"
#if GAME_HAS_DISCORD
#include "../../core/discord_manager.h"
#endif
#if GAME_HAS_STEAM_FRIENDS
#include "../../core/steam_friends_manager.h"
#endif
#if GAME_HAS_HTTP_SERVER
#include "../../core/http_server.h"
#endif
#if GAME_HAS_ANALYTICS
#include "../../core/analytics_manager.h"
#endif
#include <cmath>
#include <cstdio>
#include <cstdlib>  // strtol (the typed port)
#include <cstring>  // strlen (link URL width)
#include <memory>
#include <string>
#include <vector>

using namespace PluginConstants;

#if GAME_HAS_HTTP_SERVER
// A typed port (the field's commit, or an outside page's): digits in 1024-65535,
// else nothing changes. A new port restarts a running server on it.
void SettingsHud::commitWebPort(const std::string& text) {
    if (text.empty() || text.size() > 5 ||
        text.find_first_not_of("0123456789") != std::string::npos) return;
    const int port = static_cast<int>(std::strtol(text.c_str(), nullptr, 10));
    if (port < 1024 || port > 65535) return;
    HttpServer& server = HttpServer::getInstance();
    if (port == server.getPort()) return;
    if (server.isRunning()) server.stop();
    server.setPort(port);
    if (server.isEnabled()) server.start();
    setDataDirty();
}
#endif

// Member function of SettingsHud - handles click events for General tab
bool SettingsHud::handleClickTabGeneral(const ClickRegion& region) {
    switch (region.type) {
#if GAME_HAS_HTTP_SERVER
        case ClickRegion::WEB_SERVER_PORT_EDIT:
            {
                // A click types the port; a second click (or Enter) commits it
                // (commitWebPort), Esc leaves it as it was -- the channel fields' way.
                HotkeyManager& hk = HotkeyManager::getInstance();
                if (hk.isCapturing() && hk.getCaptureType() == CaptureType::TEXT &&
                    m_textField == TextField::WEB_PORT) {
                    hk.commitTextCapture();
                } else {
                    hk.cancelCapture();
                    m_textField = TextField::WEB_PORT;
                    hk.startTextCapture(std::to_string(HttpServer::getInstance().getPort()), 5, TextKeys::DIGITS);
                }
                setDataDirty();
            }
            return true;
#endif

        // ARM, then PERFORM. These two region types are the buttons themselves: an
        // unarmed click arms (and disarms its opposite), an armed click does the
        // thing. The two-step is the whole
        // protection -- neither of these is undoable -- so a handler that ever
        // performs on the first click has removed it.
        case ClickRegion::RESET_PROFILE_BUTTON:
            if (m_resetProfileConfirmed) {
                resetCurrentProfile();
                m_resetProfileConfirmed = false;
            } else {
                m_resetProfileConfirmed = true;
                m_resetAllConfirmed = false;
                rebuildRenderData();
            }
            return true;

        case ClickRegion::RESET_ALL_BUTTON:
            if (m_resetAllConfirmed) {
                resetToDefaults();
                m_resetAllConfirmed = false;
            } else {
                m_resetAllConfirmed = true;
                m_resetProfileConfirmed = false;
                rebuildRenderData();
            }
            return true;

        // Armed like the Reset pair below it: a copy overwrites another profile
        // (or all of them) and is not undoable either.
        case ClickRegion::COPY_BUTTON:
            if (m_copyTargetProfile != -1 && !m_copyConfirmed) {
                m_copyConfirmed = true;
                m_resetProfileConfirmed = false;
                m_resetAllConfirmed = false;
                rebuildRenderData();
            } else if (m_copyTargetProfile != -1) {
                const char* from = I18n::tr(ProfileManager::getProfileName(ProfileManager::getInstance().getActiveProfile()));
                SystemMessages::Toast t;
                if (m_copyTargetProfile == 4) {
                    SettingsManager::getInstance().applyToAllProfiles(HudManager::getInstance());
                    snprintf(t.detail, sizeof(t.detail), TR("%s copied to every profile"), from);
                } else {
                    ProfileType targetProfile = static_cast<ProfileType>(m_copyTargetProfile);
                    SettingsManager::getInstance().copyToProfile(HudManager::getInstance(), targetProfile);
                    snprintf(t.detail, sizeof(t.detail), TR("%s copied to %s"), from,
                             I18n::tr(ProfileManager::getProfileName(targetProfile)));
                }
                m_copyTargetProfile = -1;
                m_copyConfirmed = false;
                // The menu shows nothing different after a copy: the copy lands
                // in a profile that is not on screen.
                snprintf(t.title, sizeof(t.title), "%s", TR("Profile copied"));
                snprintf(t.icon, sizeof(t.icon), "clone");
                t.key = SystemMessages::KEY_PROFILE_COPIED;
                SystemMessages::getInstance().post(t);
                rebuildRenderData();
            }
            return true;

        default:
            return false;
    }
}

// The label column of General's side-by-side choices (Preferences, and the
// web port beside its address), with room for "All-time PB" clear of the
// dropdown caret (a value filling its field runs under it). One value, so the
// port's field lines up under Gap reference's.
static constexpr int GENERAL_LABEL_CHARS = 13;

// The General tab's two long sections, as free functions: they touch only
// SettingsHud's public control types, so they need no member access (the
// Profiles and Reset sections read the hud's own copy/reset state and stay in
// renderTabGeneral).
static void renderGeneralPreferences(SettingsLayoutContext& ctx, ColorConfig& colorConfig) {
    // === PREFERENCES SECTION ===
    // (Speed/fuel/temp units and clock format are on the Appearance tab; persisted
    // under [Display].)
    ctx.addSectionHeading(TR("Preferences"));
    // The boxes (beginToggles), then the short choices side by side (beginColumns,
    // GENERAL_LABEL_CHARS); the controller row stays full width below them, since
    // its value is a device name.
    ctx.beginToggles(5);
    ctx.addToggleControl(TR("Auto-save"),
        SettingsHud::CycleControl::onOff(&UiConfig::getInstance(), &UiConfig::getAutoSave, &UiConfig::setAutoSave),
        true, "general.auto_save");

    // Note: the menu-only-cursor toggle is the Pointer row on the Widgets tab
    // (rendered as the pointer's On/Off, since it controls whether the pointer shows
    // during play). Persisted under [Display] as menuOnlyCursor.

    // HUD placement toggles (persisted under [Display])
    ctx.addToggleControl(TR("Grid snap"),
        // grid-snap-exempt: the setting's own checkbox -- it reads the gate to
        // DISPLAY it, which is the one place that legitimately does.
        SettingsHud::CycleControl::onOff(&UiConfig::getInstance(), &UiConfig::getGridSnapping, &UiConfig::setGridSnapping),
        true, "general.grid_snap");
    ctx.addToggleControl(TR("Screen clamp"),
        SettingsHud::CycleControl::onOff(&UiConfig::getInstance(), &UiConfig::getScreenClamping, &UiConfig::setScreenClamping),
        true, "general.screen_clamp");
    ctx.addToggleControl(TR("Lock layout"),
        SettingsHud::CycleControl::onOff(&UiConfig::getInstance(), &UiConfig::getLockLayout, &UiConfig::setLockLayout),
        true, "general.lock_layout");

    // Live updates in races: one box for every reader -- the Standings HUD and
    // deck, the Position widget, Timing, the Dash and the rider markers' places,
    // colours and crown (Map, Radar, Gap Bar). It was a list (Off / Gaps /
    // Gaps+order); the middle choice, live gaps under an official order, was
    // folded into on, so the box asks one question.
    ctx.addToggleControl(TR("Live updates"), SettingsHud::CycleControl::onOff(
        []() { return UiConfig::getInstance().getLiveUpdates(); }, [](bool on) {
            UiConfig::getInstance().setLiveUpdates(on);
            HudManager::getInstance().markAllHudsDirty();
        }), true, "general.live_updates");
    ctx.endColumns();
    ctx.beginColumns(2, 4, GENERAL_LABEL_CHARS);

    // The defaults every HUD set to "Default" follows (hud_defaults.h): the
    // reference lap, and how long an official gap is held.
    {
        SettingsHud::CycleControl reference;
        reference.count = PbGapTracker::REF_COUNT;
        reference.get = []() { return UiConfig::getInstance().getDefaultReference(); };
        reference.set = [](int v) { UiConfig::getInstance().setDefaultReference(v); };
        reference.nameOf = [](int i) { return std::string(I18n::tr(PbGapTracker::refName(static_cast<PbGapTracker::Ref>(i)))); };
        reference.postStep = []() { HudManager::getInstance().markAllHudsDirty(); };
        ctx.addCycleControl(TR("Gap reference"), I18n::tr(PbGapTracker::refName(static_cast<PbGapTracker::Ref>(reference.get()))), reference,
                            nullptr, true, false, "general.reference");

        const int freezeMs = UiConfig::getInstance().getDefaultFreezeMs();
        char freezeValue[16];
        if (freezeMs == 0) snprintf(freezeValue, sizeof(freezeValue), "%s", TR("Off"));
        else snprintf(freezeValue, sizeof(freezeValue), "%ds", freezeMs / 1000);
        SettingsHud::SteppedControl freeze = SettingsHud::SteppedControl::accessor(
                [] { return static_cast<float>(UiConfig::getInstance().getDefaultFreezeMs()); },
                [](float v) { UiConfig::getInstance().setDefaultFreezeMs(static_cast<int>(std::lround(v))); },
                static_cast<float>(FreezeDuration::STEP_MS), static_cast<float>(FreezeDuration::MIN_MS),
                static_cast<float>(FreezeDuration::MAX_MS), nullptr);
        freeze.postStep = []() { HudManager::getInstance().markAllHudsDirty(); };
        ctx.addSteppedControl(TR("Freeze"), freezeValue, freeze, nullptr, true, freezeMs == 0, "general.freeze");
    }

    // PB scope: Bike or Class.
    {
        // "Class" is what the game calls this grouping (MX1, MX2, …). The plugin's
        // internals follow the PiBoSo API, which names the same field m_szCategory —
        // so PBScope::CATEGORY and the persisted pbScope=CATEGORY value keep the API
        // spelling while every user-facing string says Class.
        const bool isCategory = UiConfig::getInstance().getPBScope() == PBScope::CATEGORY;
        SettingsHud::CycleControl pbScope = SettingsHud::CycleControl::onOff(
            []() { return UiConfig::getInstance().getPBScope() == PBScope::CATEGORY; }, [](bool category) {
                UiConfig::getInstance().setPBScope(category ? PBScope::CATEGORY : PBScope::BIKE);
                HudManager::getInstance().markAllHudsDirty();
            });
        pbScope.nameOf = [](int i) { return std::string(i == 1 ? TR("Class") : TR("Bike")); };
        ctx.addCycleControl(TR("PB scope"), isCategory ? TR("Class") : TR("Bike"), pbScope,
            nullptr, true, false, "general.pb_scope");
    }

    // Direct GL Rendering: draw the in-game HUD ourselves, inside the GAME'S OWN
    // GL context, instead of handing primitives to the engine. Each word of the
    // name earns its place -- "direct" = no handoff to the engine and no
    // intermediate window, "GL" = the actual mechanism, which also quietly
    // explains why it can do nothing on a setup whose game does not render with
    // OpenGL. It is NOT named for being faster: that is the consequence, and a
    // name that describes an outcome ages badly if the outcome ever changes.
    //
    // Measured +36% avg FPS and +31% on 1% lows on a real driver, replicated
    // across both render modes. The value shows the SETTING -- if the backend
    // cannot run it latches off, the HUD stays engine-drawn, and nothing about
    // this row changes.
    // A STATUS row, not a toggle, and the difference is the whole point. This
    // backend can stand down on its own - a driver it cannot use, or an injected
    // GL layer leaving errors in the queue - and a plain toggle would keep
    // showing "on" while nothing happened: the switch looks enabled, the HUD is
    // engine-drawn, and the only evidence is a line in a log file no player
    // opens. Same shape as the Discord row below, and for the same reason: three
    // states where a boolean can only say two.
    {
        HudManager& hm = HudManager::getInstance();
        const bool glOn = UiConfig::getInstance().getGlInGame();
        // No GL in this process (the game is not drawing with it, or no game:
        // the browser build) leaves the backend nothing to join: N/A, greyed,
        // like Steam without Steam (core/platform_caps.h).
        const bool glAvailable = PlatformCaps::has(PlatformCaps::Cap::OpenGl);
        const char* glStatus;
        uint32_t glColor;
        if (!glAvailable) {
            glStatus = Placeholders::NOT_AVAILABLE;
            glColor = colorConfig.getMuted();
        } else if (!glOn) {
            glStatus = TR("Off");
            glColor = colorConfig.getMuted();
        } else if (hm.glLatchedOff()) {
            // NEGATIVE, deliberately: this is the one state the user must not
            // mistake for working. Toggling the row off and on is the retry.
            glStatus = TR("Failed");
            glColor = colorConfig.getNegative();
        } else if (hm.glStatusCode() == 2) {
            // Has drawn at least once. Deliberately STICKY rather than
            // "drew last frame": that flickers on any frame with nothing to
            // draw, which would blink the colour and churn the rebuild the
            // status-change check in produceFrame triggers.
            glStatus = TR("On");
            glColor = colorConfig.getPositive();
        } else {
            // Asked for, nothing drawn yet. Muted rather than green - we do not
            // claim it works until it has.
            glStatus = TR("On");
            glColor = colorConfig.getMuted();
        }
        // Switching is also the retry after a latched GL failure (clearGlFailLatch):
        // a backend that stood down needs a way back without a restart, and the
        // row that reports "Failed" is where to ask. ON arms the dead-man's switch
        // (hud/gl_confirm_hud.h): a backend that renders wrongly on this driver
        // leaves the menu unreadable, so the player could not find this row again.
        // OFF needs no confirmation: it goes back to the renderer that works.
        const SettingsHud::CycleControl directGl = SettingsHud::CycleControl::onOff(
            []() { return UiConfig::getInstance().getGlInGame(); }, [](bool on) {
                UiConfig::getInstance().setGlInGame(on);
                HudManager& manager = HudManager::getInstance();
                manager.clearGlFailLatch();
                if (on) manager.getGlConfirmHud().arm();
                else    manager.getGlConfirmHud().cancel();
            });
        ctx.addToggleControl(TR("Direct GL"), directGl, glAvailable, "general.direct_gl", glStatus, glColor);
    }
    ctx.endColumns();

    // Controller selector (used by both Gamepad Widget and Rumble)
    // A dropdown: Off, 1, 2, 3, 4
    {
        RumbleConfig& rumbleConfig = XInputReader::getInstance().getRumbleConfig();
        int controllerIdx = rumbleConfig.controllerIndex;
        bool isDisabled = (controllerIdx < 0);
        // Cached (I/O-thread) state, not a live XInput poll — a settings rebuild
        // must never hit the slow disconnected-slot enumeration path.
        bool isConnected = !isDisabled && XInputReader::getInstance().isControllerConnectedCached(controllerIdx);
        std::string controllerName = isDisabled ? "" : XInputReader::getControllerName(controllerIdx);

        // Value text: "Off" (muted), or "<slot>: <name>" / ": OK" / ": N/C".
        // formatValue() pads and cuts it to the row's value field.
        // Room for a full device name: the row is full width, and a 32-byte
        // buffer cut "Xbox 360 Controller for Windows" well short of the field.
        char displayStr[96];
        if (isDisabled) {
            snprintf(displayStr, sizeof(displayStr), "%s", TR("Off"));
        } else {
            int slot = controllerIdx + 1;
            if (!controllerName.empty()) {
                snprintf(displayStr, sizeof(displayStr), "%d: %s", slot, controllerName.c_str());
            } else if (isConnected) {
                snprintf(displayStr, sizeof(displayStr), "%d: OK", slot);
            } else {
                snprintf(displayStr, sizeof(displayStr), "%d: N/C", slot);
            }
        }

        // Three-state value colour (connected reads green), which the standard
        // primary/muted pair can't express — hence the override.
        const unsigned long valueColor = (!isDisabled && isConnected)
            ? colorConfig.getPositive() : colorConfig.getMuted();

        // Off, then the four XInput slots: the stored index is the position less one.
        SettingsHud::CycleControl controller;
        controller.count = 5;
        controller.get = []() { return XInputReader::getInstance().getRumbleConfig().controllerIndex + 1; };
        controller.set = [](int i) {
            RumbleConfig& config = XInputReader::getInstance().getRumbleConfig();
            config.controllerIndex = i - 1;
            XInputReader::getInstance().setControllerIndex(config.controllerIndex);
        };
        controller.nameOf = [](int i) {
            if (i <= 0) return std::string(TR("Off"));
            const std::string name = XInputReader::getControllerName(i - 1);
            const bool connected = XInputReader::getInstance().isControllerConnectedCached(i - 1);
            return std::to_string(i) + ": " + (!name.empty() ? name : (connected ? TR("OK") : TR("N/C")));
        };
        // Full width for the device name, its box on the column the choices above use.
        // N/A, greyed, where controllers cannot work at all (core/platform_caps.h).
        const bool pads = PlatformCaps::has(PlatformCaps::Cap::Controllers);
        if (!pads) snprintf(displayStr, sizeof(displayStr), "%s", Placeholders::NOT_AVAILABLE);
        ctx.setRowLabelChars(GENERAL_LABEL_CHARS);
        ctx.addCycleControl(TR("Controller"), displayStr, controller,
            nullptr, pads, false, "general.controller", pads ? valueColor : colorConfig.getMuted());
        ctx.setRowLabelChars(0);
    }
}

// colorConfig is unused in a game with none of the colour-coded rows.
#if GAME_HAS_HTTP_SERVER
    // Port: a typed number, the desktop field for a value with no useful
    // range to slide along (1024-65535). Typed only while the field has it.
void SettingsHud::renderWebPortRow(SettingsLayoutContext& ctx, bool serverEnabled, bool available) {
    ColorConfig& colorConfig = ColorConfig::getInstance();
    const HotkeyManager& hk = HotkeyManager::getInstance();
    const bool editing = hk.isCapturing() && hk.getCaptureType() == CaptureType::TEXT &&
                         ctx.parent->m_textField == SettingsHud::TextField::WEB_PORT;
    const bool hovered = ctx.parent->m_hoveredRegionIndex ==
                         static_cast<int>(ctx.parent->m_clickRegions.size());   // addTextField's field
    char portBuf[8];
    snprintf(portBuf, sizeof(portBuf), "%d", HttpServer::getInstance().getPort());
    const unsigned long portColor = editing ? colorConfig.getAccent()
        : hovered ? colorConfig.getAccent() : serverEnabled ? colorConfig.getPrimary() : colorConfig.getMuted();
    ctx.addTextField(TR("Port"), editing ? hk.getCaptureText().c_str() : portBuf, portColor,
                     editing, editing ? static_cast<int>(hk.getCaptureCursor()) : -1,
                     SettingsHud::ClickRegion::WEB_SERVER_PORT_EDIT, "general.web_port", available);
    SettingsHud* settings = ctx.parent;
    ctx.parent->m_outline.custom(SettingsOutline::Kind::Text, TR("Port"), portBuf,
        "general.web_port", available, [settings](const nlohmann::json& ev) {
            const auto value = ev.find("value");
            if (value != ev.end() && value->is_string())
                settings->commitWebPort(value->get_ref<const std::string&>());
        });
}
#endif

void SettingsHud::renderGeneralIntegrations(SettingsLayoutContext& ctx,
                                            [[maybe_unused]] ColorConfig& colorConfig) {
#if GAME_HAS_STEAM_FRIENDS || GAME_HAS_DISCORD || GAME_HAS_HTTP_SERVER || GAME_HAS_ANALYTICS
    // === INTEGRATIONS SECTION ===
    ctx.addSectionHeading(TR("Integrations"));
#endif

    // The section's plain on/offs open it as boxes (beginToggles); the switches
    // that report a connection state (Steam, Discord, Web server) follow as boxes
    // with their status beside them, a row each, so "Connected" or "Error" has room.
    ctx.beginToggles(1 + (GAME_HAS_ANALYTICS ? 1 : 0));

    // Now playing: a greyed box in a build without WinRT, like Steam's N/A row.
    // What is playing shows on the widget and the Dash page.
    const bool mediaSupported = MediaManager::isSupported();
    ctx.addToggleControl(TR("Now playing"), SettingsHud::CycleControl::onOff(
        []() { return MediaManager::isSupported() && MediaManager::getInstance().isEnabled(); },
        [](bool on) { MediaManager::getInstance().setEnabled(on); }),
        mediaSupported, "general.now_playing");

#if GAME_HAS_ANALYTICS
    // Anonymous usage analytics (opt-out). "Usage survey" rather than
    // "Analytics", matching the installer's Privacy page (and Debian popcon,
    // which both borrow from). The INI key stays `analytics=` -- it is
    // persisted, and renaming it would orphan every existing setting for a
    // cosmetic gain. Opting OUT reports first: trackEvent() no-ops once
    // disabled, so a later call would be dropped and opt-outs never counted.
    // Off takes effect at once; On starts with the next launch's app_started.
    ctx.addToggleControl(TR("Usage survey"), SettingsHud::CycleControl::onOff(
        []() { return AnalyticsManager::getInstance().isEnabled(); }, [](bool on) {
            AnalyticsManager& analytics = AnalyticsManager::getInstance();
            if (!on && analytics.isEnabled()) analytics.trackEvent("analytics_disabled");
            analytics.setEnabled(on);
        }), true, "general.analytics");
#endif
    ctx.endColumns();


#if GAME_HAS_STEAM_FRIENDS
    // Steam Friends toggle (broadcast presence + read friends in-game)
    {
        // The standalone (non-Steam) build of the game doesn't load
        // steam_api64.dll, so the feature can't work. Show the control but
        // disabled (greyed, non-interactive) rather than hiding it, so players
        // can see the feature exists and what's needed to use it.
        const bool steamAvailable = SteamFriendsManager::isSteamRuntimeAvailable();

        // Value: Off (muted) / Connected green when actually hooked (the word the
        // Twitch/YouTube rows use) / On muted when enabled but Steam isn't ready
        // — a third state the primary/muted pair can't express, hence the colour
        // override. When the runtime is absent entirely the box renders disabled
        // (muted, no click region), which is what `enabled` already does.
        const char* statusText = Placeholders::NOT_AVAILABLE;
        unsigned long valueColor = colorConfig.getMuted();
        if (steamAvailable) {
            const bool steamEnabled = SteamFriendsManager::getInstance().isEnabled();
            const bool hooked =
                SteamFriendsManager::getInstance().getStatus() == SteamFriendsManager::Status::CONNECTED;
            statusText = steamEnabled ? (hooked ? TR("Connected") : TR("On")) : TR("Off");
            if (steamEnabled && hooked) valueColor = colorConfig.getPositive();
        }

        const SettingsHud::CycleControl steam = SettingsHud::CycleControl::onOff(
            &SteamFriendsManager::getInstance(), &SteamFriendsManager::isEnabled, &SteamFriendsManager::setEnabled);
        ctx.addToggleControl(TR("Steam"), steam, steamAvailable, "general.steam_friends", statusText, valueColor);
    }
#endif

#if GAME_HAS_DISCORD
    // Discord Rich Presence toggle.
    //
    // While CONNECTING the box greys and takes no click (clicking mid-connect
    // freezes the game). No headless test reaches
    // that state (Discord is compiled out of MXBMRP3_TEST_BUILD).
    {
        bool discordEnabled = DiscordManager::getInstance().isEnabled();
        DiscordManager::State discordState = DiscordManager::getInstance().getState();
        // The box goes dead during CONNECTING, to prevent a freeze.
        bool isConnecting = (discordState == DiscordManager::State::CONNECTING);

        // Off / Connected / Connecting / On (not available): the status the box
        // reports beside it, three states where on/off can only say two.
        const char* statusText;
        uint32_t statusColor;
        if (!discordEnabled) {
            statusText = TR("Off");
            statusColor = colorConfig.getMuted();
        } else {
            switch (discordState) {
                case DiscordManager::State::CONNECTED:
                    statusText = TR("Connected");
                    statusColor = colorConfig.getPositive();
                    break;
                case DiscordManager::State::CONNECTING:
                    statusText = TR("Connecting");
                    statusColor = colorConfig.getPrimary();
                    break;
                default:
                    statusText = TR("On");
                    statusColor = colorConfig.getMuted();
                    break;
            }
        }

        const SettingsHud::CycleControl discord = SettingsHud::CycleControl::onOff(
            &DiscordManager::getInstance(), &DiscordManager::isEnabled, &DiscordManager::setEnabled);
        ctx.addToggleControl(TR("Discord"), discord, /*enabled=*/!isConnecting, "general.discord",
                             statusText, statusColor);
    }
#endif

#if GAME_HAS_HTTP_SERVER
    // Web Server toggle
    {
        bool serverEnabled = HttpServer::getInstance().isEnabled();
        bool serverRunning = HttpServer::getInstance().isRunning();
        // Nothing to listen with (no Winsock; the browser build): N/A, greyed.
        const bool serverAvailable = PlatformCaps::has(PlatformCaps::Cap::LocalServer);

        // Off / On / Error -- a third state, so the value colour is overridden
        // (see the Discord row above). Port info moves to the note line below.
        std::string statusStr;
        uint32_t statusColor;
        if (!serverAvailable) {
            statusStr = Placeholders::NOT_AVAILABLE;
            statusColor = colorConfig.getMuted();
        } else if (!serverEnabled) {
            statusStr = TR("Off");
            statusColor = colorConfig.getMuted();
        } else if (serverRunning) {
            statusStr = TR("On");
            statusColor = colorConfig.getPositive();
        } else {
            statusStr = TR("Error");
            statusColor = colorConfig.getWarning();
        }

        const SettingsHud::CycleControl webServer = SettingsHud::CycleControl::onOff(
            &HttpServer::getInstance(), &HttpServer::isEnabled, &HttpServer::setEnabled);
        ctx.addToggleControl(TR("Web server"), webServer, serverAvailable, "general.web_server",
                             statusStr.c_str(), statusColor);

        // The port and the address it serves on ONE row: the port a short field
        // in the left column (five digits), the address beside it in the right,
        // where the boxes above start their second column.
        //
        // THE ADDRESS, always shown and a link only while the server is serving:
        // muted and unclickable otherwise. A row that existed only while serving
        // made everything below it JUMP as the server was toggled. addLinkRow owns
        // the style, so a link looks like a link wherever it appears; "Live
        // overlay" names it for Find without taking the room the URL needs.
        ctx.beginColumns(2, 2, GENERAL_LABEL_CHARS);
        renderWebPortRow(ctx, serverEnabled && serverAvailable, serverAvailable);
        {
            const std::string url = "http://localhost:"
                + std::to_string(HttpServer::getInstance().getPort());
            ctx.addLinkRow(TR("Live overlay"), url.c_str(),
                           SettingsHud::ClickRegion::OPEN_LINK_OVERLAY, 0.9f, serverRunning);
        }
        ctx.endColumns();
    }
#endif
}

// Static member function of SettingsHud
BaseHud* SettingsHud::renderTabGeneral(SettingsLayoutContext& ctx) {
    ctx.addTabTooltip("general");

    ColorConfig& colorConfig = ColorConfig::getInstance();

    renderGeneralPreferences(ctx, colorConfig);
    renderGeneralIntegrations(ctx, colorConfig);

    // === SESSION PROFILES SECTION ===
    ctx.addSectionHeading(TR("Session profiles"));

    // Auto-switch toggle
    ctx.addToggleControl(TR("Auto-switch"),
        SettingsHud::CycleControl::onOff(&ProfileManager::getInstance(), &ProfileManager::isAutoSwitchEnabled,
            &ProfileManager::setAutoSwitchEnabled),
        true, "general.auto_switch");

    // Copy profile target cycle - use standard cycle control for consistency
    {
        const char* targetName;
        int copyTarget = ctx.parent->m_copyTargetProfile;
        bool hasTarget = (copyTarget != -1);
        if (copyTarget == -1) {
            targetName = TR("Select");
        } else if (copyTarget == 4) {
            targetName = TR("All");
        } else {
            targetName = I18n::tr(ProfileManager::getInstance().getProfileName(static_cast<ProfileType>(copyTarget)));
        }
        // Select (no target), All, then every profile but the active one. UI state
        // only: nothing is written until the Copy button.
        auto targets = std::make_shared<std::vector<int>>();
        targets->push_back(-1);
        targets->push_back(4);
        const int activeIdx = static_cast<int>(ProfileManager::getInstance().getActiveProfile());
        for (int p = 0; p < static_cast<int>(ProfileType::COUNT); ++p) {
            if (p != activeIdx) targets->push_back(p);
        }
        SettingsHud* settings = ctx.parent;
        SettingsHud::CycleControl copy;
        copy.count = static_cast<int>(targets->size());
        copy.get = [targets, settings]() {
            for (size_t i = 0; i < targets->size(); ++i) {
                if ((*targets)[i] == settings->m_copyTargetProfile) return static_cast<int>(i);
            }
            return 0;
        };
        copy.set = [targets, settings](int i) {
            settings->m_copyConfirmed = false;   // an arm is for the target it was made on
            settings->m_copyTargetProfile = static_cast<int8_t>((*targets)[static_cast<size_t>(i)]);
        };
        copy.nameOf = [targets](int i) {
            const int t = (*targets)[static_cast<size_t>(i)];
            if (t == -1) return std::string(TR("Select"));
            if (t == 4) return std::string(TR("All"));
            return std::string(I18n::tr(ProfileManager::getInstance().getProfileName(static_cast<ProfileType>(t))));
        };
        ctx.addCycleControl(TR("Copy profile to"), targetName, copy,
            nullptr, true, !hasTarget, "general.copy_profile");

        // [Copy] button - centered like [Close] button
        ctx.addSpacing();
        ctx.addActionButton(ctx.parent->m_copyConfirmed ? TR("Confirm?") : TR("Copy"), 8,
                            SettingsHud::ClickRegion::COPY_BUTTON,
                            SettingsLayoutContext::ButtonRole::Accent, hasTarget,
                            "general.copy_button");
    }

    // === RESET SECTION ===
    ctx.addSectionHeading(TR("Reset"));
    {
        // TWO BUTTONS, not two radios plus a shared one: a radio row each, a gap,
        // and a Reset button whose meaning depends on which radio is lit spends four
        // rows to express two outcomes. A button per outcome is one row and says
        // which one you are about to get.
        //
        // The confirmation is ARMING: the first click lights that button and renames
        // it, the second performs it. The two-step (choose, then perform) is the
        // protection against a single stray click, and arming either disarms the
        // other so the two can never be lit at once. Both buttons are Negative:
        // neither of these is a safe act, and a pair where one wore the accent would
        // read as the default.
        const bool armProfile = ctx.parent->m_resetProfileConfirmed;
        const bool armAll = ctx.parent->m_resetAllConfirmed;
        ctx.addActionButtonPair(
            armProfile ? TR("Confirm?") : TR("Profile"),
            SettingsHud::ClickRegion::RESET_PROFILE_BUTTON,
            SettingsLayoutContext::ButtonRole::Negative, true,
            armAll ? TR("Confirm?") : TR("Everything"),
            SettingsHud::ClickRegion::RESET_ALL_BUTTON,
            SettingsLayoutContext::ButtonRole::Negative, true,
            /*labelChars=*/12, "general.reset_profile", "general.reset_all");
        // Inline notes draw at 0.9x font with NO wrapping, and the settings
        // width fits roughly 60 characters at that size — keep all three
        // variants under that or the tail runs off the panel background.
        ctx.addInlineNote(armProfile
            ? TR("Resets this profile's settings. Click again to confirm.")
            : armAll ? TR("Resets ALL profiles and globals. Click again to confirm.")
                     : TR("Profile resets this profile only; Everything resets all."));
    }

    // No active HUD for general settings
    return nullptr;
}

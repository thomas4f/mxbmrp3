// ============================================================================
// game/game_config.h
// Compile-time game selection and adapter configuration
// ============================================================================
// This header selects the appropriate game adapter based on preprocessor defines.
// Build configurations should define exactly one of:
//   - GAME_MXBIKES   (MX Bikes - motocross)
//   - GAME_GPBIKES   (GP Bikes - road racing motorcycles)
//   - GAME_WRS       (World Racing Series - cars)
//   - GAME_KRP       (Kart Racing Pro - karts)
//
// Each plugin target defines its own, in mxbmrp3/CMakeLists.txt:
//   mxb_add_plugin(mxbmrp3 GAME_MXBIKES mxb_api.cpp)
// ============================================================================
#pragma once

// ============================================================================
// Game Selection Validation
// ============================================================================

#if defined(GAME_MXBIKES)
    #define GAME_SELECTED 1
    #define GAME_NAME "MX Bikes"
    #define GAME_SHORT_NAME "MXB"
    #define GAME_DLO_NAME "mxbmrp3.dlo"
#endif

#if defined(GAME_GPBIKES)
    #ifdef GAME_SELECTED
        #error "Multiple game targets defined! Only one of GAME_MXBIKES, GAME_GPBIKES, GAME_WRS, GAME_KRP may be defined."
    #endif
    #define GAME_SELECTED 1
    #define GAME_NAME "GP Bikes"
    #define GAME_SHORT_NAME "GPB"
    #define GAME_DLO_NAME "mxbmrp3_gpb.dlo"
#endif

#if defined(GAME_WRS)
    #ifdef GAME_SELECTED
        #error "Multiple game targets defined! Only one of GAME_MXBIKES, GAME_GPBIKES, GAME_WRS, GAME_KRP may be defined."
    #endif
    #define GAME_SELECTED 1
    #define GAME_NAME "World Racing Series"
    #define GAME_SHORT_NAME "WRS"
    #define GAME_DLO_NAME "mxbmrp3_wrs.dlo"
#endif

#if defined(GAME_KRP)
    #ifdef GAME_SELECTED
        #error "Multiple game targets defined! Only one of GAME_MXBIKES, GAME_GPBIKES, GAME_WRS, GAME_KRP may be defined."
    #endif
    #define GAME_SELECTED 1
    #define GAME_NAME "Kart Racing Pro"
    #define GAME_SHORT_NAME "KRP"
    #define GAME_DLO_NAME "mxbmrp3_krp.dlo"
#endif

// Default to MX Bikes if no game specified (for backward compatibility)
#ifndef GAME_SELECTED
    #define GAME_MXBIKES
    #define GAME_NAME "MX Bikes"
    #define GAME_SHORT_NAME "MXB"
    #define GAME_DLO_NAME "mxbmrp3.dlo"
    #pragma message("Warning: No game target defined. Defaulting to GAME_MXBIKES. Define GAME_MXBIKES, GAME_GPBIKES, GAME_WRS, or GAME_KRP for explicit selection.")
#endif

// ============================================================================
// Include Game-Specific Headers and Adapters
// ============================================================================

#if defined(GAME_MXBIKES)
    #include "../vendor/piboso/mxb_api.h"
    #include "adapters/mxbikes_adapter.h"
    namespace Game = Adapters::MXBikes;
#elif defined(GAME_GPBIKES)
    #include "../vendor/piboso/gpb_api.h"
    #include "adapters/gpbikes_adapter.h"
    namespace Game = Adapters::GPBikes;
#elif defined(GAME_WRS)
    #include "../vendor/piboso/wrs_api.h"
    #include "adapters/wrs_adapter.h"
    namespace Game = Adapters::WRS;
#elif defined(GAME_KRP)
    #include "../vendor/piboso/krp_api.h"
    #include "adapters/krp_adapter.h"
    namespace Game = Adapters::KRP;
#endif

// ============================================================================
// Convenience Aliases
// ============================================================================

// The active game adapter type - use Game::Adapter in code
// Example: Unified::TelemetryData telem = Game::Adapter::toTelemetry(rawData);

// ============================================================================
// Feature Detection Macros
// ============================================================================
// These allow compile-time conditional code for game-specific features

// Speed trap in RaceLap (all except MX Bikes)
#if defined(GAME_GPBIKES) || defined(GAME_WRS) || defined(GAME_KRP)
    #define GAME_HAS_RACE_SPEED 1
#else
    #define GAME_HAS_RACE_SPEED 0
#endif

// Track temperature (all except MX Bikes)
#if defined(GAME_GPBIKES) || defined(GAME_WRS) || defined(GAME_KRP)
    #define GAME_HAS_TRACK_TEMP 1
#else
    #define GAME_HAS_TRACK_TEMP 0
#endif

// Session series (KRP only)
#if defined(GAME_KRP)
    #define GAME_HAS_SESSION_SERIES 1
#else
    #define GAME_HAS_SESSION_SERIES 0
#endif

// ECU/Traction Control (GP Bikes only)
#if defined(GAME_GPBIKES)
    #define GAME_HAS_ECU 1
#else
    #define GAME_HAS_ECU 0
#endif

// Rider stance, standing or seated (MX Bikes Beta 21f and newer: the widget
// waits until the game sends one -- core/rider_stance.h)
#if defined(GAME_MXBIKES)
    #define GAME_HAS_RIDER_STANCE 1
#else
    #define GAME_HAS_RIDER_STANCE 0
#endif

// Pit-lane speed limiter (GP Bikes only — MX Bikes/KRP don't report it)
#if defined(GAME_GPBIKES)
    #define GAME_HAS_PIT_LIMITER 1
#else
    #define GAME_HAS_PIT_LIMITER 0
#endif

// Tyre temperature data (GP Bikes only)
#if defined(GAME_GPBIKES)
    #define GAME_HAS_TYRE_TEMP 1
#else
    #define GAME_HAS_TYRE_TEMP 0
#endif

// Penalty clear/change (GP Bikes, WRS). KRP's API sends penalties but no
// clear/change (krp_api.h m_iCommunication); the flag is still 1 for it.
#if defined(GAME_GPBIKES) || defined(GAME_WRS) || defined(GAME_KRP)
    #define GAME_HAS_PENALTY_MANAGEMENT 1
#else
    #define GAME_HAS_PENALTY_MANAGEMENT 0
#endif

// Rolling start (WRS, KRP)
#if defined(GAME_WRS) || defined(GAME_KRP)
    #define GAME_HAS_ROLLING_START 1
#else
    #define GAME_HAS_ROLLING_START 0
#endif

// Crashed state in TrackPosition (MX Bikes, GP Bikes)
#if defined(GAME_MXBIKES) || defined(GAME_GPBIKES)
    #define GAME_HAS_CRASH_STATE 1
#else
    #define GAME_HAS_CRASH_STATE 0
#endif

// Vehicle lean angle in RaceVehicleData (bikes only)
#if defined(GAME_MXBIKES) || defined(GAME_GPBIKES)
    #define GAME_HAS_LEAN_ANGLE 1
#else
    #define GAME_HAS_LEAN_ANGLE 0
#endif

// Steering input in RaceVehicleData (cars/karts only)
#if defined(GAME_WRS) || defined(GAME_KRP)
    #define GAME_HAS_STEER_INPUT 1
#else
    #define GAME_HAS_STEER_INPUT 0
#endif

// 4-sector timing (GP Bikes has 3 splits = 4 sectors)
#if defined(GAME_GPBIKES)
    #define GAME_SECTOR_COUNT 4
#else
    #define GAME_SECTOR_COUNT 3
#endif

// Achievements, the Prestige trade and the badge widget (MX Bikes only). The
// catalogue is written against MX Bikes: two thirds of its rows are that game's
// racing, conduct and freestyle, and the ones that survive elsewhere are the
// generic mileage counters -- a page of those alone is not the feature. Off, the
// manager registers no rows, so nothing evaluates, nothing is earned and nothing
// is written; the two widgets and the settings tab go with it.
#if defined(GAME_MXBIKES)
    #define GAME_HAS_ACHIEVEMENTS 1
#else
    #define GAME_HAS_ACHIEVEMENTS 0
#endif

// External lap records providers (CBR, MXB-Ranked - MX Bikes only)
#if defined(GAME_MXBIKES)
    #define GAME_HAS_RECORDS_PROVIDER 1
#else
    #define GAME_HAS_RECORDS_PROVIDER 0
#endif

// MX Bikes HTML-UI's Settings > Plugins page (core/html_ui_bridge.h): a third-
// party plugin for MX Bikes only. Connected to only when the game already loaded it.
#if defined(GAME_MXBIKES)
    #define GAME_HAS_HTML_UI 1
#else
    #define GAME_HAS_HTML_UI 0
#endif

// Outside riders: another plugin's riders joined to the game's field, from a
// shared memory block in the format we own (sdk/mxbmrp3_outside_riders.h).
// MX Bikes only: the block carries MX Bikes struct layouts.
#if defined(GAME_MXBIKES)
    #define GAME_HAS_OUTSIDE_RIDERS 1
#else
    #define GAME_HAS_OUTSIDE_RIDERS 0
#endif

// Callback-tape recorder (writes the raw PiBoSo callback stream to a .tape for
// headless replay in the test harness). MX Bikes only: the tape format is the
// MX Bikes SPlugins* struct layout and the integration harness (tape.h) replays
// MX Bikes tapes. Off by default at runtime; a developer opts in via the hidden
// [Recorder] enabled=1 INI key (no HUD, no hotkey). Ships in the DLL but dormant.
#if defined(GAME_MXBIKES)
    #define GAME_HAS_RECORDER 1
#else
    #define GAME_HAS_RECORDER 0
#endif

// Discord Rich Presence (MX Bikes only - requires separate Discord app per game)
// MXBMRP3_TEST_BUILD: the headless cross-platform (mingw/Wine) test build turns
// off the Windows-only integrations that don't cross-compile cleanly and don't
// touch the data pipeline under test — Discord IPC (win32 thread-handle cast) and
// Aptabase analytics. Steam friends stays on: its SEH FFI wrappers are made
// portable in-source, and its runtime hook is inert when steam_api64.dll is
// absent (as under Wine). Never defined by any shipping (MSVC) configuration.
#if defined(GAME_MXBIKES) && !defined(MXBMRP3_TEST_BUILD)
    #define GAME_HAS_DISCORD 1
#else
    #define GAME_HAS_DISCORD 0
#endif

// Steam friends (read friends' rich presence for the Friends HUD). NOT a
// per-game feature: every supported PiBoSo game ships on Steam and loads
// steam_api64.dll, which we hook rather than initializing Steam ourselves.
// The standalone (non-Steam) build of a game doesn't load steam_api64.dll -
// that's a runtime distinction (SteamFriendsManager::isSteamRuntimeAvailable),
// not a compile-time one (the same .dlo serves both), so the control shows
// disabled there rather than being compiled out.
#if defined(GAME_MXBIKES) || defined(GAME_GPBIKES) || defined(GAME_KRP)
    #define GAME_HAS_STEAM_FRIENDS 1
#else
    #define GAME_HAS_STEAM_FRIENDS 0
#endif

// Embedded HTTP server for web overlay
#if defined(GAME_MXBIKES) || defined(GAME_GPBIKES) || defined(GAME_KRP)
    #define GAME_HAS_HTTP_SERVER 1
#else
    #define GAME_HAS_HTTP_SERVER 0
#endif

// Anonymous usage analytics (privacy-friendly install/active-user counting via
// Aptabase). Game-agnostic; enabled for the shipping targets. WRS is stubbed.
#if (defined(GAME_MXBIKES) || defined(GAME_GPBIKES) || defined(GAME_KRP)) && !defined(MXBMRP3_TEST_BUILD)
    #define GAME_HAS_ANALYTICS 1
#else
    #define GAME_HAS_ANALYTICS 0
#endif

// FMX trick detection and scoring (motorbike games only - doesn't apply to karts)
#if defined(GAME_MXBIKES) || defined(GAME_GPBIKES)
    #define GAME_HAS_FMX 1
#else
    #define GAME_HAS_FMX 0
#endif

// A wheelie (bikes only): a kart's angle is always 0 (run_telemetry_handler),
// so the Wheelie deck and widget would only ever read 0 degrees there.
#if defined(GAME_MXBIKES) || defined(GAME_GPBIKES)
    #define GAME_HAS_WHEELIE 1
#else
    #define GAME_HAS_WHEELIE 0
#endif

// Vehicle has suspension (bikes only). Karts have a rigid chassis, so the
// helmet overlay sources its tilt/vibration signals from chassis-local
// acceleration instead of suspension length / lean angle.
#if defined(GAME_MXBIKES) || defined(GAME_GPBIKES)
    #define GAME_HAS_SUSPENSION 1
#else
    #define GAME_HAS_SUSPENSION 0
#endif

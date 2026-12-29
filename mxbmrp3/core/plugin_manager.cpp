// ============================================================================
// core/plugin_manager.cpp
// Main entry point and coordinator for all plugin lifecycle events
// ============================================================================
#include "plugin_manager.h"
#include "first_send_gate.h"
#include "html_ui_bridge.h"
#include "outside_riders_reader.h"
#include "plugin_constants.h"
#include "plugin_data.h"
#include "plugin_utils.h"
#include "../diagnostics/environment_report.h"
#include "../diagnostics/logger.h"
#include "../diagnostics/timer.h"
#include "hud_manager.h"
#include "../hud/benchmark_widget.h"
#include "settings_manager.h"
#include "input_manager.h"
#include "mouse_wheel.h"
#include "hotkey_manager.h"
#include "plugin_thread.h"
#include "asset_manager.h"
#include "../handlers/draw_handler.h"
#include "../handlers/event_handler.h"
#include "../handlers/race_event_handler.h"
#include "../handlers/race_session_handler.h"
#include "../handlers/race_entry_handler.h"
#include "../handlers/race_lap_handler.h"
#include "../handlers/race_split_handler.h"
#include "../handlers/race_classification_handler.h"
#include "../handlers/race_track_position_handler.h"
#include "../handlers/race_communication_handler.h"
#include "../handlers/run_handler.h"
#include "../handlers/run_lap_handler.h"
#include "../handlers/run_split_handler.h"
#include "../handlers/run_telemetry_handler.h"
#include "../handlers/track_centerline_handler.h"
#include "../handlers/race_vehicle_data_handler.h"
#include "../handlers/spectate_handler.h"
#include "tracked_riders_manager.h"
#include "rumble_profile_manager.h"
#include "xinput_reader.h"
#include "stats_manager.h"
#include "pb_trace_store.h"
#include "atomic_file_writer.h"
#include "update_checker.h"
#include "twitch_chat_manager.h"
#include "youtube_chat_manager.h"
#include "update_downloader.h"
#include "spotter_manager.h"
#if GAME_HAS_DISCORD
#include "discord_manager.h"
#endif
#include "media_manager.h"
#if GAME_HAS_STEAM_FRIENDS
#include "steam_friends_manager.h"
#endif
#if GAME_HAS_HTTP_SERVER
#include "http_server.h"
#endif
#if GAME_HAS_ANALYTICS
#include "analytics_manager.h"
#endif
#if GAME_HAS_RECORDER
#include "event_recorder.h"
#endif
#include "crash_handler.h"
#include "crash_context.h"
#include <cstring>
#include <vector>
#include <windows.h>

using namespace PluginConstants;

// RAII helper macro to automatically measure and accumulate callback execution time
// Also records per-callback timing for the benchmark widget when active
// Usage: Add ACCUMULATE_CALLBACK_TIME(name) at the start of any plugin callback
#define ACCUMULATE_CALLBACK_TIME_NAMED(callbackName) \
    static int _cbIdx = -1; \
    struct _ScopedCallbackTimer { \
        long long _start; \
        int _idx; \
        _ScopedCallbackTimer(int& idx) : _start(DrawHandler::getCurrentTimeUs()), _idx(idx) { \
            auto& bm = PluginData::getInstance().getBenchmarkMetrics(); \
            if (idx < 0 || idx >= bm.callbackCount) { idx = bm.registerCallback(callbackName); } \
            _idx = idx; \
        } \
        ~_ScopedCallbackTimer() { \
            long long elapsed = DrawHandler::getCurrentTimeUs() - _start; \
            DrawHandler::accumulateCallbackTime(elapsed); \
            auto& bm = PluginData::getInstance().getBenchmarkMetrics(); \
            if (bm.active && _idx >= 0) { bm.recordCallback(_idx, elapsed); } \
        } \
    } _cbtimer(_cbIdx)

// Backward-compatible version (no per-callback recording)
#define ACCUMULATE_CALLBACK_TIME() \
    struct _ScopedCallbackTimerSimple { \
        long long _start; \
        _ScopedCallbackTimerSimple() : _start(DrawHandler::getCurrentTimeUs()) {} \
        ~_ScopedCallbackTimerSimple() { DrawHandler::accumulateCallbackTime(DrawHandler::getCurrentTimeUs() - _start); } \
    } _cbtimer

PluginManager::PluginManager() {
    m_savePath[0] = '\0';
}

PluginManager& PluginManager::getInstance() {
    static PluginManager instance;
    return instance;
}

PluginManager::~PluginManager() {
    // Static-teardown backstop. This only does real work when the game process
    // tears down the DLL WITHOUT having called the Shutdown() export (host
    // crashed elsewhere, process killed, or an unload without Shutdown) — on
    // the normal path shutdown() already ran and this early-returns.
    //
    // Do NOT call the orchestrated shutdown() from here. PluginManager is the
    // FIRST singleton constructed (every DLL export routes through
    // getInstance()), so its atexit destructor runs LAST — by the time we get
    // here, StatsManager, PluginData, RumbleProfileManager and the rest are
    // already destructed, and reaching into them is use-after-destruction
    // (shutdown() from here faults inside StatsManager::save() and inside
    // PluginData::getStanding() via tryRecordRaceFinish). Pinned by
    // teardown_test.cpp.
    //
    // Nothing else is needed here: every singleton owns its own teardown
    // backstop for this path (~HudManager shutdownInternal(allowSave=false),
    // ~PluginThread / ~XInputReader / the disk writer spin-then-detach, ~HttpServer /
    // ~DiscordManager / ~AnalyticsManager / ~UpdateChecker joining their own
    // threads, ~EventRecorder finalizing the tape; ~Logger flushes after all
    // of THOSE — Logger is constructed before every singleton except us, so
    // it outlives them all, but NOT this destructor). The one thing no
    // destructor owns is the process-wide SEH filter — uninstall it so an
    // unloaded DLL can't leave a dangling filter pointing into unmapped
    // memory. Never log here: ~Logger has ALREADY run by the time we execute
    // (we are destroyed last), and even if it hadn't, a thread killed by
    // ExitProcess may hold the Logger mutex (the same reason the SEH filter
    // never logs).
    if (m_bShutdown) return;
    m_bShutdown = true;
    // Guarded like the call site in initialize(): uninstall() only touches POD
    // statics and cannot throw today, but a throw escaping a destructor during
    // _execute_onexit_table is precisely the failure mode this destructor exists
    // to avoid, and there is no outer handler here.
    try { CrashHandler::uninstall(); } catch (...) {}
}

void PluginManager::initialize(const char* savePath) {
    // Initialize logger first (so we can log everything else)
    Logger::getInstance().initialize(savePath);
    // The PC, for reports diagnosed from the log alone; the GPU and what is
    // loaded in the game follow at the first frame (handleDraw).
    EnvironmentReport::logStartup();

    // Install crash handler immediately after the logger so any unhandled
    // hardware fault (AV, stack overflow, divide-by-zero) writes a
    // minidump before the host dies. This doesn't prevent crashes — it
    // just gives us a .dmp to debug from.
    CrashHandler::install(savePath);
    // Plugins loaded before this one; refreshed at each event start, when the
    // game has loaded them all.
    CrashContext::refreshAddons();

    // From here on we hold a process-wide unhandled-exception filter
    // pointing into this DLL. If init throws and the game unloads us
    // (Startup returns -1), that filter would be left dangling in
    // unmapped memory — and the next host-side fault anywhere in the
    // process would jump to garbage, which is exactly the failure mode
    // this guard is meant to prevent. Catch + uninstall + rethrow so init
    // is transactional w.r.t. the SEH filter.
    try {

    // The disk writer: every persisted file, and the log, reach the disk on its
    // thread from here on. First, so the saves the managers below make at launch
    // are already off the game thread.
    AtomicFileWriter::start();

    // Discover assets (syncs user overrides, then scans plugin data directory)
    // Must happen before HudManager::initialize() which sets up resources
    AssetManager::getInstance().discoverAssets(savePath);

    // Initialize components
    InputManager::getInstance().initialize();
    HotkeyManager::getInstance().initialize();
    HudManager::getInstance().initialize();   // loads settings (sets the [Recorder] enabled flag)
    // MX Bikes HTML-UI's Settings > Plugins page, if the game already loaded it
    // (never loaded from here); EventInit looks again for a later load.
    HtmlUiBridge::attach();
#if GAME_HAS_RECORDER
    // Hidden dev tool: if [Recorder] enabled=1, open a fresh session tape now —
    // before any EventInit/telemetry/race callbacks arrive — and record Startup.
    // No-op (and zero cost) when disabled, which is the default.
    EventRecorder::getInstance().beginSessionRecording(savePath);
#endif

#if GAME_HAS_DISCORD
    // Initialize Discord Rich Presence (runs in background thread)
    DiscordManager::getInstance().initialize();
#endif

    // Now playing (GSMTC): starts its worker if the saved setting is on.
    MediaManager::getInstance().initialize();

#if GAME_HAS_STEAM_FRIENDS
    // Steam friends: hooks the game's already-loaded steam_api64.dll (safe no-op
    // if absent); the periodic friend scan runs on its own worker.
    SteamFriendsManager::getInstance().initialize();
#endif

#if GAME_HAS_HTTP_SERVER
    // Initialize HTTP server (starts if enabled via settings)
    HttpServer::getInstance().initialize(savePath);
#endif

    // Start the XInput I/O thread once settings (controller index / rumble config) are
    // loaded, so all XInputGetState/XInputSetState runs off the game/worker thread. A
    // degraded controller driver can then never stall whichever thread drives telemetry.
    XInputReader::getInstance().startIoThread();

    // Experimental: spawn the plugin worker thread LAST, once all singletons above
    // are initialized and settings (the [Advanced] pluginThread flag) are loaded.
    // A no-op unless the flag is on. From here, callbacks + the HUD render build run
    // off the game thread. See core/plugin_thread.{h,cpp}.
    PluginThread::getInstance().start();

    DEBUG_INFO("PluginManager initialized");

    } catch (...) {
        // Roll back anything that may have spawned background threads
        // before the throw. The C++ exception barrier at the DLL boundary
        // (API_GUARD_CATCH in Startup) returns -1 on rethrow, which makes
        // the game unload our DLL. If Discord's connection thread or
        // HttpServer's listen thread is still alive at that point, it
        // outlives the DLL's mapped memory and faults the next time it
        // executes an instruction. Both shutdown() methods early-exit
        // cleanly if their thread wasn't spawned yet.
        //
        // INVARIANT: this list must cover every background thread spawned
        // during initialize() above. Currently HttpServer + DiscordManager
        // + AnalyticsManager (its beacon + custom-event-worker threads, both
        // joined by AnalyticsManager::shutdown()) + the AtomicFileWriter
        // disk writer + UpdateChecker (the startup check: HudManager::
        // initialize() -> SettingsManager::loadSettings() ->
        // checkForUpdates(), whenever update checks are on).
        // UpdateDownloader/RecordsHud start their threads
        // later via user action, and the Twitch and YouTube chat workers on
        // the first Draw that finds their chat enabled, so they're not relevant here. If you add
        // another initialize() call that spawns a thread, add its
        // shutdown() here.
        //
        // Each rollback step runs in its own try/catch so a throw from one
        // shutdown() doesn't skip the rest. Leaving a thread alive past
        // DLL unload (the game does that on our -1 return) crashes the host
        // when the thread next executes any instruction — much worse than
        // a swallowed shutdown exception.
        FirstSendGate::getInstance().open();   // release web workers before their joins
        try { PluginThread::getInstance().stop(); } catch (...) {}
        try { XInputReader::getInstance().stopIoThread(); } catch (...) {}
#if GAME_HAS_ANALYTICS
        try { AnalyticsManager::getInstance().shutdown(); } catch (...) {}
#endif
#if GAME_HAS_HTTP_SERVER
        try { HttpServer::getInstance().shutdown(); } catch (...) {}
#endif
        // Closes the in-flight request's handles, joins the worker and drops
        // its completion callback; a no-op when no check was started.
        try { UpdateChecker::getInstance().shutdown(); } catch (...) {}
#if GAME_HAS_DISCORD
        try { DiscordManager::getInstance().shutdown(); } catch (...) {}
#endif
        try { MediaManager::getInstance().shutdown(); } catch (...) {}
#if GAME_HAS_STEAM_FRIENDS
        // Joins the friend-scan worker and clears any presence initialize()
        // published, so a failed init leaves neither a live thread nor stale
        // rich presence in Steam.
        try { SteamFriendsManager::getInstance().shutdown(); } catch (...) {}
#endif
        // Drains whatever the steps above queued, then joins.
        try { AtomicFileWriter::stop(); } catch (...) {}
        try { CrashHandler::uninstall(); } catch (...) {}
        throw;
    }
}

void PluginManager::shutdown() {
    if (m_bShutdown) return;
    m_bShutdown = true;
    DEBUG_INFO("PluginManager shutdown");
    // First: HTML-UI must not call into the settings while they are torn down.
    HtmlUiBridge::detach();
    OutsideRiders::detach();
    // Overlays opened mid-session (an overlay's hotkey) load after the first
    // frame's module list; name them while the log is still open.
    EnvironmentReport::logLateModules();

    // Before any worker is joined: a web worker waiting its turn behind the
    // process's first request (first_send_gate.h) is released now, so no join
    // below sits out that wait.
    FirstSendGate::getInstance().open();

    // Stop the plugin worker thread FIRST (before any singleton it touches is torn
    // down). stop() joins it and then drains any still-queued callbacks inline, so
    // PluginData is consistent for the stats/settings saves below. No-op if off.
    PluginThread::getInstance().stop();

    // Then stop the XInput I/O thread — AFTER the plugin worker, since that worker is
    // what posts rumble / reads the controller snapshot in threaded mode. stopIoThread
    // joins it and sends a final motors-off so the pad doesn't keep buzzing.
    XInputReader::getInstance().stopIoThread();

#if GAME_HAS_RECORDER
    // Finalize the callback tape on the clean shutdown path (records the Shutdown
    // event and updates the header). Self-contained (own FILE* only). If the game
    // exits without calling Shutdown(), ~EventRecorder still finalizes the tape.
    EventRecorder::getInstance().recordShutdown();
    EventRecorder::getInstance().stopRecording();
#endif

#if GAME_HAS_ANALYTICS
    // Join the one-shot usage beacon thread (cancels any in-flight POST).
    AnalyticsManager::getInstance().shutdown();
#endif
#if GAME_HAS_HTTP_SERVER
    // Shutdown network threads first (these may have blocking I/O)
    HttpServer::getInstance().shutdown();
#endif
    UpdateChecker::getInstance().shutdown();
    UpdateDownloader::getInstance().shutdown();
    // Cancel the in-flight request and join each stream chat worker.
    TwitchChatManager::getInstance().shutdown();
    YouTubeChatManager::getInstance().shutdown();

    // Join the spotter audio worker and stop any playing cue. Interrupts a
    // speech mid-sentence (~50ms), so this never waits out a phrase.
    SpotterManager::getInstance().shutdown();

#if GAME_HAS_DISCORD
    // Shutdown Discord Rich Presence (clears presence from Discord)
    DiscordManager::getInstance().shutdown();
#endif

    // Join the Now playing worker (each GSMTC call it may be in is bounded).
    MediaManager::getInstance().shutdown();

#if GAME_HAS_STEAM_FRIENDS
    // Clear our Steam rich presence
    SteamFriendsManager::getInstance().shutdown();
#endif

    // A Benchmark profiler still running writes its report: quitting with it on
    // used to throw the capture away. Before PluginData::clear() (the report reads
    // the track and grid) and AtomicFileWriter::stop() (which writes it).
    if (BenchmarkWidget* bench = HudManager::getInstance().getBenchmarkWidget()) bench->saveStint();

    // Save rumble profiles before shutdown
    RumbleProfileManager::getInstance().save();

    // Record race finish if player quit mid-race (ALT-F4, etc.) and save stats
    StatsManager::getInstance().tryRecordRaceFinish(PluginData::getInstance(), /*final=*/true);
    StatsManager::getInstance().recordSessionEnd();
    // The setup as it stands, before the stats file is written below: the
    // settings save inside HudManager::shutdown() observes too, but it runs
    // after this write and anything it noticed would wait for the next run.
    StatsManager::getInstance().exploration().observeSettings(HudManager::getInstance());
    StatsManager::getInstance().save();   // the PB gap traces flush with the stats

    // Shutdown HUD manager — the backstop that persists any deferred settings
    // changes not yet flushed on leave-track.
    HudManager::getInstance().shutdown();

    // Out of the game window before anything else can unload (core/mouse_wheel.h)
    MouseWheel::getInstance().release();

    // Shutdown input manager
    InputManager::getInstance().shutdown();

    // Clear plugin data store
    PluginData::getInstance().clear();

    // Every save above (rumble, stats, PB traces, settings) was handed to the disk
    // writer; stop() writes what is still queued and joins its thread. After the
    // last save, before the logger: from here on the log writes inline.
    AtomicFileWriter::stop();

    // Restore the previous unhandled exception filter — if our DLL is
    // about to unload, leaving a dangling filter pointing into freed
    // memory would itself become a crash bomb.
    CrashHandler::uninstall();

    // Shutdown logger last (so we can log everything else)
    Logger::getInstance().shutdown();
}

int PluginManager::handleStartup(const char* savePath) {
    // Safety: Check for null pointer from API
    if (savePath != nullptr) {
        strncpy_s(m_savePath, sizeof(m_savePath), savePath, sizeof(m_savePath) - 1);
        m_savePath[sizeof(m_savePath) - 1] = '\0';
    } else {
        m_savePath[0] = '\0';
    }

    // Initialize with savePath (Logger is initialized first and will log startup info)
    initialize(m_savePath);

    // Load tracked riders from disk
    TrackedRidersManager::getInstance().load(m_savePath);

    // Load rumble profiles from disk
    RumbleProfileManager::getInstance().load(m_savePath);

    // Load unified stats from disk (includes PB, odometer, and track/bike stats)
    StatsManager::getInstance().load(m_savePath);
    // The settings migration that needs the prestige level (settings_manager.h).
    SettingsManager::getInstance().settlePrestigeDefault(HudManager::getInstance());
    // The all-time PB gap traces live beside the stats file (core/pb_trace_store.h).
    PbTraceStore::getInstance().load(m_savePath);

#if GAME_HAS_ANALYTICS
    // Fire the anonymous usage beacon (background thread, fire-and-forget).
    // Must run AFTER settings load (HudManager::initialize, inside initialize()
    // above) so the enabled flag and HUD visibility reflect the user's config,
    // and AFTER the stats load just above: the ping carries the achievement
    // tiers, and built before that load every install reported zero of them
    // (1.30.0's first pings did). buildEventBody() warns if this order slips.
    AnalyticsManager::getInstance().initialize(m_savePath);
#endif

    if (savePath != nullptr) {
        DEBUG_INFO_F("Startup called with save path: %s", savePath);
    } else {
        DEBUG_WARN("Startup called with NULL save path");
    }

    // NOTE: API docs say -1 = disable is valid, but game rejects it and unloads plugin
    // CHANGE TELEMETRY RATE HERE: Options are TELEMETRY_RATE_10HZ, _20HZ, _50HZ, _100HZ
    return TELEMETRY_RATE_100HZ;
}

void PluginManager::handleShutdown() {
    SCOPED_TIMER_THRESHOLD("Plugin::handleShutdown", 1000);
    DEBUG_INFO("=== Shutdown ===");
    shutdown();
    m_savePath[0] = '\0';
}

// NOTE on the `psX && offload(...)` routing pattern used by the handlers below:
// a NULL-arg callback falls through to the synchronous call on the GAME thread
// even in plugin-thread mode. That is only safe because every handler null-checks
// its argument before touching any state — an invariant held by convention at
// each of these call sites. A new handler that does unconditional work on a null
// arg would reintroduce a cross-thread PluginData mutation; keep the null-check
// first, or drop null events explicitly when the worker is enabled.
void PluginManager::handleEventInit(Unified::VehicleEventData* psEventData) {
    if (psEventData && PluginThread::getInstance().offload(this, &PluginManager::handleEventInit, *psEventData)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("EventInit");
    SCOPED_TIMER_THRESHOLD("Plugin::handleEventInit", 100);
    DEBUG_INFO("=== Event Init ===");

    HtmlUiBridge::attach();   // the game may have loaded HTML-UI after this plugin
    Handlers::handleEventInit(psEventData);
}

void PluginManager::handleEventDeinit() {
    if (PluginThread::getInstance().offload(this, &PluginManager::handleEventDeinit)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("EventDeinit");
    SCOPED_TIMER_THRESHOLD("Plugin::handleEventDeinit", 100);
    DEBUG_INFO("=== Event Deinit ===");

    Handlers::handleEventDeinit();
}

void PluginManager::handleRunInit(Unified::SessionData* psSessionData) {
    if (psSessionData && PluginThread::getInstance().offload(this, &PluginManager::handleRunInit, *psSessionData)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RunInit");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRunInit", 100);
    DEBUG_INFO("=== Run Init ===");

    Handlers::handleRunInit(psSessionData);
}

void PluginManager::handleRunDeinit() {
    if (PluginThread::getInstance().offload(this, &PluginManager::handleRunDeinit)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RunDeinit");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRunDeinit", 100);
    DEBUG_INFO("=== Run Deinit ===");

    Handlers::handleRunDeinit();
}

void PluginManager::handleRunStart() {
    if (PluginThread::getInstance().offload(this, &PluginManager::handleRunStart)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RunStart");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRunStart", 100);
    DEBUG_INFO("=== Run Start ===");

    Handlers::handleRunStart();
}

void PluginManager::handleRunStop() {
    if (PluginThread::getInstance().offload(this, &PluginManager::handleRunStop)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RunStop");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRunStop", 100);
    DEBUG_INFO("=== Run Stop ===");

    Handlers::handleRunStop();

    // Window refresh and HUD validation happen automatically
    // when the cursor is re-enabled (see InputManager::updateFrame)
}

void PluginManager::handleRunLap(Unified::PlayerLapData* psLapData) {
    if (psLapData && PluginThread::getInstance().offload(this, &PluginManager::handleRunLap, *psLapData)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RunLap");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRunLap", 500);
    DEBUG_INFO("=== Run Lap ===");

    Handlers::handleRunLap(psLapData);
}

void PluginManager::handleRunSplit(Unified::PlayerSplitData* psSplitData) {
    if (psSplitData && PluginThread::getInstance().offload(this, &PluginManager::handleRunSplit, *psSplitData)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RunSplit");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRunSplit", 500);
    DEBUG_INFO("=== Run Split ===");

    Handlers::handleRunSplit(psSplitData);
}

void PluginManager::handleRunTelemetry(Unified::TelemetryData* psTelemetryData) {
    if (psTelemetryData && PluginThread::getInstance().offload(this, &PluginManager::handleRunTelemetry, *psTelemetryData)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RunTelemetry");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRunTelemetry", 100);
    // Skip logging (high-frequency event - runs at telemetry rate)

    // Delegate to handler
    Handlers::handleRunTelemetry(psTelemetryData);
}

int PluginManager::handleDrawInit(int* piNumSprites, char** pszSpriteName, int* piNumFonts, char** pszFontName) {
    SCOPED_TIMER_THRESHOLD("Plugin::handleDrawInit", 1000);
    DEBUG_INFO("=== Draw Init ===");

    // Safety: Check for null pointers from API
    if (piNumSprites == nullptr || pszSpriteName == nullptr ||
        piNumFonts == nullptr || pszFontName == nullptr) {
        DEBUG_WARN("handleDrawInit called with NULL pointer(s)");
        return 0;
    }

    // Delegate resource initialization to HudManager
    return HudManager::getInstance().initializeResources(piNumSprites, pszSpriteName, piNumFonts, pszFontName);
}

void PluginManager::handleDraw(int iState, int* piNumQuads, void** ppQuad, int* piNumString, void** ppString) {
    // Once per launch: the first point the game's GL context is current on this
    // thread, in both render modes. Returns on its own flag every later frame.
    EnvironmentReport::logFirstFrame();

    // Apply any live mode switch first (game thread). A RELOAD_CONFIG hotkey that
    // flipped [Advanced] pluginThread starts/stops the worker here, so legacy<->threaded
    // can change without a game restart. No-op when the flag already matches.
    PluginThread& pt = PluginThread::getInstance();
    pt.reconcileEnabled();

    // Threaded mode: the game thread does NO HUD work here. Ask the worker to build
    // this frame (non-blocking) and hand back the most recently finished, triple-
    // buffered frame. A hiccup on our side can never stall the game's Draw.
    if (pt.enabled()) {
        if (piNumQuads == nullptr || ppQuad == nullptr ||
            piNumString == nullptr || ppString == nullptr) {
            return;
        }
        pt.requestFrame(iState);
        const SPluginQuad_t* q = nullptr;
        const SPluginString_t* s = nullptr;
        int nq = 0, ns = 0;
        hudlayers::Layers layers;
        if (pt.takeFrame(q, nq, s, ns, &layers)) {
            *piNumQuads = nq;
            *ppQuad = const_cast<SPluginQuad_t*>(q);
            *piNumString = ns;
            *ppString = const_cast<SPluginString_t*>(s);
            // In-context GL, on THIS thread because that is where the context
            // is. Suppression follows what actually drew, never the setting.
            // Declined, the engine draws it: the invisible primitives come off
            // here, on the copy it gets, just as on the sync path below.
            HudManager& hm = HudManager::getInstance();
            if (hm.renderInContextGl(q, nq, s, ns, layers)) {
                *piNumQuads = 0; *ppQuad = nullptr;
                *piNumString = 0; *ppString = nullptr;
            } else {
                hm.handOffToEngine(piNumQuads, ppQuad, piNumString, ppString);
            }
        } else {
            // No frame this time. renderInContextGl OWNS m_glDrewLastFrame, so it
            // is still called (it returns immediately on an empty frame) rather
            // than left to report last frame's answer. The export wrapper has
            // already zeroed the outputs.
            HudManager::getInstance().renderInContextGl(nullptr, 0, nullptr, 0);
        }
        return;
    }

    ACCUMULATE_CALLBACK_TIME_NAMED("Draw");

    // Delegate to DrawHandler for performance tracking and rendering
    DrawHandler::getInstance().handleDraw(iState, piNumQuads, ppQuad, piNumString, ppString);

    // In-context GL renderer ([Advanced] glInGame). It draws HERE rather than
    // inside produceFrame because a GL context is per-THREAD and this is the
    // Draw callback thread in both render modes; produceFrame runs on the
    // worker when [Advanced] pluginThread is on, where there is no context.
    //
    // Suppression follows what ACTUALLY DREW, never the setting. If the backend
    // cannot run, the engine must keep drawing and the user must never be left
    // with no HUD. Pinned by gl_render_test's suppression case.
    // The null guard is NOT redundant with the one in the threaded branch above:
    // DrawHandler::handleDraw returns early on exactly this condition, so without
    // it the dereference below is the first thing to touch the pointers the game
    // just told us are absent.
    if (piNumQuads == nullptr || ppQuad == nullptr ||
        piNumString == nullptr || ppString == nullptr) {
        return;
    }
    // Called unconditionally, empty frames included: renderInContextGl owns
    // m_glDrewLastFrame and clears it on entry, so gating the call here is what
    // would let the hook report a stale "we drew".
    // HudManager's OWN arrays, never a culled copy: the stacking describes the
    // uncut arrays, so a copy with the invisible primitives cut
    // (core/engine_cull.h) no longer matches its indices. Handed one, the
    // renderer finds the spans do not tile it and draws the flat order - every
    // quad, then every string - so text bled through any HUD or open dropdown
    // over it. The cut is made below, for the engine only. Pinned by
    // gl_render_test's glDrewLayered checks.
    HudManager& hm = HudManager::getInstance();
    const bool shown = !hm.inGameFrameSuppressed();
    const std::vector<SPluginQuad_t>& glQuads = hm.gameFrameQuads();
    const std::vector<SPluginString_t>& glStrings = hm.gameFrameStrings();
    if (hm.renderInContextGl(
            shown ? glQuads.data() : nullptr, shown ? static_cast<int>(glQuads.size()) : 0,
            shown ? glStrings.data() : nullptr, shown ? static_cast<int>(glStrings.size()) : 0,
            shown ? hm.gameFrameLayers() : hudlayers::Layers{})) {
        *piNumQuads = 0; *ppQuad = nullptr;
        *piNumString = 0; *ppString = nullptr;
    } else {
        // Only now, with the engine certain to draw it, is the frame worth the
        // cull's copy (core/engine_cull.h). Made ahead of GL, it was built every
        // frame and thrown away whenever GL drew.
        hm.handOffToEngine(piNumQuads, ppQuad, piNumString, ppString);
    }
}

void PluginManager::handleTrackCenterline(int iNumSegments, Unified::TrackSegment* pasSegment, void* pRaceData) {
    {
        PluginThread& pt = PluginThread::getInstance();
        if (pt.enabled() && !pt.onWorkerThread()) {
            // Reject implausible counts BEFORE the copy: the handler's own
            // MAX_TRACK_SEGMENTS ceiling can't help once a garbage/version-skewed
            // count has already driven an out-of-bounds read here. Zeroing (not
            // clamping) mirrors TrackCenterlineHandler's reject-the-whole-array
            // semantics — an implausible count means the data is untrustworthy.
            int cnt = (pasSegment && iNumSegments > 0 &&
                       iNumSegments <= Unified::MAX_TRACK_SEGMENTS) ? iNumSegments : 0;
            std::vector<Unified::TrackSegment> segs(pasSegment, pasSegment + cnt);
            // pRaceData is [S/F, split1, split2, holeshot] (4 floats) or null.
            std::vector<float> race;
            if (pRaceData) {
                const float* rd = static_cast<const float*>(pRaceData);
                race.assign(rd, rd + 4);
            }
            pt.enqueue([this, segs, race]() mutable {
                handleTrackCenterline(static_cast<int>(segs.size()),
                                      segs.empty() ? nullptr : segs.data(),
                                      race.empty() ? nullptr : race.data());
            });
            return;
        }
    }
    ACCUMULATE_CALLBACK_TIME_NAMED("TrackCenterline");
    SCOPED_TIMER_THRESHOLD("Plugin::handleTrackCenterline", 100);
    DEBUG_INFO("=== Track Centerline ===");

    Handlers::handleTrackCenterline(iNumSegments, pasSegment, pRaceData);
}

void PluginManager::handleRaceEvent(Unified::RaceEventData* psRaceEvent) {
    if (psRaceEvent && PluginThread::getInstance().offload(this, &PluginManager::handleRaceEvent, *psRaceEvent)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceEvent");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceEvent", 100);
    DEBUG_INFO("=== Race Event ===");

    Handlers::handleRaceEvent(psRaceEvent);
}

void PluginManager::handleRaceDeinit() {
    if (PluginThread::getInstance().offload(this, &PluginManager::handleRaceDeinit)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceDeinit");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceDeinit", 100);
    DEBUG_INFO("=== Race Deinit ===");

    // Delegate to handler
    Handlers::handleRaceDeinit();
}

void PluginManager::handleRaceAddEntry(Unified::RaceEntryData* psRaceAddEntry) {
    if (psRaceAddEntry && PluginThread::getInstance().offload(this, &PluginManager::handleRaceAddEntry, *psRaceAddEntry)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceAddEntry");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceAddEntry", 500);
    DEBUG_INFO("=== Race Add Entry ===");

    Handlers::handleRaceAddEntry(psRaceAddEntry);
}

void PluginManager::handleRaceRemoveEntry(int raceNum) {
    if (PluginThread::getInstance().offloadValue(this, &PluginManager::handleRaceRemoveEntry, raceNum)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceRemoveEntry");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceRemoveEntry", 100);
    DEBUG_INFO("=== Race Remove Entry ===");

    Handlers::handleRaceRemoveEntry(raceNum);
}

void PluginManager::handleRaceSession(Unified::RaceSessionData* psRaceSession) {
    if (psRaceSession && PluginThread::getInstance().offload(this, &PluginManager::handleRaceSession, *psRaceSession)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceSession");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceSession", 100);
    DEBUG_INFO("=== Race Session ===");

    Handlers::handleRaceSession(psRaceSession);
}

void PluginManager::handleRaceSessionState(Unified::RaceSessionStateData* psRaceSessionState) {
    if (psRaceSessionState && PluginThread::getInstance().offload(this, &PluginManager::handleRaceSessionState, *psRaceSessionState)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceSessionState");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceSessionState", 100);
    DEBUG_INFO("=== Race Session State ===");

    Handlers::handleRaceSessionState(psRaceSessionState);
}

void PluginManager::handleRaceLap(Unified::RaceLapData* psRaceLap) {
    if (psRaceLap && PluginThread::getInstance().offload(this, &PluginManager::handleRaceLap, *psRaceLap)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceLap");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceLap", 500);
    DEBUG_INFO("=== Race Lap ===");

    Handlers::handleRaceLap(psRaceLap);
}

void PluginManager::handleRaceSplit(Unified::RaceSplitData* psRaceSplit) {
    if (psRaceSplit && PluginThread::getInstance().offload(this, &PluginManager::handleRaceSplit, *psRaceSplit)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceSplit");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceSplit", 500);
    DEBUG_INFO("=== Race Split ===");
    Handlers::handleRaceSplit(psRaceSplit);
}

void PluginManager::handleRaceSpeed(Unified::RaceSpeedData* /*psRaceSpeed*/) {
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceSpeed");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceSpeed", 100);
    DEBUG_INFO("=== Race Speed ===");
    // TODO: Implement race speed handling if needed (GP Bikes, WRS, KRP only)
}

// NOTE: RaceHoleshot callback (MX Bikes API)
// The API defines SPluginsRaceHoleshot_t and a RaceHoleshot export, and the game
// never fires it (measured: marker set, crossed, no call). The Holeshot row reads
// the first split event instead - handlers/opening_line.h - so there is no
// handleRaceHoleshot here. mxb_api.cpp exports RaceHoleshot to log and RECORD it,
// so the day PiBoSo starts sending it is visible and a captured tape stays complete.

void PluginManager::handleRaceCommunication(Unified::RaceCommunicationData* psRaceCommunication) {
    if (psRaceCommunication && PluginThread::getInstance().offload(this, &PluginManager::handleRaceCommunication, *psRaceCommunication)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceComm");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceCommunication", 500);
    DEBUG_INFO("=== Race Communication ===");

    Handlers::handleRaceCommunication(psRaceCommunication);
}

void PluginManager::handleRaceClassification(Unified::RaceClassificationData* psRaceClassification, Unified::RaceClassificationEntry* pasRaceClassificationEntry, int iNumEntries) {
    {
        PluginThread& pt = PluginThread::getInstance();
        if (pt.enabled() && !pt.onWorkerThread() && psRaceClassification) {
            Unified::RaceClassificationData cls = *psRaceClassification;
            int cnt = (pasRaceClassificationEntry && iNumEntries > 0) ? iNumEntries : 0;
            std::vector<Unified::RaceClassificationEntry> entries(
                pasRaceClassificationEntry, pasRaceClassificationEntry + cnt);
            pt.enqueue([this, cls, entries, cnt]() mutable {
                handleRaceClassification(&cls, entries.empty() ? nullptr : entries.data(), cnt);
            });
            return;
        }
    }
    ACCUMULATE_CALLBACK_TIME_NAMED("Classification");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceClassification", 100);
    // Skip logging (high-frequency event)

    // Another plugin's riders: the handlers see ONE field, theirs merged with
    // the game's own row for the player (core/outside_riders.h has why)
    int merged = 0;
    if (Unified::RaceClassificationEntry* rows =
            OutsideRiders::mergeClassification(pasRaceClassificationEntry, iNumEntries, merged)) {
        Unified::RaceClassificationData cls = *psRaceClassification;
        cls.numEntries = merged;
        Handlers::handleRaceClassification(&cls, rows, merged);
        return;
    }

    Handlers::handleRaceClassification(
        psRaceClassification,
        pasRaceClassificationEntry,
        iNumEntries
    );
}

void PluginManager::handleRaceTrackPosition(int iNumVehicles, Unified::TrackPositionData* pasRaceTrackPosition) {
    {
        PluginThread& pt = PluginThread::getInstance();
        if (pt.enabled() && !pt.onWorkerThread()) {
            int cnt = (pasRaceTrackPosition && iNumVehicles > 0) ? iNumVehicles : 0;
            std::vector<Unified::TrackPositionData> v(
                pasRaceTrackPosition, pasRaceTrackPosition + cnt);
            pt.enqueue([this, v]() mutable {
                handleRaceTrackPosition(static_cast<int>(v.size()), v.empty() ? nullptr : v.data());
            });
            return;
        }
    }
    ACCUMULATE_CALLBACK_TIME_NAMED("TrackPosition");
    // SCOPED_TIMER_THRESHOLD("Plugin::handleRaceTrackPosition", 500);  // Commented out - too noisy for debugging
    // Skip logging (high-frequency event - runs at vehicle update rate)

    // Another plugin's riders: Map, Radar and the gap bar see them with the
    // game's; the handler keeps the stats and the spotter to the game's own
    int merged = 0;
    if (Unified::TrackPositionData* rows =
            OutsideRiders::mergeTrackPositions(pasRaceTrackPosition, iNumVehicles, merged)) {
        const int game = (pasRaceTrackPosition && iNumVehicles > 0) ? iNumVehicles : 0;
        Handlers::handleRaceTrackPosition(merged, rows, game);
        return;
    }

    // Null check and bounds validation live in the handler
    Handlers::handleRaceTrackPosition(iNumVehicles, pasRaceTrackPosition, iNumVehicles);
}

void PluginManager::handleRaceVehicleData(Unified::RaceVehicleData* psRaceVehicleData) {
    if (psRaceVehicleData && PluginThread::getInstance().offload(this, &PluginManager::handleRaceVehicleData, *psRaceVehicleData)) return;
    ACCUMULATE_CALLBACK_TIME_NAMED("RaceVehicleData");
    SCOPED_TIMER_THRESHOLD("Plugin::handleRaceVehicleData", 500);
    // Skip logging (high-frequency event)

    Handlers::handleRaceVehicleData(psRaceVehicleData);
}

int PluginManager::handleSpectateVehicles(int iNumVehicles, Unified::SpectateVehicle* pasVehicleData, int iCurSelection, int* piSelect) {
    return SpectateHandler::getInstance().handleSpectateVehicles(iNumVehicles, pasVehicleData, iCurSelection, piSelect);
}

int PluginManager::handleSpectateCameras(int iNumCameras, void* pCameraData, int iCurSelection, int* piSelect) {
    return SpectateHandler::getInstance().handleSpectateCameras(iNumCameras, pCameraData, iCurSelection, piSelect);
}

void PluginManager::requestSpectateRider(int raceNum) {
    SpectateHandler::getInstance().requestSpectateRider(raceNum);
}

// ============================================================================
// core/http_server.h
// Embedded HTTP server for serving race data to external tools (OBS, etc.)
// Runs on a background thread, pushes JSON via Server-Sent Events (SSE).
//
// THREADING. The JSON snapshot is built on the GAME THREAD in
// buildJsonSnapshot(), because PluginData is not thread-safe and this is the
// only thread allowed to read it. The resulting string is cached behind an
// annotated Mutex (thread_safety.h) that the SSE server threads read through;
// clang's thread-safety analysis checks every access site in CI
// (tests/integration/check_clang_tidy.sh). onDataChanged() arrives on
// PluginData's notification path, the same one HudManager is on, and
// per-client sequence tracking keeps a multi-client wake from racing.
//
// THE SERVER OWNS ITS OWN LIMITS, each documented at the constant it sets:
// MAX_SSE_CONNECTIONS (the thread pool must stay larger, so a REST request is
// never starved by streamers) and DEFAULT_THROTTLE_MS (the per-connection push
// rate). Comment keepalives are what detect a dead connection.
//
// COST CONTROL is the subtle part and lives at onDataChanged(): a full build is
// tens of KB of string work on the game thread, and Standings fires from every
// RaceTrackPosition callback, so frequent change types are gated on client
// activity while rare transition types always rebuild. The comment there
// explains why that asymmetry is load-bearing rather than an oversight.
// ============================================================================
#pragma once

#include <string>
#include <memory>
#include <mutex>
#include "thread_safety.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <condition_variable>
#include <cstdint>

// Forward declarations
enum class DataChangeType;
namespace httplib { class Server; }

class HttpServer {
public:
    // Every SSE connection ever accepted this run (On Air); read by the game
    // thread's once-a-second tick.
    uint32_t sseConnectsTotal() const { return m_sseConnectsTotal.load(std::memory_order_relaxed); }
    static HttpServer& getInstance();

#if defined(MXBMRP3_TEST_BUILD)
    // Test-only: build the /api/state snapshot directly on the game thread,
    // bypassing the server socket AND the change-gating/caching, so plugin-logic
    // tests can observe computed state without starting a server or fighting the
    // rebuild gate. Absent from shipping builds; see core/test_hooks.cpp.
    std::string testSnapshot() const { return buildJsonSnapshot(); }

    // Test-only: the SSE sequence, which onDataChanged bumps once per actual
    // snapshot REBUILD. It is the only externally visible difference between
    // "this change type rebuilt" and "this change type was gated away" — the
    // cached JSON alone can't tell them apart, since a gated frequent change
    // leaves the previous (identical-looking) snapshot in place. See
    // http_gating_test.cpp.
    uint64_t testSnapshotSeq() {
        MutexLock lock(m_dataMutex);
        return m_sseSequence;
    }

    // Test-only: count as a polling client NOW, which is what /api/state does,
    // so frequent-type snapshot rebuilds run as they would with an overlay
    // open -- without the socket round trip, which a replay that runs many times
    // faster than real time could never keep inside the activity window. Used
    // by the perf ledger (perf_ledger_driver.cpp).
    void testMarkClientActive() { m_lastStatePollMs.store(steadyNowMs()); }
#endif

    // Lifecycle (called by PluginManager)
    void initialize(const char* savePath);
    void shutdown();

    // Start/stop server (called when enabled/disabled)
    void start();
    void stop();

    // Notification from PluginData when relevant data changes.
    // Called on the game thread - builds JSON snapshot here (thread-safe)
    // so server threads only read an immutable cached string.
    void onDataChanged(DataChangeType changeType);

    // Broadcaster override: force a bottom-slot overlay panel to slide in now.
    // The command rides the JSON snapshot (edge-triggered on the client via a
    // monotonic seq), and pressing it forces an immediate snapshot push.
    // Called on the game thread (from the hotkey dispatch).
    enum class OverlayPanel : int { NONE = 0, LAST_LAP, FASTEST_LAP, DOWN_ORDER, SECTORS, CHARTS };
    void forceOverlayPanel(OverlayPanel panel);

    // Settings
    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    // Port and throttle changes take effect on next server restart.
    void setPort(int port);
    int getPort() const { return m_port; }
    void resetPortToDefault() { m_port = DEFAULT_PORT; }
    void setThrottleMs(int ms);
    int getThrottleMs() const { return m_throttleMs; }
    void resetThrottleToDefault() { setThrottleMs(DEFAULT_THROTTLE_MS); }
    void setBindAddress(const std::string& addr);
    std::string getBindAddress() const;
    void resetBindAddressToDefault() { setBindAddress(DEFAULT_BIND_ADDRESS); }

    // Status
    bool isRunning() const { return m_running; }

private:
    HttpServer();
    ~HttpServer();
    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

    // Build JSON snapshot from current PluginData state.
    // Must only be called from the game thread (PluginData is not thread-safe).
    std::string buildJsonSnapshot() const;

    // Server thread entry point
    void serverThread();

    // State
    std::atomic<bool> m_enabled;
    std::atomic<bool> m_initialized;
    std::atomic<bool> m_running;
    std::atomic<bool> m_shutdownRequested;
    std::atomic<int> m_port;
    std::atomic<int> m_throttleMs;
    std::string m_bindAddress MXB_GUARDED_BY(m_bindMutex);
    mutable Mutex m_bindMutex;  // Protects m_bindAddress (std::string not atomic)
    // mt-plain-block: game thread, before start() spawns the server thread (constructor / initialize()); the server threads only read them
    std::string m_savePath;
    std::string m_webRoot;  // Path to web/ directory serving static files

    // Server thread and httplib instance
    std::thread m_serverThread;   // joined-by: stop() (via shutdown() from PluginManager::shutdown)
    std::unique_ptr<httplib::Server> m_server;

    // Cached JSON snapshot (written by game thread, read by server threads)
    Mutex m_dataMutex;
    std::condition_variable m_dataCondition;
    uint64_t m_sseSequence MXB_GUARDED_BY(m_dataMutex);  // Incrementing SSE event ID (per-client tracking)
    std::string m_cachedJson MXB_GUARDED_BY(m_dataMutex);

    // Broadcaster panel-force command, emitted in every snapshot as
    // "overlayCmd":{panel,seq}. m_forcedSeq increments per keypress; the client
    // acts only when it changes (edge-triggered). Atomic: written on the game
    // thread by forceOverlayPanel(), read in the const buildJsonSnapshot().
    std::atomic<int> m_forcedPanel{static_cast<int>(OverlayPanel::NONE)};
    std::atomic<uint64_t> m_forcedSeq{0};
    static const char* overlayPanelName(int panel);

    // SSE connection tracking
    std::atomic<int> m_sseConnections{0};
    std::atomic<uint32_t> m_sseConnectsTotal{0};
    static constexpr int MAX_SSE_CONNECTIONS = 3;  // Pool is 8 threads; the rest stay free for REST

    // Client-activity gate for snapshot builds: while nobody is consuming the
    // JSON (no SSE client connected, no /api/state poll in the last few
    // seconds), onDataChanged() skips the build and marks the cache stale.
    static int64_t steadyNowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    bool hasActiveClients() const {
        return m_sseConnections.load() > 0 ||
               (steadyNowMs() - m_lastStatePollMs.load()) < STATE_POLL_ACTIVE_MS;
    }
    std::atomic<int64_t> m_lastStatePollMs{INT64_MIN / 2};  // Server threads write, game thread reads
    bool m_snapshotStale = false;  // mt-plain: onDataChanged/buildJsonSnapshot are game-thread only; server threads read m_cachedJson, not this
    // When the cached snapshot was last rebuilt. Bounds how OFTEN the game thread
    // serializes, independently of how often it is asked to — see onDataChanged.
    std::chrono::steady_clock::time_point m_lastBuildTime{};  // mt-plain: game-thread only, like m_snapshotStale

    // True once enough time has passed to justify another rebuild. Rare transition types
    // ignore it (they must never be deferred); everything else respects it.
    bool buildWindowElapsed() const;
    // Build + publish + stamp, unconditionally. The one place a rebuild happens.
    void publishSnapshot();
    static constexpr int64_t STATE_POLL_ACTIVE_MS = 5000;

    // Default settings
    static constexpr const char* DEFAULT_BIND_ADDRESS = "127.0.0.1";
    static constexpr int DEFAULT_PORT = 8080;
    static constexpr int DEFAULT_THROTTLE_MS = 250;
    static constexpr int MIN_THROTTLE_MS = 50;
    static constexpr int MAX_THROTTLE_MS = 5000;
    static constexpr int MIN_PORT = 1024;
    static constexpr int MAX_PORT = 65535;
};

// ============================================================================
// core/analytics_manager.h
// Privacy-friendly anonymous usage analytics (Aptabase).
//
// Fires a fire-and-forget "app_started" beacon per game launch from a
// background thread; a fully-sampled launch also queues session-end, feature
// and pending-crash events. No personal data is collected: the only
// identifier is a locally-generated random install UUID (stored in
// mxbmrp3_analytics.json) used to distinguish unique installs from active ones.
//
// Opt-out, default ON. The toggle lives in Settings > General > Integrations
// and persists as `analytics=` in the [General] INI section.
// ============================================================================
#pragma once

#include <string>
#include <atomic>
#include <thread>
#include <mutex>
#include "thread_safety.h"
#include <deque>
#include <map>
#include <vector>
#include <condition_variable>

class AnalyticsManager {
public:
    // Singleton access
    static AnalyticsManager& getInstance();

    // Lifecycle management (called by PluginManager). initialize() gathers the
    // beacon payload on the game thread (PluginData/HUD state is not
    // thread-safe), then spawns the background sender. Must be called AFTER
    // settings load so the enabled flag and HUD visibility are current.
    void initialize(const char* savePath);
    void shutdown();

    // Settings (set during settings load, persisted in [General] analytics=)
    void setEnabled(bool enabled) { m_enabled = enabled; }
    bool isEnabled() const { return m_enabled; }

    // Track a rare, user-initiated event (e.g. a link click). Aptabase best
    // practice is one event name + a property dimension, so prefer e.g.
    // trackEvent("link_clicked", {{"target","donate"}}) over many event names.
    // Game-thread safe and non-blocking: the event is queued and sent on a
    // background worker under the current session. No-op if analytics is off or
    // not configured, or before app_started has been sent this launch.
    void trackEvent(const std::string& eventName,
                    const std::map<std::string, std::string>& props = {});

#if defined(MXBMRP3_TEST_BUILD)
    // --- Dry-run capture seam (headless wiring tests; never in a shipping DLL). ---
    // The manager's only real effect is a network POST the harness can't observe, so
    // these drive the payload build + the sampling gate WITHOUT any network or threads:
    // testPrime() fakes just enough identity/session/host state that the gates pass and
    // buildEventBody() works, and turns on capture mode (which makes the real senders a
    // no-op, so a test build can never phone home). The event-build paths still push their
    // JSON onto m_eventQueue exactly as in production; testDrainPending() reads it back.
    void testPrime();                          // fake identity/session/host + capture mode on
    // Run the REAL identity load against a save path and report what it decided:
    // "<installId>|<launchCount>|<repair>|<prevVersion>", repair 0 none, 1 the id
    // was recovered from a damaged file, 2 a new id was minted (analytics_identity_test).
    std::string testLoadIdentity(const char* savePath);
    void testSetFullLaunch(bool full);         // simulate the remote-sampling decision
    std::string testBuildAppStarted();         // buildEventBody() output (always-sent tier)
    void testQueueSessionEnd();                // run queueSessionEnd() (gated on full launch)
    void testQueueCustom(const std::string& name);  // run trackEvent() (gated on full launch)
    void testSeedAndReportCrash(const std::string& markerPath,
                                const std::string& fault, const std::string& code);  // never gated
    std::vector<std::string> testDrainPending();    // pop + return the queued event bodies
    std::vector<std::string> testDrainErrors();     // pop + return the queued error reports (2.22.0)
    // Start the REAL custom-event worker thread (testPrime() deliberately doesn't:
    // the wiring test wants the queue, not a thread). Capture mode keeps postSync()
    // a no-op, so the thread just parks on its condvar — which is precisely the
    // state shutdown()/~AnalyticsManager has to wake and JOIN. Without a live
    // worker no test ever exercises that join. Returns true if one is running.
    bool testStartEventWorker();
    bool testEventWorkerRunning() const;
#endif

private:
    AnalyticsManager();
    ~AnalyticsManager();
    AnalyticsManager(const AnalyticsManager&) = delete;
    AnalyticsManager& operator=(const AnalyticsManager&) = delete;

#if defined(MXBMRP3_TEST_BUILD)
    // Dry-run capture mode (test builds only): when true, isConfigured() reports
    // configured and every real network sender becomes a no-op, so a test build
    // physically cannot phone home. Set by testPrime(). A private static member
    // (was a file-local static) so analytics_manager.cpp and its transport TU
    // (analytics_manager_transport.cpp) share one flag; defined in the former.
    static bool s_testCaptureMode;
#endif

    // True only when a real Aptabase App Key has been configured (not the
    // shipped placeholder). When false, no Aptabase event is sent.
    static bool isConfigured();

    // True only when a real GoatCounter site code has been configured.
    static bool goatCounterConfigured();

    // Load + update the persisted anonymous identity in mxbmrp3_analytics.json:
    // sets m_installId (generating a UUID on first run), m_prevVersion (the
    // version from the previous launch, "" on a fresh install), m_firstSeenUnix
    // (first-run timestamp) and m_launchCount (this launch's lifetime count),
    // then persists installId + current version + firstSeen + launchCount.
    // m_installId is left empty if both reading and writing failed.
    void loadAndUpdateIdentity(const char* savePath);

    // Build the full app_started JSON body (a one-element events array). Reads
    // game-thread state (settings, HUD visibility), so call from initialize().
    std::string buildEventBody() const;

    // Build a one-event array body for a custom event under the current session.
    std::string buildCustomEventBody(const std::string& eventName,
                                     const std::map<std::string, std::string>& props) const;

    // Build a one-event body carrying a NUMERIC duration_seconds (so Aptabase can
    // sum/avg playtime - buildCustomEventBody only sends string props) plus any extra
    // string props (crash fault/code, crash-time plugin/game versions) and NUMERIC
    // ones (the crash's memory figures, 2.34.0). Used for the session_end and crash
    // events.
    std::string buildSessionEventBody(const std::string& eventName, long long durationSec,
                                      const std::map<std::string, std::string>& extraProps,
                                      const std::map<std::string, long long>& numericProps = {}) const;

    // If the crash handler left a pending_crash.json marker from a previous launch,
    // queue a "crash" event (fault module+offset, code, recovered duration) under
    // this session and delete the marker. No-op if there's no marker. Called from
    // initialize() only when Aptabase is active this launch.
    void sendPendingCrashReport();

    // The same crash as ONE error report for Aptabase's Errors page (2.22.0):
    // POST /api/v0/error takes a single JSON object, not an events array, with
    // no custom props - so the fault, the access-violation type and the game
    // build go into errorType/errorMessage as text, and the backtrace goes
    // whole into stackTrace (10,000 characters, against the 180 a string prop
    // allows the crash event). Grouped by the dashboard on type + message, so the
    // access-violation target (avAddr, per-launch) heads stackTrace instead.
    std::string buildErrorReportBody(const std::string& fault, const std::string& code,
                                     const std::string& avType, const std::string& avAddr,
                                     const std::string& gameBuild, const std::string& pluginVer,
                                     const std::string& stack) const;

    // Queue the session_end event (with this session's duration) at shutdown so a
    // clean exit's length is tracked. Crashed sessions are covered by the crash
    // event's duration instead (no session_end is sent).
    void queueSessionEnd();

    // Background drain loop for trackEvent(): POSTs queued custom events to
    // Aptabase under the session, exits when shutdown is requested and the
    // queue is empty.
    void eventWorkerLoop();

    // Background sender for the startup beacon (thread entry): fires the Aptabase
    // POST then the GoatCounter GET. Args are passed by value so the thread never
    // touches game-thread members. Cancellable via closeHandles() during shutdown.
    void postBeacon(std::wstring host, std::string body);

    // Aptabase app_started POST. No-op caller path when Aptabase isn't configured.
    void postAptabase(const std::wstring& host, const std::string& body);

    // Synchronous one-shot POST used by the custom-event worker, to `path`
    // (/api/v0/events, or /api/v0/error for a crash's error report). Short
    // timeout so a slow send can't stall shutdown for long; not cancellable.
    void postSync(const std::wstring& host, const wchar_t* path, const std::string& body,
                  unsigned long timeoutMs);
    // The single sanctioned way to write a request body to the log — it redacts
    // the install id first. See its definition in analytics_manager_transport.cpp.
    void logOutgoing(const std::wstring& host, const char* path, const std::string& body) const;

    // GoatCounter headcount hit (one authenticated POST to /api/v0/count — the
    // public pixel bot-filters non-browser senders) — runs on the same
    // background thread as the Aptabase beacon. No-op if not configured.
    void sendGoatCounterHit();

    // Fetch + apply the remote sampling config (developer cost lever; runs on the
    // background beacon thread, once per launch, before the Aptabase POST). Reads
    // aptabase_full_sample ∈ [0,1] from the public config file and rolls once to set
    // m_fullLaunch — whether this launch sends session_end + custom on top of the
    // always-sent app_started (+ crash). Fail-open to full (m_fullLaunch stays true) on
    // any fetch/parse failure. See analytics_remote_config.h.
    void applyRemoteSampling();

    // WinHTTP GET the remote config file into `out`. Returns true on HTTP 200 with a
    // body. Short timeout; publishes handles like the beacon so shutdown can cancel it.
    bool fetchRemoteConfig(std::string& out);

    // Build the GoatCounter /api/v0/count JSON body (one launch hit).
    std::string buildGoatCounterBody() const;

    // Close any live WinHTTP handles to abort the blocking POST on shutdown.
    void closeHandles();

    std::atomic<bool> m_enabled;          // opt-out flag (default true)
    std::atomic<bool> m_shutdownRequested;
    // Whether THIS launch sends the full event set (session_end + custom) on top of the
    // always-sent app_started (+ crash). Set once by applyRemoteSampling() on the
    // background thread; read by queueSessionEnd()/trackEvent() on the game thread — hence
    // atomic. Defaults true (full): a fast quit before the config fetch completes, or any
    // fetch failure, keeps the consented full behavior (fail-open).
    std::atomic<bool> m_fullLaunch{true};
    // mt-plain-block: written by initialize() on the game thread before it starts m_thread/m_eventWorker; read-only from then on, on any thread
    std::string m_installId;              // anonymous random UUID (game thread)
    std::string m_prevVersion;            // plugin version from the previous launch ("" = new install)
    std::string m_versionStatus;          // "new" | "update" | "same"
    unsigned long long m_firstSeenUnix = 0;  // first-run timestamp (epoch seconds)
    unsigned long long m_launchCount = 0;    // this install's lifetime launch count
    // What this launch did to a corrupt analytics file (core/analytics_identity.h);
    // reported once in app_started as identity_repair.
    enum class IdentityRepair : uint8_t { NONE, RECOVERED, NEW_ID };
    IdentityRepair m_identityRepair = IdentityRepair::NONE;
    std::wstring m_wAppKey;               // Aptabase App-Key header value
    std::wstring m_host;                  // Aptabase ingest host (region-derived)
    std::wstring m_gcHost;                // GoatCounter host (<code>.goatcounter.com)
    std::string m_gcBody;                 // GoatCounter /api/v0/count JSON body
    std::string m_sessionId;             // per-launch session id
    std::string m_osVersion;             // real OS/Wine version (registry-derived, shim-proof)
    unsigned long long m_sessionStartUnix = 0;  // this launch's start (epoch seconds)
    unsigned long long m_prevSessionStart = 0;  // previous launch's start (crash-duration recovery)
    std::string m_pendingCrashPath;      // <savePath>\mxbmrp3\pending_crash.json (crash marker)

    std::thread m_thread;         // joined-by: shutdown() (both orchestrated paths — see plugin_manager.cpp)

    // Live WinHTTP handles, published by postBeacon so shutdown() can cancel
    // the blocking send. void* to keep windows.h out of this header.
    Mutex m_handleMutex;
    void* m_hSession MXB_GUARDED_BY(m_handleMutex);
    void* m_hConnect MXB_GUARDED_BY(m_handleMutex);
    void* m_hRequest MXB_GUARDED_BY(m_handleMutex);

    // Custom-event queue drained by m_eventWorker (started only when Aptabase is
    // active this launch). Each entry is a finished JSON body ready to POST, and
    // the path it goes to: the events endpoint, or the error endpoint for the
    // crash's error report (2.22.0).
    struct Outgoing { const wchar_t* path; std::string body; };
    std::deque<Outgoing> m_eventQueue MXB_GUARDED_BY(m_eventMutex);
    Mutex m_eventMutex;
    std::condition_variable m_eventCv;
    std::thread m_eventWorker;    // joined-by: shutdown() (PluginManager::shutdown)
};

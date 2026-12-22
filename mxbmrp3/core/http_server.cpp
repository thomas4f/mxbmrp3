// ============================================================================
// core/http_server.cpp
// Embedded HTTP server for serving race data to external tools (OBS, etc.)
// ============================================================================

// Thread pool must be larger than MAX_SSE_CONNECTIONS so REST requests
// are never starved by long-lived SSE connections holding threads.
#define CPPHTTPLIB_THREAD_POOL_COUNT 8

// httplib.h must be included before windows.h to avoid winsock conflicts.
//
// The push/disable/pop is around the VENDORED header only — never edit
// httplib.h itself, or the copy silently diverges from upstream and
// the next tools/revendor.py run silently undoes the edit. MSVC's /W4 reports 6x
// C4127 (conditional expression is constant) from inside it; GCC at
// -Wall -Wextra reports none, so this is MSVC-only. Scoped to the include
// rather than the whole TU so this file's OWN code keeps the full bar.
// miniz gets the same exemption via CMake, where it can, because it has a .cpp;
// httplib is header-only, so the exemption has to live at the include site.
#ifdef _MSC_VER
#  pragma warning(push)
#  pragma warning(disable : 4127)
#endif
#include "../vendor/httplib/httplib.h"
#ifdef _MSC_VER
#  pragma warning(pop)
#endif

#include "http_server.h"
#include "data_pack.h"
#include "http_server_internal.h"
#include "thread_start.h"
#include "plugin_data.h"
#include "plugin_constants.h"
#include "plugin_names.h"
#include "plugin_utils.h"
#include "color_config.h"
#include "font_config.h"
#include "tracked_riders_manager.h"
#include "director_manager.h"
#include "../diagnostics/logger.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <utility>
#include <vector>

using namespace PluginConstants;
using namespace http_server_detail;

HttpServer::HttpServer()
    : m_enabled(false)
    , m_initialized(false)
    , m_running(false)
    , m_shutdownRequested(false)
    , m_port(DEFAULT_PORT)
    , m_throttleMs(DEFAULT_THROTTLE_MS)
    , m_bindAddress(DEFAULT_BIND_ADDRESS)
    , m_webRoot("plugins\\" MXB_DATA_DIR_NAME "\\web")
    , m_sseSequence(0) {
}

HttpServer::~HttpServer() {
    shutdown();
}

HttpServer& HttpServer::getInstance() {
    static HttpServer instance;
    return instance;
}

void HttpServer::initialize(const char* savePath) {
    if (savePath) {
        m_savePath = savePath;
    }
    m_initialized = true;

    // Start the server now that all settings (port, throttle, bind address)
    // have been loaded. setEnabled() during settings load only sets the flag
    // without starting, because [Advanced] settings haven't been parsed yet.
    if (m_enabled && !m_running) {
        start();
    }
    DEBUG_INFO_F("HttpServer initialized (port=%d, throttle=%dms, webRoot=%s)",
        m_port.load(), m_throttleMs.load(), m_webRoot.c_str());
}

void HttpServer::shutdown() {
    stop();
    DEBUG_INFO("HttpServer shutdown");
}

void HttpServer::start() {
    if (m_running) return;

    m_shutdownRequested = false;

    // Build initial snapshot so SSE clients get data immediately
    {
        MutexLock lock(m_dataMutex);
        m_sseSequence = 0;
    }
    publishSnapshot();
    m_snapshotStale = false;

    // Create server on game thread so stop() always has a valid pointer.
    // Route setup and listen() happen on the server thread.
    m_server = std::make_unique<httplib::Server>();

    // Disable SO_REUSEADDR so the server fails to bind if the port is already
    // taken, rather than silently sharing it with another process.
    m_server->set_socket_options([](socket_t) {});

    if (!ThreadStart::start(m_serverThread, "HttpServer", [this] { serverThread(); })) {
        // Refused (thread_start.h): not listening, as when the port is taken.
        // Never wait_until_ready() here: with no thread to bind, it never is.
        m_server.reset();
        return;
    }

    // Block until httplib has bound the port (or failed).
    // This avoids a race where isRunning() returns true before listen() succeeds.
    m_server->wait_until_ready();
    m_running = m_server->is_running();

    if (m_running) {
        DEBUG_INFO_F("HttpServer listening on port %d", m_port.load());
    } else {
        DEBUG_WARN_F("HttpServer failed to start on port %d", m_port.load());
        // Clean up the failed thread
        if (m_serverThread.joinable()) {
            m_serverThread.join();
        }
        m_server.reset();
    }
}

void HttpServer::stop() {
    if (!m_running && !m_serverThread.joinable()) return;

    m_shutdownRequested = true;

    // Wake up any waiting SSE threads
    m_dataCondition.notify_all();

    // Stop the httplib server (thread-safe, causes listen() to return).
    // Safe to read m_server here: stop() calls m_server->stop() which
    // unblocks listen(), and m_server is reset only by this thread, after
    // the join below — so m_server can't be nulled while we dereference.
    if (m_server) {
        m_server->stop();
    }

    if (m_serverThread.joinable()) {
        m_serverThread.join();
    }

    m_server.reset();
    m_running = false;
    DEBUG_INFO("HttpServer stopped");
}

void HttpServer::setEnabled(bool enabled) {
    if (m_enabled == enabled) return;
    m_enabled = enabled;

    // Before initialize(), just store the flag — start() is deferred
    // until initialize() when all settings (port, bind address) are loaded.
    if (!m_initialized) return;

    if (enabled) {
        start();
    } else {
        stop();
    }
}

void HttpServer::setPort(int port) {
    m_port = std::max(MIN_PORT, std::min(port, MAX_PORT));
}

void HttpServer::setThrottleMs(int ms) {
    m_throttleMs = std::max(MIN_THROTTLE_MS, std::min(ms, MAX_THROTTLE_MS));
}

void HttpServer::setBindAddress(const std::string& addr) {
    MutexLock lock(m_bindMutex);
    m_bindAddress = addr.empty() ? DEFAULT_BIND_ADDRESS : addr;
}

std::string HttpServer::getBindAddress() const {
    MutexLock lock(m_bindMutex);
    return m_bindAddress;
}

bool HttpServer::buildWindowElapsed() const {
    if (m_lastBuildTime.time_since_epoch().count() == 0) return true;   // never built
    // Half the SSE push throttle. The server pushes at most once per throttleMs and
    // explicitly coalesces anything arriving inside that window ("only intermediate
    // snapshots are skipped"), so building faster than that produced snapshots nobody
    // could ever receive — at a full grid's Standings rate that was the large majority of
    // them, and every one is a whole-grid serialization on the GAME thread. Half rather
    // than the full throttle so a push never waits on a build: worst-case staleness is
    // ~1.5x throttle instead of the 2x a same-cadence build would allow.
    const int windowMs = (std::max)(1, m_throttleMs.load() / 2);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - m_lastBuildTime).count();
    return elapsed >= windowMs;
}

void HttpServer::publishSnapshot() {
    // Built on the game thread where PluginData access is safe. Server threads only read
    // the cached string under the mutex.
    std::string snapshot = buildJsonSnapshot();
    {
        MutexLock lock(m_dataMutex);
        m_cachedJson = std::move(snapshot);
        ++m_sseSequence;
    }
    m_lastBuildTime = std::chrono::steady_clock::now();
    m_dataCondition.notify_all();
}

// change-gate: the hasActiveClients() model consumer (AGENTS.md) — frequent
// types are skipped (cache marked stale) while no overlay is connected; rare
// transition types always rebuild, per the classification below.
void HttpServer::onDataChanged(DataChangeType changeType) {
    if (!m_running) return;

    // Only push updates for data types relevant to standings/event log.
    // The relevant types split into two classes:
    //  - frequent: Standings fires many times per second on a full grid,
    //    EventLog on every race event. These are the expensive firehose and
    //    are skipped (cache marked stale) while no overlay is consuming.
    //  - rare: SessionData / RaceEntries / SpectateTarget are transition
    //    events. They ALWAYS rebuild, client or not: a transition (e.g. the
    //    EventDeinit -> "in menus" change) may be the LAST notification for
    //    minutes - the plugin gets NO callbacks while the player sits in
    //    menus - so skipping one would leave a later-connecting client
    //    serving a stale snapshot with no rebuild opportunity ever arriving.
    bool relevant;
    bool frequent = false;
    switch (changeType) {
    case DataChangeType::Standings:
    case DataChangeType::EventLog:
        relevant = true;
        frequent = true;
        break;
    case DataChangeType::SessionData:
    case DataChangeType::RaceEntries:
    case DataChangeType::SpectateTarget:
        relevant = true;
        break;
    default:
        relevant = false;  // Telemetry, input, debug metrics, etc.
        break;
    }

    // While inactive (no SSE client, no recent /api/state poll), frequent
    // changes only mark the cache stale. Once a client appears, the next
    // notification of ANY type rebuilds - telemetry fires every tick
    // in-session, so the catch-up window after connect is tiny. Stale state
    // cannot survive into a quiet period: the transition out of the session
    // is a rare-type change, which rebuilds unconditionally.
    if (relevant) {
        if (frequent && !hasActiveClients()) {
            m_snapshotStale = true;
            return;
        }
    } else {
        if (!m_snapshotStale || !hasActiveClients()) {
            return;  // Irrelevant change and nothing to catch up on
        }
    }
    // Rate-limit the rebuild itself, not just the push. RARE transitions are exempt and
    // still rebuild immediately: the plugin gets no callbacks while the player sits in
    // menus, so a deferred transition could never be rebuilt (see the Maintenance
    // Invariant). Everything else — frequent types, and the catch-up rebuild an
    // irrelevant type performs when the cache is stale — waits for the window.
    //
    // Deferring is safe because it sets the stale flag rather than dropping the change:
    // telemetry fires every tick while on track, and each tick retries the catch-up path,
    // so a deferred rebuild lands as soon as the window elapses. The tail case (a frequent
    // change as the very last callback before a quiet period) is covered by the transition
    // out of the session, which is a rare type and rebuilds unconditionally.
    const bool rareTransition = relevant && !frequent;
    if (!rareTransition && !buildWindowElapsed()) {
        m_snapshotStale = true;
        return;
    }

    m_snapshotStale = false;
    publishSnapshot();
}

// Maps the panel enum to the overlay's createSlotPanel name (overlay-panels.js). NONE is
// the empty string (the client's seq starts at 0 and never fires for it).
const char* HttpServer::overlayPanelName(int panel) {
    switch (static_cast<OverlayPanel>(panel)) {
    // Strings are the overlay-panels.js createSlotPanel names (NOT the enumerator names).
    case OverlayPanel::LAST_LAP:    return "fastlap";
    case OverlayPanel::FASTEST_LAP: return "bestlap";
    case OverlayPanel::DOWN_ORDER:  return "tail";
    case OverlayPanel::SECTORS:     return "sectors";
    case OverlayPanel::CHARTS:      return "charts";
    default:                    return "";
    }
}

void HttpServer::forceOverlayPanel(OverlayPanel panel) {
    if (!m_running) return;

    // Record the command and bump the sequence so the client treats this as a
    // discrete new press (edge-triggered), then push immediately. A broadcaster
    // keypress always sends, regardless of the frequent/rare change gating.
    m_forcedPanel.store(static_cast<int>(panel));
    m_forcedSeq.fetch_add(1);

    // Deliberately bypasses the rebuild window in buildWindowElapsed(): a broadcaster
    // keypress is a discrete user action and must reach the overlay now, not up to half a
    // throttle later. Rare enough that its cost does not matter.
    publishSnapshot();
}

// ============================================================================
// Server Thread
// ============================================================================

// NOLINTNEXTLINE(readability-function-size): predates the 250-line cap; split it, never grow it
void HttpServer::serverThread() {
    // m_server is created by start() on the game thread so that stop()
    // can safely call m_server->stop() without racing on the pointer.
    //
    // Exception barrier: an uncaught throw inside a std::thread calls
    // std::terminate() and kills the host game process. httplib catches
    // most exceptions inside request handlers, but the setup code below
    // (file I/O, route registration, etc.) and the chunked SSE provider can
    // still escape, so wrap the whole thread body.
    try {

        // The pre-routing handler serves ALL static files (there is no httplib
        // mount: the overlay lives in the data pack, loose copy first). /sw.js
        // and /custom.css are special-cased inside it because they need custom
        // serving (version substitution and no-cache headers).
        //
        // GET /sw.js - service worker, with PLUGIN_VERSION substituted into the
        // cache name so a plugin update automatically invalidates cached overlay
        // assets in the browser. Read like any other web file (a loose copy
        // synced from Documents wins over the pack); the substitution runs on
        // whichever copy is served.
        //
        // GET /custom.css - user style overrides, served with no-cache so edits
        // show up on the next browser reload without waiting for HTTP cache
        // expiry (the generic branch sets no cache headers, leaving freshness
        // to the browser's heuristics).
        // The service worker also bypasses caching for this path (see sw.js).
        //
        // Every request first passes the Host and Origin checks (see
        // http_server_internal.h), before anything is served or an SSE slot
        // is taken, and no CORS header is sent. The overlay is served from
        // here and reads its API from the same origin, OBS included.
        m_server->set_pre_routing_handler(
            [this](const httplib::Request& req, httplib::Response& res) {
            const std::string host = req.get_header_value("Host");
            if (!http_server_detail::isAllowedHost(host)
                || !http_server_detail::isSameOrigin(req.get_header_value("Origin"), host)) {
                res.status = 403;
                return httplib::Server::HandlerResponse::Handled;
            }
            if (req.method != "GET" && req.method != "HEAD") {
                return httplib::Server::HandlerResponse::Unhandled;
            }
            if (req.path == "/sw.js") {
                std::string body;
                if (!DataPack::readFile(m_webRoot + "\\sw.js", body)) {
                    res.status = 404;
                    return httplib::Server::HandlerResponse::Handled;
                }
                const std::string placeholder = "__PLUGIN_VERSION__";
                const size_t versionLen = std::strlen(PLUGIN_VERSION);
                size_t pos = 0;
                while ((pos = body.find(placeholder, pos)) != std::string::npos) {
                    body.replace(pos, placeholder.size(), PLUGIN_VERSION);
                    pos += versionLen;
                }
                // Service workers must be served with a JS MIME type and should
                // not be cached by the HTTP layer so updates are picked up
                // promptly.
                res.set_header("Cache-Control", "no-cache");
                res.set_content(body, "application/javascript; charset=utf-8");
                return httplib::Server::HandlerResponse::Handled;
            }
            if (req.path == "/custom.css") {
                std::string body;
                if (!DataPack::readFile(m_webRoot + "\\custom.css", body)) {
                    res.status = 404;
                    return httplib::Server::HandlerResponse::Handled;
                }
                res.set_header("Cache-Control", "no-cache");
                res.set_content(body, "text/css; charset=utf-8");
                return httplib::Server::HandlerResponse::Handled;
            }
            // Every other static file. The overlay ships inside the data pack,
            // which httplib's mount point (it reads the disk itself) cannot see,
            // so the files are served from here: a loose copy first (a player's
            // own, synced from Documents), else the pack. A miss falls through to
            // the API routes and httplib's 404.
            if (req.path.compare(0, 5, "/api/") != 0) {
                std::string rel = req.path;
                if (rel.empty() || rel.back() == '/') rel += "index.html";
                if (!http_server_detail::isServableWebPath(rel)) {
                    res.status = 404;
                    return httplib::Server::HandlerResponse::Handled;
                }
                std::string body;
                if (DataPack::readFile(m_webRoot + rel, body)) {
                    res.set_content(body, http_server_detail::contentTypeFor(rel));
                    return httplib::Server::HandlerResponse::Handled;
                }
            }
            return httplib::Server::HandlerResponse::Unhandled;
        });

        // GET /api/logos - list PNG files in the logos/ subdirectory
        m_server->Get("/api/logos", [this](const httplib::Request&, httplib::Response& res) {
            // Collect filenames first so we can sort for consistent order
            std::vector<std::string> files;
            for (const DataPack::Entry& e : DataPack::list(m_webRoot + "\\logos", "*.png")) {
                if (!e.isDir) files.emplace_back(e.name);
            }
            std::sort(files.begin(), files.end());

            std::string json = "[";
            for (size_t i = 0; i < files.size(); ++i) {
                if (i > 0) json += ',';
                appendJsonString(json, files[i].c_str());
            }
            json += ']';
            res.set_content(json, "application/json");
        });

        // GET /api/state - JSON snapshot (for initial load / polling fallback)
        m_server->Get("/api/state", [this](const httplib::Request&, httplib::Response& res) {
            // Record the poll so the game thread keeps the snapshot fresh
            // (see hasActiveClients) - the first response after an idle
            // period may be stale until the next data change rebuilds it
            m_lastStatePollMs.store(steadyNowMs());
            MutexLock lock(m_dataMutex);
            res.set_content(m_cachedJson, "application/json");
        });

        // GET /api/events - SSE stream (push on data change)
        m_server->Get("/api/events", [this](const httplib::Request&, httplib::Response& res) {
            // Reject if too many SSE connections (avoid starving the thread pool).
            // Reserve the slot atomically: a plain load()-then-increment lets N
            // concurrent requests all pass the check before any of them increments.
            // fetch_add returns the prior value; if we're already at the cap, roll
            // back the speculative reservation and reject. The matching decrement is
            // the content provider's resource releaser (runs on any exit path).
            if (m_sseConnections.fetch_add(1) >= MAX_SSE_CONNECTIONS) {
                --m_sseConnections;
                res.status = 503;
                res.set_content("{\"error\":\"Too many connections\"}", "application/json");
                return;
            }
            m_sseConnectsTotal.fetch_add(1, std::memory_order_relaxed);

            res.set_header("Cache-Control", "no-cache");
            res.set_header("Connection", "keep-alive");
            res.set_header("X-Accel-Buffering", "no");

            res.set_chunked_content_provider(
                "text/event-stream",
                // Content provider - called by httplib to generate SSE data
                [this](size_t /*offset*/, httplib::DataSink& sink) -> bool {
                    // Slot already reserved atomically in the GET handler above;
                    // the resource releaser below balances it with a decrement.

                    // Per-client sequence tracking — each client independently
                    // detects new data by comparing against the global sequence.
                    // This avoids the race where m_dataChanged=false starved
                    // the second client when two wake from the same notify.
                    uint64_t clientSeq = 0;

                    // Send initial snapshot immediately
                    {
                        MutexLock lock(m_dataMutex);
                        clientSeq = m_sseSequence;
                        std::string sseMsg = "id: " + std::to_string(clientSeq)
                            + "\ndata: " + m_cachedJson + "\n\n";
                        if (!sink.write(sseMsg.data(), sseMsg.size())) {
                            return false;
                        }
                    }

                    const int throttleMs = m_throttleMs.load();

                    // Keepalive cadence for idle connections — a failed write
                    // detects dead clients so their slot is released. Fixed and
                    // independent of the throttle (the throttle bounds how OFTEN
                    // data is pushed, not how often an idle stream is probed).
                    constexpr auto kKeepaliveInterval = std::chrono::seconds(15);

                    // Loop: wait for data changes, then push updates — but never
                    // more than one push per throttleMs (the documented contract
                    // of webServerThrottleMs: min interval between SSE pushes).
                    // Pushes arriving inside the throttle window coalesce: after
                    // waiting out the remainder we re-read m_sseSequence and send
                    // the LATEST cached snapshot, so nothing is lost — only
                    // intermediate snapshots are skipped.
                    auto lastPush = std::chrono::steady_clock::now();
                    while (!m_shutdownRequested) {
                        std::string sseMsg;
                        {
                            CvLock lock(m_dataMutex);
                            // The predicate runs with the lock held (the cv
                            // contract) — MXB_REQUIRES tells the analysis so.
                            m_dataCondition.wait_for(lock.native(), kKeepaliveInterval,
                                [this, clientSeq]() MXB_REQUIRES(m_dataMutex) {
                                    return m_sseSequence > clientSeq || m_shutdownRequested.load();
                                });

                            if (m_shutdownRequested) return false;

                            if (m_sseSequence > clientSeq && throttleMs > 0) {
                                // Data pending — enforce the min interval since
                                // the last push before sending it.
                                auto nextAllowed = lastPush + std::chrono::milliseconds(throttleMs);
                                m_dataCondition.wait_until(lock.native(), nextAllowed,
                                    [this] { return m_shutdownRequested.load(); });
                                if (m_shutdownRequested) return false;
                            }

                            if (m_sseSequence > clientSeq) {
                                clientSeq = m_sseSequence;
                                sseMsg = "id: " + std::to_string(clientSeq)
                                    + "\ndata: " + m_cachedJson + "\n\n";
                            }
                        }

                        if (!sseMsg.empty()) {
                            lastPush = std::chrono::steady_clock::now();
                            if (!sink.write(sseMsg.data(), sseMsg.size())) {
                                return false;
                            }
                        } else {
                            // SSE comment keepalive — ignored by EventSource,
                            // but a failed write detects dead connections
                            if (!sink.write(":keepalive\n\n", 12)) {
                                return false;
                            }
                        }
                    }

                    return false;  // Shutdown requested
                },
                // Resource releaser - called when content provider returns (any exit path)
                [this](bool /*success*/) {
                    --m_sseConnections;
                }
            );
        });

        // Bind and listen (localhost only by default for security).
        // Use 0.0.0.0 to allow connections from other machines on the network.
        // start() calls wait_until_ready() + is_running() to detect success/failure.
        int port = m_port.load();
        std::string bindAddr = getBindAddress();
        m_server->listen(bindAddr.c_str(), port);

    } catch (const std::exception& e) {
        DEBUG_WARN_F("HttpServer thread terminated by exception: %s", e.what());
        // No thread is alive to serve requests anymore — clear the flag so
        // onDataChanged stops building snapshots that nobody will read.
        m_running = false;
        // If we threw *before* listen() bound the port, is_running_ was never set;
        // decommission() unblocks start()'s wait_until_ready() so it doesn't spin forever.
        if (m_server) m_server->decommission();
    } catch (...) {
        DEBUG_WARN("HttpServer thread terminated by unknown exception");
        m_running = false;
        if (m_server) m_server->decommission();
    }
}

// ============================================================================
// core/plugin_thread.cpp
// See plugin_thread.h for the design rationale.
// ============================================================================
#include "plugin_thread.h"
#include "thread_detach_grace.h"
#include "thread_start.h"

#include "ui_config.h"
#include "hud_manager.h"
#include "plugin_data.h"
#include "../handlers/draw_handler.h"
#include "../diagnostics/logger.h"

#include <future>
#include <memory>
#ifdef MXBMRP3_TEST_BUILD
#include <stdexcept>
#endif

PluginThread& PluginThread::getInstance() {
    static PluginThread instance;
    return instance;
}

PluginThread::~PluginThread() {
    // Static-teardown backstop: fires ONLY when the orchestrated shutdown
    // (stop(), a clean join) was skipped — the DLL unloaded without the
    // Shutdown() export. Never joins here: that deadlocks on the loader lock
    // (see stop() vs here in plugin_thread.h). The whole rationale, the
    // bounded spin and the grace live in thread_detach_grace.h.
    if (m_thread.joinable()) {
        m_run.store(false, std::memory_order_release);
        { MutexLock lk(m_qMutex); m_cv.notify_all(); }
        ThreadTeardown::spinThenDetach(m_thread, m_workerFinished);
    }
}

bool PluginThread::onWorkerThread() const {
    return m_enabled.load(std::memory_order_acquire) &&
           std::this_thread::get_id() == m_workerId;
}

void PluginThread::start() {
    if (m_enabled.load(std::memory_order_acquire)) return;   // already running
    if (!UiConfig::getInstance().getPluginThread()) return;  // opt-in only
    // A worker that just died by exception clears m_enabled, so reconcileEnabled()
    // could race its two loads and land here before noticing m_aborted. Never
    // start over an un-reaped abort — the next reconcile pass joins + latches.
    if (m_aborted.load(std::memory_order_acquire)) return;
    // Reap a previous thread that was never joined (defense in depth; the abort
    // path above is handled by reconcileEnabled's stop(), which joins).
    if (m_thread.joinable()) {
        try { m_thread.join(); } catch (...) {}
    }

    m_run.store(true, std::memory_order_release);
    m_workerFinished.store(false, std::memory_order_release);
    m_aborted.store(false, std::memory_order_release);
    const bool started = ThreadStart::start(m_thread, "PluginThread", [this]() {
        // Top-level guard: an uncaught throw in a std::thread body calls
        // std::terminate() and takes the host game down with it.
        try {
            threadMain();
        } catch (...) {
            DEBUG_ERROR("PluginThread worker terminated by exception");
            // Self-heal: without this, enabled() stays true and every game
            // callback keeps enqueueing closures into a queue nobody drains —
            // unbounded growth inside the host plus a frozen HUD. Flag the
            // abort so reconcileEnabled() (game thread) joins this thread and
            // drains the backlog in order, then clear enabled() so routing
            // falls back to inline execution immediately. ORDER MATTERS:
            // aborted-before-enabled means a concurrent reconcileEnabled() can
            // never observe "not running, not aborted" and start() a new
            // worker over this not-yet-joined thread (std::terminate).
            m_aborted.store(true, std::memory_order_release);
            m_enabled.store(false, std::memory_order_release);
        }
        // LAST: signal the destructor's spin-wait that we've left our code.
        m_workerFinished.store(true, std::memory_order_release);
    });
    if (!started) {
        // Refused (thread_start.h): every callback runs inline, as with the
        // option off, and stays so until the option is toggled off and on (the
        // abort's latch: reconcileEnabled() would otherwise ask every frame).
        m_run.store(false, std::memory_order_release);
        m_workerFinished.store(true, std::memory_order_release);
        m_abortLatched = true;
        return;
    }
    m_workerId = m_thread.get_id();
    m_enabled.store(true, std::memory_order_release);
    DEBUG_INFO("PluginThread: worker started (game-thread isolation ON)");
}

void PluginThread::stop() {
    if (!m_thread.joinable()) return;

    // Stop accepting new async work on the game thread. Clearing enabled() first
    // makes every routing helper fall back to inline execution during teardown.
    m_enabled.store(false, std::memory_order_release);
    m_run.store(false, std::memory_order_release);
    { MutexLock lk(m_qMutex); m_cv.notify_all(); }
    try { m_thread.join(); } catch (...) {}

    // Drain whatever the worker didn't get to, inline on the calling (game) thread —
    // the worker is joined, so this is single-threaded and safe. Keeps PluginData
    // consistent for the shutdown-time stats/settings saves.
    std::deque<std::function<void()>> leftover;
    { MutexLock lk(m_qMutex); leftover.swap(m_queue); }
    // A throwing leftover must not stop the drain (the rest still need to run
    // for the shutdown saves), but it must not vanish either: it is a command
    // whose state change never landed. Logger outlives every singleton but
    // PluginManager, so logging here is safe.
    for (auto& cmd : leftover) {
        try {
            if (cmd) cmd();
        } catch (const std::exception& e) {
            DEBUG_WARN_F("PluginThread: leftover command threw at shutdown: %s", e.what());
        } catch (...) {
            DEBUG_WARN("PluginThread: leftover command threw a non-std exception at shutdown");
        }
    }
    DEBUG_INFO("PluginThread: worker stopped");
}

void PluginThread::reconcileEnabled() {
    if (m_aborted.load(std::memory_order_acquire)) {
        // The worker died by exception (it already cleared enabled(), so callbacks
        // have been running inline since). Join the finished thread and run the
        // stranded backlog inline, in FIFO order, so PluginData ends up consistent
        // — stop() does exactly that. Then LATCH threaded mode off: without the
        // latch this function would restart the worker on the very next frame,
        // and a persistent failure would respawn a thread per frame.
        stop();
        m_aborted.store(false, std::memory_order_release);
        m_abortLatched = true;
        DEBUG_ERROR("PluginThread: worker aborted - falling back to synchronous mode "
                    "(toggle [Advanced] pluginThread off and on to re-enable)");
    }
    bool desired = UiConfig::getInstance().getPluginThread();
    if (m_abortLatched) {
        // Stay in synchronous mode until the user explicitly turns the flag off
        // (which clears the latch and re-arms a future opt-in).
        if (!desired) m_abortLatched = false;
        return;
    }
    bool running = m_enabled.load(std::memory_order_acquire);
    if (desired == running) return;
    if (desired) start();
    else         stop();
}

void PluginThread::enqueue(std::function<void()> fn) {
    if (!fn) return;
    {
        MutexLock lk(m_qMutex);
        m_queue.push_back(std::move(fn));
    }
    m_cv.notify_one();
}

void PluginThread::flush() {
    if (!enabled() || onWorkerThread()) return;

    // 1) FIFO sentinel: guarantees every command queued before now has run.
    //
    // The promise is SHARED-OWNED and captured BY VALUE, not by reference to a
    // local. Both properties are load-bearing, and they are coupled to the
    // bounded wait below: that wait can return while the sentinel is still
    // sitting in m_queue (worker died before draining it), after which stop()'s
    // leftover drain still runs it. With a by-reference capture that call would
    // touch a promise whose stack frame is long gone — the exact use-after-free
    // cppcheck flags as `danglingLifetime` here. Shared ownership keeps the
    // promise alive for as long as EITHER side still references it, so the late
    // set_value() lands somewhere valid and is simply ignored.
    auto done = std::make_shared<std::promise<void>>();
    std::future<void> fut = done->get_future();
    enqueue([done]() { done->set_value(); });

    // BOUNDED, not fut.wait(): threadMain() moves the whole batch out of m_queue
    // (batch.swap) BEFORE running any of it, so a worker that throws in that
    // window destroys the sentinel with the unwound batch and never calls
    // set_value(). An unbounded wait would park the CALLING thread forever — and
    // because reconcileEnabled()'s abort self-heal runs on that same thread,
    // nothing could ever reap the worker and recover. Timing out instead turns a
    // permanent hang into a logged, diagnosable failure.
    if (fut.wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
        DEBUG_ERROR("PluginThread: flush() timed out waiting for the worker sentinel "
                    "(worker died mid-batch?) - continuing unsynchronized");
        return;
    }

    // 2) Wait for the worker to finish any frame build that a Draw requested and go
    //    back to idle — otherwise produceFrame() could still be touching PluginData
    //    while the caller reads a snapshot on this thread.
    //
    // Also exits on m_aborted: a worker that died by exception leaves m_run true
    // (only stop() clears it) and m_idle false (cleared right after the CV wait),
    // so those two conditions alone would spin this thread forever on exactly the
    // failure the sentinel timeout above is there to survive.
    const auto idleDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (m_run.load(std::memory_order_acquire) &&
           !m_idle.load(std::memory_order_acquire) &&
           !m_aborted.load(std::memory_order_acquire)) {
        if (std::chrono::steady_clock::now() >= idleDeadline) {
            DEBUG_ERROR("PluginThread: flush() timed out waiting for the worker to go idle");
            return;
        }
        std::this_thread::yield();
    }
}

void PluginThread::requestFrame(int iState) {
    m_drawState.store(iState, std::memory_order_relaxed);

    // Measure FPS from the real Draw cadence on the game thread (this is the true
    // frame rate regardless of how often the worker actually rebuilds). EMA-smoothed;
    // m_fpsLastTp / m_fpsEma are touched only here (game thread), m_fps is the atomic
    // the worker reads. steady_clock is monotonic, so dt is always >= 0.
    auto now = std::chrono::steady_clock::now();
    if (m_fpsLastTp.time_since_epoch().count() != 0) {
        double dtMs = std::chrono::duration<double, std::milli>(now - m_fpsLastTp).count();
        if (dtMs > 0.0) {
            double inst = 1000.0 / dtMs;
            m_fpsEma = (m_fpsEma > 0.0f) ? (m_fpsEma * 0.9f + static_cast<float>(inst) * 0.1f)
                                         : static_cast<float>(inst);
            m_fps.store(m_fpsEma, std::memory_order_relaxed);
        }
    }
    m_fpsLastTp = now;

    {
        MutexLock lk(m_qMutex);
        m_frameRequested = true;
    }
    m_cv.notify_one();
}

bool PluginThread::takeFrame(const SPluginQuad_t*& quads, int& numQuads,
                             const SPluginString_t*& strings, int& numStrings,
                             hudlayers::Layers* layers) {
    if (!m_frameBuffer.everProduced()) return false;
    // Adopt the latest finished frame. The returned reference stays valid until the
    // next takeFrame() (the buffer won't reuse this slot before then) — matching the
    // game's "read the quads after Draw returns" contract.
    const Frame& f = m_frameBuffer.acquire();
    quads = f.quads.empty() ? nullptr : f.quads.data();
    numQuads = static_cast<int>(f.quads.size());
    strings = f.strings.empty() ? nullptr : f.strings.data();
    numStrings = static_cast<int>(f.strings.size());
    if (layers) {
        layers->spans = f.spans.empty() ? nullptr : f.spans.data();
        layers->spanCount = static_cast<int>(f.spans.size());
        layers->layerCount = f.layerCount;
    }
    return true;
}

void PluginThread::buildAndPublishFrame() {
    HudManager& hud = HudManager::getInstance();

    // Run the full update + collect on THIS (worker) thread. produceFrame() owns the
    // input poll, hotkeys, HUD rebuilds, companion submit and display-target gating —
    // everything the synchronous draw() used to do on the game thread. Time it so the
    // PerformanceHud / BenchmarkWidget stay live off-thread.
    long long buildStart = DrawHandler::getCurrentTimeUs();
    hud.produceFrame(m_drawState.load(std::memory_order_relaxed));
    long long buildUs = DrawHandler::getCurrentTimeUs() - buildStart;

    // Publish the plugin's per-frame metrics on the worker (the PluginData owner), so
    // the PerformanceHud reflects real numbers instead of a frozen last value. Plugin
    // time = this build + the event-callback time accumulated on the worker since the
    // last build (mirrors the sync-mode "total plugin time this frame", now off the
    // game thread). FPS comes from the true Draw cadence measured in requestFrame.
    {
        long long cbUs = DrawHandler::consumeAccumulatedCallbackTime();
        float fps = m_fps.load(std::memory_order_relaxed);
        float pluginMs = static_cast<float>(buildUs + cbUs) / 1000.0f;
        float budgetMs = (fps > 0.0f) ? (1000.0f / fps) : 16.67f;
        float pct = (budgetMs > 0.0f) ? (pluginMs / budgetMs) * 100.0f : 0.0f;
        if (fps > 0.0f) {
            PluginData::getInstance().updateDebugMetrics(fps, pluginMs, pct);
        }
        // Keep the benchmark widget's render-count row correct too (it's set in
        // DrawHandler in sync mode, which threaded Draw bypasses).
        auto& bm = PluginData::getInstance().getBenchmarkMetrics();
        if (bm.active) {
            bm.totalQuads = static_cast<int>(hud.gameFrameQuads().size());
            bm.totalStrings = static_cast<int>(hud.gameFrameStrings().size());
        }
    }

    // Copy the freshly built in-game frame into our write slot (the game reads a
    // stable copy, decoupled from HudManager's members which we overwrite next build).
    Frame& w = m_frameBuffer.writeSlot();
    if (hud.inGameFrameSuppressed()) {
        w.quads.clear();
        w.strings.clear();
        w.spans.clear();
        w.layerCount = 0;
    } else {
        w.quads = hud.gameFrameQuads();
        w.strings = hud.gameFrameStrings();
        w.spans = hud.gameFrameSpans();
        w.layerCount = hud.gameFrameLayerCount();
    }

    // Publish: the write slot becomes the latest ready frame; a recycled slot is taken
    // for the next build. Never touches the game's display slot.
    m_frameBuffer.publish();
}

void PluginThread::threadMain() {
    while (m_run.load(std::memory_order_acquire)) {
        std::deque<std::function<void()>> batch;
        bool doFrame = false;
        {
            CvLock lk(m_qMutex);
            m_idle.store(true, std::memory_order_release);
            // Predicate runs with the lock held (cv contract) — see thread_safety.h.
            m_cv.wait(lk.native(), [this]() MXB_REQUIRES(m_qMutex) {
                return !m_run.load(std::memory_order_acquire) ||
                       !m_queue.empty() || m_frameRequested;
            });
            m_idle.store(false, std::memory_order_release);
            batch.swap(m_queue);
            doFrame = m_frameRequested;
            m_frameRequested = false;
        }

#ifdef MXBMRP3_TEST_BUILD
        // Test-only fault injection (see testAbortWorker()): escape the loop the
        // way a real allocation/CV failure would, past the per-command guards.
        if (m_testAbort.exchange(false, std::memory_order_acq_rel)) {
            throw std::runtime_error("test-injected worker abort");
        }
#endif

#ifdef MXBMRP3_TEST_BUILD
        // Test-only fault injection (see testSwallowBatches()): drop the batch the
        // way an unwind would, having already taken it off m_queue. Any flush()
        // sentinel in it is abandoned unrun.
        if (m_testSwallow.load(std::memory_order_acquire)) {
            batch.clear();
            continue;
        }
#endif

        // Execute queued callbacks in FIFO order (preserves the game's callback
        // ordering). Always finish the whole batch — even if a stop was signalled
        // mid-batch — so already-dequeued commands aren't silently dropped (stop()'s
        // drain only covers what's still in m_queue). Each is individually guarded so
        // one bad command can't kill the worker or skip the rest.
        for (auto& cmd : batch) {
            try { if (cmd) cmd(); } catch (...) {
                DEBUG_ERROR("PluginThread: queued callback threw");
            }
        }

        if (doFrame && m_run.load(std::memory_order_acquire)) {
            try { buildAndPublishFrame(); } catch (...) {
                DEBUG_ERROR("PluginThread: frame build threw");
            }
        }
    }
}

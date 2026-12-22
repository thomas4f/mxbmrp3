// ============================================================================
// core/first_send_gate.h
// Lets ONE thread make the process's first web request, and holds the others
// back until it has been sent.
//
// WHY. ReShade 5.3.0 to 6.7.3, installed as opengl32.dll, hooks Windows' socket
// functions and keeps each original in a function-local static that is not
// initialised thread-safely. Two threads making their FIRST send at the same
// moment race on it: the second reads the pointer before the first has stored
// it, calls address 0, and the game dies ("unknown+0x0" under OPENGL32.dll and
// webio.dll in the crash reports; crash_analysis/known_game_crashes.json,
// reshade-network-hook-null-call). ReShade fixed it in 6.8.0, but players keep
// old copies for years, and at launch this plugin starts several requests on
// separate threads at once - which is exactly what the race needs.
//
// It is not our bug and this does not fix it: the game's own first send, or
// another plugin's, can still collide. It removes OUR pair of threads from the
// race, which is the one collision we can rule out.
//
// WHAT IT DOES. The first caller of enter() becomes the sender and goes ahead;
// callers that arrive while it is in flight wait. When a sender reports its
// request as sent the gate opens for good and costs one atomic load from then
// on. If the sender's request never reached the network (offline, DNS), the
// next caller becomes the sender instead, because nothing was sent yet.
//
// BOUNDED, AND STILL ONE AT A TIME. A sender that has not reported back within
// maxWaitMs (slow DNS or connect at boot) loses its turn: ONE waiter takes the
// sender role and goes, the rest keep waiting behind it. Opening the gate for
// every waiter at that point would start their first sends together, which is
// the race itself. A shutdown must not wait on any of this, so PluginManager
// calls open() before it joins the workers. All of it runs on the workers' own
// threads, never the game thread.
//
// NOT COVERED: HttpServer. Its sockets go through httplib's send/recv on its
// own threads, a different pair of ReShade hooks, and only once a browser or
// OBS connects. Nothing in the crash reports points there.
//
// Pure std, so tests/unit/test_first_send_gate.cpp drives it without WinHTTP.
// The WinHTTP call sites reach it through winHttpSendAndReceive() only
// (core/winhttp_send.h).
// ============================================================================
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>

#include "thread_safety.h"

class FirstSendGate {
public:
    // Long enough for a healthy first request (a TLS handshake, ~100-300 ms),
    // short enough that a dead connection delays the others only once.
    static constexpr int DEFAULT_MAX_WAIT_MS = 2000;

    static FirstSendGate& getInstance() {
        static FirstSendGate instance;
        return instance;
    }

    FirstSendGate() = default;
    FirstSendGate(const FirstSendGate&) = delete;
    FirstSendGate& operator=(const FirstSendGate&) = delete;

    // Call before sending. Returns 0 when the caller may simply send (the gate
    // is open). Otherwise the caller is the sender and gets its turn number,
    // which it must hand to finish() once its request was sent or has failed.
    unsigned enter(int maxWaitMs = DEFAULT_MAX_WAIT_MS) {
        if (m_open.load(std::memory_order_acquire)) return 0;
        const auto maxWait = std::chrono::milliseconds(maxWaitMs);
        CvLock lk(m_mutex);
        while (!m_open.load(std::memory_order_acquire)) {
            const auto now = std::chrono::steady_clock::now();
            // Free, or the current sender has overstayed: this caller's turn.
            if (!m_inFlight || now >= m_turnStart + maxWait) {
                m_inFlight = true;
                m_turnStart = now;
                if (++m_turn == 0) ++m_turn;   // 0 means "not the sender"
                return m_turn;
            }
            m_cv.wait_until(lk.native(), m_turnStart + maxWait);
        }
        return 0;
    }

    // A sender's report. sent=true: a request went out, the gate opens for
    // good (also from a sender that had lost its turn: the first send has been
    // made either way). sent=false: nothing reached the network, so the next
    // caller of enter() takes the turn - unless this sender had already lost it.
    void finish(unsigned turn, bool sent) {
        {
            MutexLock lock(m_mutex);
            if (sent) m_open.store(true, std::memory_order_release);
            else if (turn == m_turn) m_inFlight = false;
        }
        m_cv.notify_all();
    }

    // Opens the gate unconditionally and releases every waiter. Shutdown calls
    // this before joining the workers, so none of them sits out a wait.
    void open() {
        {
            MutexLock lock(m_mutex);
            m_open.store(true, std::memory_order_release);
        }
        m_cv.notify_all();
    }

    bool isOpen() const { return m_open.load(std::memory_order_acquire); }

private:
    Mutex m_mutex;
    std::condition_variable m_cv;
    bool m_inFlight MXB_GUARDED_BY(m_mutex) = false;
    unsigned m_turn MXB_GUARDED_BY(m_mutex) = 0;
    std::chrono::steady_clock::time_point m_turnStart MXB_GUARDED_BY(m_mutex);
    // Read on the fast path without the mutex, by every worker thread.
    std::atomic<bool> m_open{false};
};

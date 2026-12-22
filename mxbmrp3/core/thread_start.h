// ============================================================================
// core/thread_start.h
// Starting a worker thread, with the system's refusal as an answer instead of
// an exception. Every std::thread the plugin starts goes through here.
//
// WHY. std::thread's constructor throws std::system_error when the system will
// not make a thread: on Windows when the process is out of resources, in the
// browser build always. Thrown from a game callback, that left the callback
// half done: from Startup, the plugin came up without HUDs, stats or the
// welcome (the update check's thread, the browser build's slow loads). Here a
// refusal is a false return and one log line, and each caller turns only its
// own feature off, in a state that says so (the update check reads failed).
//
// Tests refuse threads on purpose (testRefuse, MXBMRP3_Test_RefuseThreads):
// the refusal is thrown inside the same try as std::thread's own, so the
// catch is what a test pins.
// ============================================================================
#pragma once

#include <exception>
#include <system_error>
#include <thread>
#include <utility>

namespace ThreadStart {

// Logs that `who`'s thread could not start, and why.
void refused(const char* who, const char* why);

#ifdef MXBMRP3_TEST_BUILD
// Refuse the threads of `who` ("*" = every thread, nullptr = none) from now on.
void testRefuse(const char* who);
bool testRefuses(const char* who);
#endif

// Starts `body` on `thread` (which must not be joinable). false = the system
// refused: `thread` stays empty, the refusal is logged, and the caller puts its
// feature in its off state.
template <typename F>
bool start(std::thread& thread, const char* who, F&& body) {
    try {
#ifdef MXBMRP3_TEST_BUILD
        if (testRefuses(who))
            throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again),
                                    "refused by a test");
#endif
        thread = std::thread(std::forward<F>(body));  // banned-ok: the one construction (rule 6)
        return true;
    } catch (const std::exception& e) {
        refused(who, e.what());
        return false;
    }
}

}  // namespace ThreadStart

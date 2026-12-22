// ============================================================================
// core/thread_start.cpp
// The refusal side of ThreadStart (thread_start.h): the log line, and the
// test build's refusal switch.
// ============================================================================
#include "thread_start.h"
#include "../diagnostics/logger.h"
#ifdef MXBMRP3_TEST_BUILD
#include "thread_safety.h"
#include <cstring>
#include <string>
#endif

namespace ThreadStart {

void refused(const char* who, const char* why) {
    DEBUG_WARN_F("%s: thread could not start (%s); off", who, why);
}

#ifdef MXBMRP3_TEST_BUILD
namespace {
Mutex s_mutex;
std::string s_refused MXB_GUARDED_BY(s_mutex);   // "" = none, "*" = every thread
}  // namespace

void testRefuse(const char* who) {
    MutexLock lock(s_mutex);
    s_refused = who ? who : "";
}

bool testRefuses(const char* who) {
    MutexLock lock(s_mutex);
    return !s_refused.empty() && (s_refused == "*" || s_refused == who);
}
#endif

}  // namespace ThreadStart

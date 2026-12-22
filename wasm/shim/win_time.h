// ============================================================================
// wasm/shim/win_time.h
// The Win32 clock calls for the browser build, the second deliberate exception
// to windows.h's "every call fails" rule (the file calls are the first). They
// read the browser's clocks through POSIX clock_gettime/localtime_r.
//
// Why not a stub: a stopped clock is not a feature the browser can switch off.
// The plugin's frame clock (DrawHandler::getCurrentTimeUs) is the
// QueryPerformanceCounter tick, so with a failing one everything timed by it
// froze: the Breakout ball never moved, the easter egg's click count never ran
// out, and anything that waits or fades on that clock waited forever.
//
// Not here, still failing in windows.h: the FILETIME/SYSTEMTIME converters and
// CompareFileTime, which only the data-folder tidy-up reads.
// Included by windows.h after its types; C++ only, like the rest of the shim.
// ============================================================================
#pragma once
#include <ctime>

// Microseconds on the monotonic clock.
static inline long long wasmMonotonicUs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<long long>(t.tv_sec) * 1000000LL + t.tv_nsec / 1000;
}
// At 10 MHz, the frequency Windows 10 and later report. Not 1 MHz: the plugin
// takes exactly 1 MHz for its own fallback and warns that the counter failed.
static inline BOOL QueryPerformanceCounter(LARGE_INTEGER* v) { v->QuadPart = wasmMonotonicUs() * 10; return TRUE; }
static inline BOOL QueryPerformanceFrequency(LARGE_INTEGER* v) { v->QuadPart = 10000000; return TRUE; }
static inline ULONGLONG GetTickCount64() { return static_cast<ULONGLONG>(wasmMonotonicUs() / 1000); }
static inline DWORD GetTickCount() { return static_cast<DWORD>(GetTickCount64()); }

// Wall clock: FILETIME counts 100 ns since 1601-01-01 UTC.
static inline void GetSystemTimeAsFileTime(LPFILETIME f) {
    timespec t{};
    clock_gettime(CLOCK_REALTIME, &t);
    const unsigned long long v = (static_cast<unsigned long long>(t.tv_sec) + 11644473600ULL) * 10000000ULL +
                                 static_cast<unsigned long long>(t.tv_nsec / 100);
    f->dwLowDateTime = static_cast<DWORD>(v);
    f->dwHighDateTime = static_cast<DWORD>(v >> 32);
}
static inline void wasmSystemTime(SYSTEMTIME* s, bool local) {
    timespec t{};
    clock_gettime(CLOCK_REALTIME, &t);
    tm c{};
    if (local) localtime_r(&t.tv_sec, &c); else gmtime_r(&t.tv_sec, &c);
    s->wYear = static_cast<WORD>(c.tm_year + 1900);
    s->wMonth = static_cast<WORD>(c.tm_mon + 1);
    s->wDayOfWeek = static_cast<WORD>(c.tm_wday);
    s->wDay = static_cast<WORD>(c.tm_mday);
    s->wHour = static_cast<WORD>(c.tm_hour);
    s->wMinute = static_cast<WORD>(c.tm_min);
    s->wSecond = static_cast<WORD>(c.tm_sec);
    s->wMilliseconds = static_cast<WORD>(t.tv_nsec / 1000000);
}
static inline void GetLocalTime(SYSTEMTIME* s) { wasmSystemTime(s, true); }
static inline void GetSystemTime(SYSTEMTIME* s) { wasmSystemTime(s, false); }

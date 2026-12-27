// ============================================================================
// core/crash_context.cpp
// Runtime half of crash_context.h: keeps the two fragments current on the
// game thread and hands them to the crash filter.
//
// Each fragment lives in a pair of slots. The game thread renders into the
// slot the filter is NOT reading, then publishes it with one atomic store, so
// a crash on another thread mid-update reads the previous, whole fragment.
// ============================================================================
#include "crash_context.h"
#include "plugin_data.h"
#include "plugin_constants.h"

#include <windows.h>
#include <psapi.h>
#include <atomic>
#include <cstring>

namespace {

char s_sessionSlots[2][CrashContext::SESSION_FRAG_SIZE] = {};
std::atomic<int> s_sessionSlot{0};
char s_addonsSlots[2][CrashContext::ADDONS_FRAG_SIZE] = {};
std::atomic<int> s_addonsSlot{0};
// GetTickCount64 at the last session change; 0 = none yet.
std::atomic<unsigned long long> s_changeTick{0};

// Game thread only: what the published session fragment describes.
struct Fingerprint {
    bool eventLoaded = false;
    int view = -1, serverType = -1, eventType = -1, session = -1, sessionState = -1, riders = 0;
    char track[100] = {};
};
Fingerprint s_last;
bool s_haveLast = false;

// Appends src whole, or not at all (half a fragment would break the marker's
// JSON). Safe in the crash filter: no CRT state, no allocation.
size_t appendWhole(char* out, size_t outSize, size_t used, const char* src) {
    const size_t len = strlen(src);
    if (used + len + 1 > outSize) return used;
    memcpy(out + used, src, len + 1);
    return used + len;
}

bool endsWithDlo(const char* name) {
    const size_t n = strlen(name);
    if (n < 4) return false;
    const char* e = name + n - 4;
    return e[0] == '.' && (e[1] | 0x20) == 'd' && (e[2] | 0x20) == 'l' && (e[3] | 0x20) == 'o';
}

}  // namespace

namespace CrashContext {

// change-gate: returns at once unless the type is SessionData / RaceEntries /
// SpectateTarget (Standings never gets past the first line); then compares a
// few ints and one track id, and formats only when one of them moved.
void onDataChanged(DataChangeType changeType) {
    if (changeType != DataChangeType::SessionData && changeType != DataChangeType::RaceEntries &&
        changeType != DataChangeType::SpectateTarget) {
        return;
    }
    const PluginData& pd = PluginData::getInstance();
    const SessionData& sd = pd.getSessionData();

    Fingerprint now;
    now.eventLoaded = sd.trackId[0] != '\0';
    if (now.eventLoaded) {
        now.view = pd.getDrawState();
        now.serverType = sd.serverType;
        now.eventType = sd.eventType;
        now.session = sd.session;
        now.sessionState = sd.sessionState;
        now.riders = static_cast<int>(pd.getRaceEntries().size());
        strncpy_s(now.track, sizeof(now.track), sd.trackId, _TRUNCATE);
    }

    const bool sessionMoved = !s_haveLast || now.eventLoaded != s_last.eventLoaded ||
        now.view != s_last.view || now.serverType != s_last.serverType ||
        now.eventType != s_last.eventType || now.session != s_last.session ||
        now.sessionState != s_last.sessionState || strcmp(now.track, s_last.track) != 0;
    if (!sessionMoved && now.riders == s_last.riders) return;

    Session s;
    s.eventLoaded = now.eventLoaded;
    s.view = now.view;
    s.serverType = now.serverType;
    s.eventType = now.eventType;
    s.session = now.session;
    s.sessionState = now.sessionState;
    s.riders = now.riders;
    s.track = now.track;
    const int next = 1 - s_sessionSlot.load(std::memory_order_relaxed);
    formatSession(s_sessionSlots[next], sizeof(s_sessionSlots[next]), s);
    s_sessionSlot.store(next, std::memory_order_release);
    // A rider joining is not a session change: only the rest restarts the clock.
    // The first event counts as a change too, so a crash in a run's first event
    // still reports the seconds since it loaded.
    if (sessionMoved) s_changeTick.store(GetTickCount64(), std::memory_order_release);

    s_last = now;
    s_haveLast = true;
}

void refreshAddons() {
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&refreshAddons), &self);

    HMODULE mods[512];
    DWORD needed = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) return;
    const int count = static_cast<int>((needed < sizeof(mods) ? needed : sizeof(mods)) / sizeof(HMODULE));

    // Lower-cased basenames, sorted, so the same set reads the same everywhere.
    constexpr int MAX_ADDONS = 32;
    char names[MAX_ADDONS][64];
    int n = 0;
    for (int i = 0; i < count && n < MAX_ADDONS; ++i) {
        if (mods[i] == self) continue;
        char path[MAX_PATH];
        const DWORD len = GetModuleFileNameA(mods[i], path, sizeof(path));
        if (len == 0 || len >= sizeof(path) || !endsWithDlo(path)) continue;
        const char* base = path;
        for (const char* p = path; *p; ++p) {
            if (*p == '\\' || *p == '/') base = p + 1;
        }
        strncpy_s(names[n], sizeof(names[n]), base, _TRUNCATE);
        for (char* p = names[n]; *p; ++p) {
            if (*p >= 'A' && *p <= 'Z') *p = static_cast<char>(*p + ('a' - 'A'));
        }
        ++n;
    }
    for (int i = 1; i < n; ++i) {
        for (int j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; --j) {
            char tmp[64];
            memcpy(tmp, names[j], sizeof(tmp));
            memcpy(names[j], names[j - 1], sizeof(tmp));
            memcpy(names[j - 1], tmp, sizeof(tmp));
        }
    }
    const char* ptrs[MAX_ADDONS] = {};
    for (int i = 0; i < n; ++i) ptrs[i] = names[i];

    const int next = 1 - s_addonsSlot.load(std::memory_order_relaxed);
    formatAddons(s_addonsSlots[next], sizeof(s_addonsSlots[next]), ptrs, n);
    s_addonsSlot.store(next, std::memory_order_release);
}

void copyForCrash(char* out, size_t outSize) {
    if (!out || outSize == 0) return;
    size_t used = 0;
    out[0] = '\0';
    used = appendWhole(out, outSize, used, s_sessionSlots[s_sessionSlot.load(std::memory_order_acquire)]);
    const unsigned long long tick = s_changeTick.load(std::memory_order_acquire);
    if (tick != 0) {
        char secs[40];
        const int w = snprintf(secs, sizeof(secs), ",\"ctx_change_s\":%llu", (GetTickCount64() - tick) / 1000ULL);
        if (w > 0 && static_cast<size_t>(w) < sizeof(secs)) used = appendWhole(out, outSize, used, secs);
    }
    appendWhole(out, outSize, used, s_addonsSlots[s_addonsSlot.load(std::memory_order_acquire)]);
}

}  // namespace CrashContext

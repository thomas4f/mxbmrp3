// ============================================================================
// core/crash_context.h
// What the game was doing, kept ready for the crash handler (analytics 2.35.0).
//
// A game crash's stack says where it died, never what was going on: on track
// or spectating, which session, how many riders, how long since the last
// session change, which other plugins were loaded. Those decide whether a
// crash is one player's or the whole server's (the session-start weather
// crash), and whether an add-on was there at all.
//
// The SEH filter may not allocate, lock or format anything that touches game
// state, so the fragments are rendered HERE, on the game thread, and only
// when what they describe changes. The filter copies two ready strings and
// computes one subtraction (seconds since the last change).
//
// Each fragment is a run of ,"key":value pairs, or empty, so the marker stays
// ONE snprintf. Text values hold only [A-Za-z0-9._-] and single spaces, so
// they embed in JSON verbatim, like the stack frames do.
//
// The pure formatters below are pinned by tests/unit/test_crash_context.cpp.
// The runtime half (crash_context.cpp) - onDataChanged firing off PluginData's
// notification, the fingerprint compare, the change clock and refreshAddons -
// is pinned by tests/integration/tests/crash_context_test.cpp, driven through
// the real callbacks. analytics_wiring_test.cpp pins that the marker's ctx_*
// keys survive the parse-and-forward on the next launch.
// ============================================================================
#pragma once

#include <cstddef>
#include <cstdio>

enum class DataChangeType;

namespace CrashContext {

// Ceiling on one text value: under the analytics sink's string-prop cap (see
// CrashStack::MAX_STACK_CHARS), whole names only, so a value is never cut at
// ingest.
constexpr int MAX_VALUE_CHARS = 176;

// Room for one rendered fragment (keys + values + the separators).
constexpr size_t SESSION_FRAG_SIZE = 320;
constexpr size_t ADDONS_FRAG_SIZE = MAX_VALUE_CHARS + 16;

// Plain numbers copied out of PluginData; -1 = the game never said.
struct Session {
    bool eventLoaded = false;   // an event (track) is loaded
    int view = -1;              // PluginConstants::ViewState, -1 = no event
    int serverType = -1;        // 0 offline, 1 online race, 2 online practice day
    int eventType = -1;
    int session = -1;
    int sessionState = -1;
    int riders = 0;             // race entries known
    const char* track = "";     // the track's folder id
};

// Copies src into out, keeping [A-Za-z0-9._-] and turning anything else into
// '_' (a space only where allowSpace, collapsed and never leading/trailing).
// Returns the length written.
inline int copySafe(char* out, size_t outSize, const char* src, bool allowSpace = false) {
    if (!out || outSize == 0) return 0;
    size_t n = 0;
    for (const char* p = src ? src : ""; *p && n + 1 < outSize; ++p) {
        const char c = *p;
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (ok) {
            out[n++] = c;
        } else if (c == ' ' && allowSpace) {
            if (n > 0 && out[n - 1] != ' ') out[n++] = ' ';
        } else {
            out[n++] = '_';
        }
    }
    while (n > 0 && out[n - 1] == ' ') --n;
    out[n] = '\0';
    return static_cast<int>(n);
}

inline const char* viewName(int view) {
    switch (view) {
        case 0: return "track";
        case 1: return "spectate";
        case 2: return "replay";
        default: return "unknown";
    }
}

// ,"ctx_event":0 with no event loaded; else the view, track and the raw
// numbers. Numbers go out as numbers (the analytics side keeps them numeric).
inline int formatSession(char* out, size_t outSize, const Session& s) {
    if (!out || outSize == 0) return 0;
    out[0] = '\0';
    int w = 0;
    if (!s.eventLoaded) {
        w = snprintf(out, outSize, ",\"ctx_event\":0");
    } else {
        char track[64];
        copySafe(track, sizeof(track), s.track);
        w = snprintf(out, outSize,
            ",\"ctx_event\":1,\"ctx_view\":\"%s\",\"ctx_track\":\"%s\",\"ctx_server_type\":%d,"
            "\"ctx_event_type\":%d,\"ctx_session\":%d,\"ctx_session_state\":%d,\"ctx_riders\":%d",
            viewName(s.view), track, s.serverType, s.eventType, s.session, s.sessionState, s.riders);
    }
    if (w < 0 || static_cast<size_t>(w) >= outSize) {
        out[0] = '\0';  // all or nothing: a half key would break the marker's JSON
        return 0;
    }
    return w;
}

// ,"addons":"a.dlo b.dlo" from module basenames, in the order given; whole
// names only, up to MAX_VALUE_CHARS. Empty when there are none.
inline int formatAddons(char* out, size_t outSize, const char* const* names, int count) {
    if (!out || outSize == 0) return 0;
    out[0] = '\0';
    char value[MAX_VALUE_CHARS + 1];
    size_t used = 0;
    for (int i = 0; i < count; ++i) {
        char name[64];
        const int len = copySafe(name, sizeof(name), names[i]);
        if (len == 0) continue;
        const size_t need = static_cast<size_t>(len) + (used ? 1 : 0);
        if (used + need > static_cast<size_t>(MAX_VALUE_CHARS)) break;
        if (used) value[used++] = ' ';
        for (int k = 0; k < len; ++k) value[used++] = name[k];
    }
    value[used] = '\0';
    if (used == 0) return 0;
    const int w = snprintf(out, outSize, ",\"addons\":\"%s\"", value);
    if (w < 0 || static_cast<size_t>(w) >= outSize) {
        out[0] = '\0';
        return 0;
    }
    return w;
}

// --- Runtime (crash_context.cpp) ---------------------------------------------

// Game thread: re-render the session fragment when what it describes changed.
void onDataChanged(DataChangeType changeType);

// Game thread: list the other plugins (.dlo) loaded in the game. Called at
// startup and on every event start, when the game has loaded them all.
void refreshAddons();

// Crash filter: copy the current fragments into out (no allocation, no lock).
// Appends ,"ctx_change_s":N - whole seconds since the session last changed -
// when there has been a change.
void copyForCrash(char* out, size_t outSize);

}  // namespace CrashContext

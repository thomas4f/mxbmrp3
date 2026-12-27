// ============================================================================
// tests/unit/test_crash_context.cpp
// Unit tests for core/crash_context.h — the pure formatters that render the
// "what was the game doing" fragments a crash report carries (session context
// + loaded add-ons). The RUNTIME half (crash_context.cpp: EnumProcessModules,
// the double-buffered slots) is Windows-only and pinned by analytics_wiring_test;
// this pins the string plumbing: the no-event short form, the full form, the
// name sanitiser, the add-on join, and the all-or-nothing budget guards.
// Header-only, no Win32. The doctest main() lives in test_plugin_utils.cpp.
// ============================================================================
#include "doctest.h"

#include "core/crash_context.h"

#include <cstring>
#include <string>

using CrashContext::Session;
using CrashContext::copySafe;
using CrashContext::formatSession;
using CrashContext::formatAddons;

namespace {
bool has(const char* s, const char* sub) { return std::strstr(s, sub) != nullptr; }
}

TEST_CASE("copySafe: keeps name chars, maps the rest, collapses/trims spaces") {
    char out[64];

    copySafe(out, sizeof(out), "club_mx-2.0");
    CHECK(std::string(out) == "club_mx-2.0");

    // A quote or backslash would break the embedding JSON: mapped to '_'.
    copySafe(out, sizeof(out), "a\"b\\c");
    CHECK(std::string(out) == "a_b_c");

    // Spaces only where allowed, collapsed, never leading/trailing.
    copySafe(out, sizeof(out), "  a   b  ", /*allowSpace=*/false);
    CHECK(std::string(out) == "__a___b__");
    copySafe(out, sizeof(out), "  a   b  ", /*allowSpace=*/true);
    CHECK(std::string(out) == "a b");

    // Never writes past the buffer.
    char tiny[4];
    copySafe(tiny, sizeof(tiny), "abcdefgh");
    CHECK(std::strlen(tiny) == 3);
}

TEST_CASE("formatSession: no event is the short form") {
    char out[CrashContext::SESSION_FRAG_SIZE];
    Session s;              // eventLoaded defaults false
    formatSession(out, sizeof(out), s);
    CHECK(std::string(out) == ",\"ctx_event\":0");
    CHECK_FALSE(has(out, "ctx_view"));
}

TEST_CASE("formatSession: an event carries the view, track and raw numbers") {
    char out[CrashContext::SESSION_FRAG_SIZE];
    Session s;
    s.eventLoaded = true;
    s.view = 1;             // spectate
    s.serverType = 1;
    s.eventType = 0;
    s.session = 3;
    s.sessionState = 2;
    s.riders = 22;
    s.track = "club";
    formatSession(out, sizeof(out), s);

    CHECK(has(out, "\"ctx_event\":1"));
    CHECK(has(out, "\"ctx_view\":\"spectate\""));
    CHECK(has(out, "\"ctx_track\":\"club\""));
    CHECK(has(out, "\"ctx_server_type\":1"));
    CHECK(has(out, "\"ctx_riders\":22"));
    // A -1 "the game never said" value passes through as a number, not dropped.
    s.serverType = -1;
    formatSession(out, sizeof(out), s);
    CHECK(has(out, "\"ctx_server_type\":-1"));
}

TEST_CASE("formatSession: an unknown view label, never a raw number") {
    char out[CrashContext::SESSION_FRAG_SIZE];
    Session s;
    s.eventLoaded = true;
    s.view = 7;             // out of range
    s.track = "x";
    formatSession(out, sizeof(out), s);
    CHECK(has(out, "\"ctx_view\":\"unknown\""));
}

TEST_CASE("formatSession: all-or-nothing when it would not fit") {
    // A buffer too small for the whole fragment must leave "" (empty), never a
    // half key that would break the marker's JSON. A runtime size keeps the
    // compiler's format-truncation analysis out of the behavioural check.
    std::string small(16, '\xff');
    Session s;
    s.eventLoaded = true;
    s.view = 0;
    s.track = "club";
    const int w = formatSession(&small[0], small.size(), s);
    CHECK(w == 0);
    CHECK(small[0] == '\0');
}

TEST_CASE("formatAddons: the loaded .dlo names, space-joined") {
    char out[CrashContext::ADDONS_FRAG_SIZE];
    const char* names[] = {"mxb_damage.dlo", "overhaul64.dlo"};
    formatAddons(out, sizeof(out), names, 2);
    CHECK(std::string(out) == ",\"addons\":\"mxb_damage.dlo overhaul64.dlo\"");

    // None loaded: empty, no key.
    CHECK(formatAddons(out, sizeof(out), names, 0) == 0);
    CHECK(out[0] == '\0');
}

TEST_CASE("formatAddons: whole names only up to the value cap") {
    char out[CrashContext::ADDONS_FRAG_SIZE];
    // Five 40-char names: 40 + 1 + 40 + 1 + 40 = 122 fit, the fourth (=163)
    // fits too, the fifth (=204 > 176) is dropped WHOLE, never cut mid-name.
    const std::string n0(40, 'a'), n1(40, 'b'), n2(40, 'c'), n3(40, 'd'), n4(40, 'e');
    const char* names[] = {n0.c_str(), n1.c_str(), n2.c_str(), n3.c_str(), n4.c_str()};
    formatAddons(out, sizeof(out), names, 5);
    CHECK(has(out, n3.c_str()));            // the fourth made it whole
    CHECK_FALSE(has(out, n4.c_str()));      // the fifth was dropped whole
    // ...and nothing partial: the value ends on a complete name, not mid-'e'.
    CHECK_FALSE(has(out, "e\""));
}

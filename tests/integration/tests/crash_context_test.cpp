// ============================================================================
// tests/integration/tests/crash_context_test.cpp
// The RUNTIME half of CrashContext (2.35.0): the game-thread side the pure
// formatter unit test (tests/unit/test_crash_context.cpp) cannot reach -
// CrashContext::onDataChanged firing off PluginData's change notification,
// the fingerprint compare that decides when to re-render, the "seconds since
// the session changed" clock, and refreshAddons scanning the loaded modules.
// Driven through the real callbacks under Wine; the fragment is read back with
// the MXBMRP3_Test_CrashContextSnapshot hook (what the SEH filter would copy).
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <string>

#include <windows.h>

static bool has(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

// Pull the ctx_change_s integer out of the fragment, or -1 if absent.
static long long changeSecs(const std::string& frag) {
    const std::string key = "\"ctx_change_s\":";
    const size_t at = frag.find(key);
    if (at == std::string::npos) return -1;
    return std::stoll(frag.substr(at + key.size()));
}

TEST_CASE("crash context: reflects the live session, and a rider join is not a session change") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());

    // Nothing has changed yet, so the filter would copy an empty fragment (the
    // short "ctx_event":0 form is rendered once a change fires, and is pinned at
    // the formatter level in the unit test).
    std::string frag = host.crashContextSnapshot();
    CHECK_FALSE(has(frag, "ctx_view"));
    CHECK_FALSE(has(frag, "ctx_change_s"));   // no change has happened

    // An event loads: onDataChanged fires off the EventInit notification and the
    // fragment fills in. The first event counts as a change, so the clock starts.
    host.eventInit("Club MX", "Local Player", 1600.0f, /*type=*/1,
                   "Test 450", "MX1", /*trackId=*/"club", /*serverType=*/1);
    frag = host.crashContextSnapshot();
    CHECK(has(frag, "\"ctx_event\":1"));
    CHECK(has(frag, "\"ctx_track\":\"club\""));
    CHECK(has(frag, "\"ctx_server_type\":1"));
    CHECK(has(frag, "\"ctx_riders\":0"));
    CHECK(changeSecs(frag) >= 0);             // the clock is running

    // A session change re-renders and restarts the clock.
    host.session(/*session=*/1, /*numLaps=*/0);
    frag = host.crashContextSnapshot();
    CHECK(has(frag, "\"ctx_session\":1"));

    // A rider joining bumps ctx_riders but is NOT a session change: the fragment
    // updates, yet the change clock keeps counting from the session change.
    Sleep(1100);  // let the change clock advance past a whole second
    const long long before = changeSecs(host.crashContextSnapshot());
    host.addEntry(7, "Someone");
    frag = host.crashContextSnapshot();
    CHECK(has(frag, "\"ctx_riders\":1"));
    const long long after = changeSecs(frag);
    CHECK(after >= before);                   // the rider add did not reset it
}

TEST_CASE("crash context: the add-on list excludes the plugin itself and stays safe") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());

    host.crashContextRefreshAddons();
    const std::string frag = host.crashContextSnapshot();
    // The harness loads the plugin DLL itself (mxbmrp3_test.dlo), which is the
    // module CrashContext excludes as "self", so it must never list itself.
    CHECK_FALSE(has(frag, "mxbmrp3_test.dlo"));
    // Whatever the scan found, the value holds only safe characters - no quote
    // or backslash could have slipped into the JSON.
    const size_t at = frag.find("\"addons\":\"");
    if (at != std::string::npos) {
        const size_t start = at + std::string("\"addons\":\"").size();
        const size_t end = frag.find('"', start);
        REQUIRE(end != std::string::npos);
        const std::string value = frag.substr(start, end - start);
        for (char c : value) {
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '.' || c == '_' ||
                            c == '-' || c == ' ';
            CHECK(ok);
        }
    }
}

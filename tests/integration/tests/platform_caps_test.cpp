// ============================================================================
// tests/integration/tests/platform_caps_test.cpp
// A FEATURE THIS MACHINE CANNOT RUN GREYS ITS SETTINGS ROWS (core/platform_caps.h).
//
// Each row below needs one facility from Windows: an internet session, a socket
// to listen on, a monitor, an OpenGL game, a sound device, the process's
// memory figures, or a thread to read controllers on. Where the facility is
// missing -- the browser build has none of them -- the row draws disabled with N/A, the shape the Steam row has always
// had without Steam, so the player sees the feature exists and cannot click it.
//
// How it is read: a row that can be clicked emits its row-wide tooltip region
// AND its control's region, both carrying the row's tooltip id; a disabled row
// keeps only the tooltip one (SettingsLayoutContext::addToggleControl and
// friends). So with the facility forced off, the id must appear at most once in
// the active tab's region signature; forced on, the rows that are live by
// default must appear at least twice. Forcing goes through
// MXBMRP3_Test_SetPlatformCap, since a Wine prefix has every facility but sound
// and the point is each row's reaction, not Wine's.
//
// What this cannot reach: the probes' own Windows calls against a machine that
// lacks the facility. Those are one call each (platform_caps.cpp), and the
// browser build is where they come back false; its smoke test opens the menu.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <string>

namespace {

using Cap = PluginHost::PlatformCap;

struct Row {
    const char* tab;        // the sidebar's name for it
    const char* tooltipId;  // the row's id
    Cap cap;                // what it needs
    bool liveByDefault;     // clickable on a new install once the cap is there
};

// liveByDefault false: the row also waits on something else (Volume and Speed
// on Spoken audio).
//
// Check Now is NOT a row: a disabled action button registers no region at all,
// so "off" cannot be told from "not on this tab", and under Wine the checker
// is on its cooldown anyway (no network in the test build). It is gated on the
// same `online` as Channel and Check for updates beside it.
const Row kRows[] = {
    { "General",     "general.direct_gl",       Cap::OpenGl,        true },
    { "General",     "general.web_server",      Cap::LocalServer,   true },
    { "General",     "general.web_port",        Cap::LocalServer,   true },
    { "Appearance",  "appearance.display_target", Cap::Windows,     true },
    { "Updates",     "updates.channel",         Cap::Internet,      true },
    { "Updates",     "updates.check_enabled",   Cap::Internet,      true },
    { "Records",     "records.autofetch",       Cap::Internet,      true },
    { "Records",     "records.provider",        Cap::Internet,      true },
    { "Stream Chat", "twitch.channel",          Cap::Internet,      true },
    { "Stream Chat", "twitch.status",           Cap::Internet,      true },
    { "Stream Chat", "youtube.channel",         Cap::Internet,      true },
    { "Stream Chat", "youtube.status",          Cap::Internet,      true },
    { "Spotter",     "spotter.enabled",         Cap::Sound,         true },
    { "Spotter",     "spotter.volume",          Cap::Sound,         false },
    { "Spotter",     "spotter.speed",           Cap::Sound,         false },
    { "Spotter",     "spotter.tts_voice",       Cap::Sound,         false },
    { "Performance", "performance.memory",      Cap::ProcessMemory, true },
    { "General",     "general.controller",      Cap::Controllers,   true },
    { "Rumble",      "rumble.enabled",          Cap::Controllers,   true },
    { "Rumble",      "rumble.stack",            Cap::Controllers,   true },
    { "Rumble",      "rumble.crashed",          Cap::Controllers,   true },
    { "Rumble",      "rumble.effect_profile",   Cap::Controllers,   true },
};

int countId(const std::string& sig, const char* id) {
    const std::string needle = std::string(":") + id + ";";
    int n = 0;
    for (size_t at = sig.find(needle); at != std::string::npos; at = sig.find(needle, at + 1)) ++n;
    return n;
}

bool shows(PluginHost& host, const std::string& text) {
    for (const auto& r : host.hudStringRows("performance_hud"))
        if (r.text == text) return true;
    return false;
}

std::string tabSignature(PluginHost& host, const char* tab) {
    host.setActiveTab(tab);
    host.draw();
    return host.regionSignature();
}

}  // namespace

TEST_CASE("platform caps: a row whose facility is missing greys, and comes back with it") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasPlatformCapHook());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\platform_caps\\") >= 0);
    host.showSettings(true);

    for (const Row& row : kRows) {
        CAPTURE(row.tab);
        CAPTURE(row.tooltipId);

        host.setPlatformCap(row.cap, 0);
        const std::string off = tabSignature(host, row.tab);
        REQUIRE_MESSAGE(off.find(row.tooltipId) != std::string::npos,
                        "the row is not on its tab: the table above is stale");
        CHECK(countId(off, row.tooltipId) <= 1);

        host.setPlatformCap(row.cap, 1);
        const std::string on = tabSignature(host, row.tab);
        if (row.liveByDefault) CHECK(countId(on, row.tooltipId) >= 2);

        host.setPlatformCap(row.cap, -1);
    }
    host.shutdown();
}

TEST_CASE("platform caps: without memory figures the Performance HUD leaves its Memory section out") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasPlatformCapHook());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\platform_caps_perf\\") >= 0);
    REQUIRE(host.setHudVisible("performance_hud", true));

    // The HUD rebuilds every frame it is shown (its graphs move), so one draw
    // after each change is the HUD as the player would see it.
    host.setPlatformCap(Cap::ProcessMemory, 1);
    host.draw();
    CHECK(shows(host, "Plugin RAM"));

    host.setPlatformCap(Cap::ProcessMemory, 0);
    host.draw();
    CHECK_FALSE(shows(host, "Plugin RAM"));
    CHECK(shows(host, "Plugin Time"));   // the rest of the HUD is still there

    host.setPlatformCap(Cap::ProcessMemory, -1);
    host.shutdown();
}

TEST_CASE("platform caps: a controller thread Windows refuses leaves controllers off, not a failed Startup") {
    // The browser build's case: there, no thread can start, and the reader's
    // thread used to throw out of Startup - which rolls the plugin back and,
    // in the game, unloads it. Now the reader switches controllers off itself,
    // and that alone greys the controller rows (no forced answer here).
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasPlatformCapHook());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\platform_caps_pads\\") >= 0);
    host.showSettings(true);

    REQUIRE(host.refuseControllerThread(1) == 0);   // no throw reached here, and no controllers
    CHECK(countId(tabSignature(host, "Rumble"), "rumble.enabled") <= 1);
    CHECK(countId(tabSignature(host, "General"), "general.controller") <= 1);

    REQUIRE(host.refuseControllerThread(0) == 1);   // given the thread, they come back
    CHECK(countId(tabSignature(host, "Rumble"), "rumble.enabled") >= 2);
    host.shutdown();
}

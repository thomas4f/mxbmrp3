// ============================================================================
// tests/integration/tests/thread_refusal_test.cpp
// A THREAD THE SYSTEM REFUSES TURNS ITS OWN FEATURE OFF, NEVER THE PLUGIN
// (core/thread_start.h).
//
// std::thread's constructor throws when the system will not make a thread:
// on Windows out of resources, in the browser build always. From a game
// callback that left the callback half done. Startup's update check was the
// costly one: the throw left Startup after settings and before the rest, so
// the plugin came up without its startup messages, stats or HUD state. Each
// case here refuses every thread (MXBMRP3_Test_RefuseThreads "*") and checks
// that the plugin is whole and the feature reads off, not stuck.
//
// The refusal is thrown inside ThreadStart::start's own try, where
// std::thread's would be, so deleting that catch fails these cases (an
// escaped throw fails Startup, or reaches the hook and the test).
//
// Not reached headlessly: Discord, Steam, media sessions and chat, whose
// features need a running service under Wine; they go through the same
// start(). The spotter's is: a refused worker leaves it quiet, and a host
// with no threads at all (the browser build) runs the worker's loop itself.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <cstdio>
#include <windows.h>

namespace {

const char* const kSaveWin = "Z:\\tmp\\mxbmrp3-tests\\thread_refusal\\";
enum { MSG_WELCOME = 3 };
enum { UPDATE_CHECKING = 1, UPDATE_CHECK_FAILED = 4 };
enum { FETCH_ERROR = 3 };

// A fresh install each time: the welcome is owed only to one.
void freshSaveDir() {
    std::remove("Z:\\tmp\\mxbmrp3-tests\\thread_refusal\\mxbmrp3\\mxbmrp3_settings.ini");
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests\\thread_refusal", nullptr);
}

}  // namespace

TEST_CASE("thread refusal: Startup with no threads at all completes, its update check failed") {
    freshSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.refuseThreads("*"));
    host.keepStartupMessages();
    REQUIRE(host.startup(kSaveWin) >= 0);
    host.draw();

    // Settings load ran to its end: the welcome is decided after the update
    // check starts, and a throw there lost it.
    CHECK(host.startupMessage() == MSG_WELCOME);
    // Failed, as with no network - not CHECKING for the rest of the session.
    CHECK(host.updateStatus() == UPDATE_CHECK_FAILED);
    host.refuseThreads(nullptr);
    host.shutdown();
}

TEST_CASE("thread refusal: features started later turn off by themselves") {
    freshSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(kSaveWin) >= 0);
    REQUIRE(host.refuseThreads("*"));

    // Game-thread isolation: stays inline, and does not ask again every frame.
    host.setPluginThreadFlag(true);
    host.draw();
    host.draw();
    CHECK_FALSE(host.pluginThreadEnabled());

    // A records fetch fails through its own callback rather than hanging in FETCHING.
    host.recordsStartFetch();
    CHECK(host.recordsFetchState() == FETCH_ERROR);

    // The companion window closes itself; the game frame keeps drawing.
    host.companionWindow(true);
    host.draw();
    host.companionWindow(false);

    host.refuseThreads(nullptr);
    host.shutdown();
}

TEST_CASE("thread refusal: the spotter goes quiet, or its host runs the worker's loop") {
    freshSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.refuseThreads("*"));
    REQUIRE(host.startup(kSaveWin) >= 0);
    host.spotterEnable(true);
    // A recorded clip, so the cue plays through PlaySound and never waits on
    // a SAPI engine (the pump runs on this thread). The file is missing, so
    // it plays nothing; what is checked is that the cue was taken.
    host.spotterInstallPack(
        "[Cues]\nvoice_preview = Spotter ready.\n"
        "voice_preview_wav = voice_preview.wav\n");

    // Refused: the cue is decided and logged, then goes unsaid; nothing waits.
    host.spotterPreview(false);
    CHECK(host.spotterLastAudio() == "voice_preview|wav:voice_preview.wav");
    CHECK_FALSE(host.spotterPumpWorker());

    // Driven: no thread is asked for, the cue waits in the queue, and the
    // host's pump plays it once and only once.
    REQUIRE(host.spotterDriveWorker());
    host.spotterPreview(false);
    CHECK(host.spotterPumpWorker());
    CHECK_FALSE(host.spotterPumpWorker());

    host.refuseThreads(nullptr);
    host.shutdown();
}

// ============================================================================
// tests/integration/tests/settings_heavy_steps_test.cpp
// HEAVY WORK IN THE SETTINGS MENU HAPPENS ONCE, NOT PER REPEAT OR PER REBUILD.
//
// 1. Holding an arrow repeats only where a step is cheap. A press on a settings arrow that repeats fires at once and again while held;
// every other press fires on release (and can slide off to abort). 1.32 moved
// controls that used to be release-fired buttons onto the shared cycle
// control, whose arrows all repeated: holding "HUD display" opened and closed
// the companion window (a thread start and join on the game thread) every
// repeat, and holding Voice pack or TTS voice played a preview every repeat
// (1.32 review). Those steps carry CycleControl::repeat = false.
//
//    Pinned: the heavy rows the test install draws (HUD display, Voice pack,
//    Update channel) fire once; an ordinary tab's cycles still repeat.
//    Update channel is drawn WITHOUT developer mode: any player can opt into
//    pre-releases, while Debug mode (test) stays a developer row (1.34.1).
// 2. The Spotter tab reads its pack folders and SAPI voices (a directory scan
//    and a COM enumeration) once per menu opening. 1.32 moved both from its
//    click handlers into the tab's render, which runs twice per rebuild, and
//    the panel rebuilds on every hover change (1.32 review). Under Wine the
//    voice list is empty, so this counts the reads rather than timing them.
//
//    Pinned too: opening the menu on ANOTHER tab reads nothing. Every opening
//    lays out every tab to measure the tallest, Spotter included, and the
//    lists were read in that pass, so SAPI's cold first enumeration (it loads
//    the speech runtime) hitched the first menu opening of a session for
//    players who never open this tab (1.32, before release).
// 3. The SAPI voices are read once per SESSION, only with spoken audio ON,
//    and never on the game thread: the enumeration is a COM round trip worth
//    tens of ms on Windows, so it hitched a frame wherever the game thread
//    paid it (each menu opening in 1.32 before release, then plugin load, then
//    the click that switched the spotter on). The spotter's worker reads them;
//    the TTS voice row waits, disabled, until they are in. A voice installed
//    mid-session shows after a game restart.
//
//    With spoken audio OFF (the default) they are not read at all, not at
//    plugin load and not by opening the tab. Through 1.36.2 the list was read
//    at every plugin load. On a Windows profile where nothing had used speech
//    yet, SAPI answered that read by WRITING its default voice to the player's
//    registry (HKCU ...\Speech\Voices\DefaultTokenId and the Speech_OneCore
//    twin), which no uninstall takes back: a change to Windows for a feature
//    the player never switched on (seen in a Process Monitor trace of a
//    default-settings ride). Wine has no voices and writes nothing, so what is
//    pinned here is the read itself.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <cstdio>

TEST_CASE("settings: heavy cycle steps fire once; ordinary cycles still repeat") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_heavy_steps\\");
    auto Once = host.sym<int (*)()>("MXBMRP3_Test_SettingsOnceCycleCount");
    REQUIRE_MESSAGE(Once, "MXBMRP3_Test_SettingsOnceCycleCount not exported (test build?)");

    host.showSettings(true);
    auto onceOn = [&](const char* tab) {
        host.setActiveTab(tab);
        host.draw();
        const int n = Once();
        std::printf("%s: %d once, %d cycles\n", tab, n, host.cycleCount(true));
        return n;
    };
    // The test install has no themes, packs or SAPI voices, so the rows with
    // nothing to pick are greyed and draw no arrows: what is left here is HUD
    // display on Appearance and Voice pack on Spotter (the shipped default).
    CHECK(onceOn("Appearance") >= 1);
    CHECK(onceOn("Spotter") >= 1);
    CHECK(onceOn("Updates") >= 1);   // each step starts an update check
    float x = 0.0f, y = 0.0f;
    CHECK(host.settingsRegionCenter("updates.channel", &x, &y));
    CHECK_FALSE(host.settingsRegionCenter("updates.debug_mode", &x, &y));
    host.setDeveloperMode(true);     // Debug mode (test) is a developer row
    host.draw();
    CHECK(host.settingsRegionCenter("updates.debug_mode", &x, &y));
    host.setDeveloperMode(false);
    host.setActiveTab("Standings");
    host.draw();
    REQUIRE(host.cycleCount(true) > 0);
    CHECK(Once() == 0);
    host.showSettings(false);
    host.shutdown();
}

TEST_CASE("settings: the Spotter tab reads its packs and voices once per opening") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_heavy_steps\\");
    auto Reads = host.sym<int (*)()>("MXBMRP3_Test_SpotterListReads");
    REQUIRE_MESSAGE(Reads, "MXBMRP3_Test_SpotterListReads not exported (test build?)");

    host.showSettings(true);
    host.setActiveTab("Appearance");
    host.draw();
    CHECK_MESSAGE(Reads() == 0, "opening the menu read the Spotter lists without showing the tab");
    host.setActiveTab("Spotter");
    host.draw();
    const int first = Reads();
    CHECK(first >= 1);
    // Rebuilds with the menu open: tab switches, back and forth.
    for (int i = 0; i < 5; ++i) {
        host.setActiveTab("Appearance");
        host.draw();
        host.setActiveTab("Spotter");
        host.draw();
    }
    CHECK(Reads() == first);
    // A new opening reads them again (a pack installed meanwhile shows).
    host.showSettings(false);
    host.draw();
    host.showSettings(true);
    host.setActiveTab("Spotter");
    host.draw();
    CHECK(Reads() == first + 1);
    host.showSettings(false);
    host.shutdown();
}

namespace {
// The worker answers within milliseconds under Wine (there are no voices);
// the bound only stops a broken hand-off from hanging the suite.
bool waitForVoiceReads(int (*Voices)(), int want) {
    for (int i = 0; i < 400 && Voices() < want; ++i) Sleep(5);
    return Voices() == want;
}
}  // namespace

TEST_CASE("settings: the SAPI voices are not read until spoken audio is on, then once, off the game thread") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_heavy_steps\\");
    auto Voices = host.sym<int (*)()>("MXBMRP3_Test_TtsVoiceReads");
    REQUIRE_MESSAGE(Voices, "MXBMRP3_Test_TtsVoiceReads not exported (test build?)");
    auto Pending = host.sym<int (*)()>("MXBMRP3_Test_TtsVoiceListPending");
    REQUIRE_MESSAGE(Pending, "MXBMRP3_Test_TtsVoiceListPending not exported (test build?)");
    auto openSpotterTab = [&host]() {
        for (int i = 0; i < 3; ++i) {
            host.showSettings(true);
            host.setActiveTab("Spotter");
            host.draw();
            host.showSettings(false);
            host.draw();
        }
    };
    // Spoken audio is off by default: nothing at load, nothing from the tab.
    CHECK(Voices() == 0);
    CHECK(Pending() == 0);
    openSpotterTab();
    CHECK(Voices() == 0);
    CHECK(Pending() == 0);
    // Switching it on ASKS, and returns: the list is the worker's to read.
    host.spotterEnable(true);
    CHECK(Pending() == 1);
    REQUIRE(waitForVoiceReads(Voices, 1));
    // The game thread takes it on its next look (the menu's update, here).
    host.showSettings(true);
    host.setActiveTab("Spotter");
    host.draw();
    CHECK(Pending() == 0);
    host.showSettings(false);
    // Once per session: the tab and a second switch read nothing more.
    openSpotterTab();
    host.spotterEnable(false);
    host.spotterEnable(true);
    openSpotterTab();
    CHECK(Pending() == 0);
    Sleep(50);
    CHECK(Voices() == 1);
    // Off again before the save at shutdown: this folder is shared with the
    // cases above, and a rerun must start from the default.
    host.spotterEnable(false);
    host.shutdown();
}

TEST_CASE("settings: with spoken audio saved on, the SAPI voices are asked for at plugin load") {
    const char* dir = "Z:\\tmp\\mxbmrp3-tests\\settings_heavy_steps_voice_on\\";
    // Its own folder, made here (the plugin makes only its own subfolder), so
    // the `enabled=1` this case saves reaches no other case.
    CreateDirectoryA(dir, nullptr);
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(dir);
        host.spotterEnable(true);
        REQUIRE(host.save());
        host.shutdown();
    }
    // The second launch finds `enabled=1`: asked for while the settings load,
    // so the list is in long before the player reaches the track.
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    auto Voices = host.sym<int (*)()>("MXBMRP3_Test_TtsVoiceReads");
    REQUIRE_MESSAGE(Voices, "MXBMRP3_Test_TtsVoiceReads not exported (test build?)");
    // Counted from before Startup: the counter may outlive the first host.
    const int base = Voices() + 1;
    host.startup(dir);
    REQUIRE(waitForVoiceReads(Voices, base));
    host.showSettings(true);
    host.setActiveTab("Spotter");
    host.draw();
    host.showSettings(false);
    Sleep(50);
    CHECK(Voices() == base);
    host.spotterEnable(false);
    host.save();
    host.shutdown();
}

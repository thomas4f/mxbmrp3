// ============================================================================
// core/test_hooks_settings_tabs.cpp
// The MXBMRP3_Test_* exports for the settings panel's tabs: selecting one by
// name, enumerating them, mapping a name to its id, and how far the last-built
// tab overran the panel height (settings_fit_test, the persisted-tab restore
// test, message click targets).
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "hud_manager.h"
#include "../hud/settings_hud.h"
#include "platform_caps.h"
#include "xinput_reader.h"
#include "thread_start.h"
#include <cstring>

extern "C" {

// Active settings tab (by display name) - drives the persisted-tab restore test. Set
// selects a tab (no-op if the name is unknown / unavailable on this build); Get copies the
// current tab's name out. Read/written through the same accessors save/load use.
__declspec(dllexport) void MXBMRP3_Test_SetActiveTab(const char* name) {
    HudManager::getInstance().getSettingsHud().setActiveTabByName(name ? name : "");
}

// How far the LAST-BUILT settings tab overran the space reserved for it, in
// thousandths of a row; negative is slack. Drive a Draw first.
//
// The panel measures its TALLEST tab and draws every tab at that height, so this
// should never be positive. A gate reads it anyway (settings_fit_test): the one way
// a measured height can be wrong is a renderer that lays out differently between the
// measure pass and the real one, and nothing else would notice.
__declspec(dllexport) int MXBMRP3_Test_SettingsOverflowRows() {
    const float rows = HudManager::getInstance().getSettingsHud().testOverflowRows();
    return static_cast<int>(rows * 1000.0f + (rows < 0.0f ? -0.5f : 0.5f));
}

// A tab's id (SettingsHud::TAB_*) by its English name, -1 if none: what a
// message's click target carries, without the test pinning the enum's numbers.
__declspec(dllexport) int MXBMRP3_Test_SettingsTabIndex(const char* name) {
    return name ? HudManager::getInstance().getSettingsHud().testTabIndexForName(name) : -1;
}

// The i-th SELECTABLE tab's display name, in tab-list order. Returns 0 past the end,
// which is how a caller enumerates. The panel's height is the tab's own, so
// "does the settings menu fit the screen" has to be asked of every tab, and a list
// of names in the test would be a list a new tab is not added to.
// Every selectable tab INCLUDING the ones hidden from the sidebar list. See
// SettingsHud::testAnyTabNameAt for why this is not the same enumeration.
__declspec(dllexport) int MXBMRP3_Test_SettingsAnyTabName(int i, char* out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = '\0';
    const char* name = HudManager::getInstance().getSettingsHud().testAnyTabNameAt(i);
    if (!name) return 0;
    strncpy_s(out, static_cast<size_t>(cap), name, _TRUNCATE);
    return 1;
}

__declspec(dllexport) int MXBMRP3_Test_SettingsTabName(int i, char* out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = '\0';
    const char* name = HudManager::getInstance().getSettingsHud().testTabNameAt(i);
    if (!name) return 0;
    strncpy_s(out, static_cast<size_t>(cap), name, _TRUNCATE);
    return 1;
}

// What this machine can do (core/platform_caps.h), as the rows that grey read
// it: cap is PlatformCaps::Cap as an int; state 0/1 forces the answer, -1 asks
// Windows again.
__declspec(dllexport) void MXBMRP3_Test_SetPlatformCap(int cap, int state) {
    if (cap < 0 || cap >= static_cast<int>(PlatformCaps::Cap::COUNT)) return;
    PlatformCaps::testOverride(static_cast<PlatformCaps::Cap>(cap), state);
    // A real answer changes only between launches (or, for the re-asked caps,
    // with the next rebuild that asks); a forced one changes now, so every HUD
    // that reads it must rebuild before the next draw - else a test that stays
    // on one tab sees the layout drawn under the previous answer.
    HudManager::getInstance().markAllHudsDirty();
}

// Restart the controller reader as if Windows did (refuse=0) or did not
// (refuse=1) give it its thread - the browser build's case. Returns whether
// controllers run afterwards. Pins that a refused thread is not a throw (which
// would fail Startup) and that it greys the controller rows by itself.
__declspec(dllexport) int MXBMRP3_Test_RefuseControllerThread(int refuse) {
    XInputReader& r = XInputReader::getInstance();
    r.stopIoThread();
    ThreadStart::testRefuse(refuse ? "XInputReader" : nullptr);
    r.startIoThread();
    ThreadStart::testRefuse(nullptr);
    HudManager::getInstance().markAllHudsDirty();
    return r.ioRunning() ? 1 : 0;
}

// Refuse the threads of `who` (ThreadStart's name, "*" = every thread, nullptr
// = none) from now on, as a system out of threads would - the browser build's
// case for all of them. Set before startup, it covers Startup's own.
__declspec(dllexport) void MXBMRP3_Test_RefuseThreads(const char* who) {
    ThreadStart::testRefuse(who);
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD

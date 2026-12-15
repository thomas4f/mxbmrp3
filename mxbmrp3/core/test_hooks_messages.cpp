// ============================================================================
// core/test_hooks_messages.cpp
// The MXBMRP3_Test_* exports for SystemMessages (core/system_messages.h): the
// toast ledger and the card showing one, a hotkey fired without a keyboard,
// window focus and the keyboard stood in for (InputManager's key reads),
// the startup-message bookkeeping, and the Dash showing and timing one.
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "hotkey_config.h"
#include "hotkey_manager.h"
#include "hud_manager.h"
#include "input_manager.h"
#include "plugin_utils.h"
#include "system_messages.h"
#include "update_checker.h"
#include "../hud/achievement_widget.h"
#include "../hud/settings_hud.h"
#include "../hud/dash_hud.h"

#include <cstdio>
#include <cstring>

extern "C" {

// Fire a hotkey on the next draw, by its INI config name ("standings",
// "all_elements", "all_widgets"). 0 = no such action.
__declspec(dllexport) int MXBMRP3_Test_HotkeyInject(const char* name) {
    if (!name) return 0;
    for (int i = 0; i < static_cast<int>(HotkeyAction::COUNT); ++i) {
        const HotkeyAction a = static_cast<HotkeyAction>(i);
        if (std::strcmp(getActionConfigName(a), name) == 0) {
            HotkeyManager::getInstance().testInject(a);
            return 1;
        }
    }
    return 0;
}

// Window focus for the next draws: 0 none of the game's windows focused,
// 1 focused, 2 another program focused with the cursor over the companion,
// -1 the real foreground check.
__declspec(dllexport) void MXBMRP3_Test_ForceFocus(int focused) {
    InputManager::getInstance().testForceFocus(focused);
}
// Key reads since the last reset (InputManager::isKeyDown); reset != 0 zeroes it.
__declspec(dllexport) int MXBMRP3_Test_KeyReads(int reset) {
    return InputManager::getInstance().testKeyReads(reset != 0);
}
// A stand-in keyboard: on != 0 answers key reads from the held set (all up),
// 0 restores Windows. Hold or release one key (a VK code) in it.
__declspec(dllexport) void MXBMRP3_Test_InjectKeys(int on) {
    InputManager::getInstance().testInjectKeys(on != 0);
}
__declspec(dllexport) void MXBMRP3_Test_HoldKey(int vk, int down) {
    InputManager::getInstance().testHoldKey(vk, down != 0);
}
// The VK the layout gives the key under Esc (UK 0xDF VK_OEM_8, French 0xDE
// VK_OEM_7); 0 = ask the real layout.
__declspec(dllexport) void MXBMRP3_Test_KeyUnderEscVk(int vk) {
    InputManager::getInstance().testKeyUnderEscVk(vk);
}

// The settings menu's keyboard binding: a VK code (0 = none) plus ModifierFlags
// bits. Redraws every HUD so a welcome that names the key reads the new one.
__declspec(dllexport) void MXBMRP3_Test_SetSettingsKey(int vk, int mods) {
    HotkeyManager& hk = HotkeyManager::getInstance();
    if (vk == 0) hk.clearKeyboardBinding(HotkeyAction::TOGGLE_SETTINGS);
    else hk.setKeyboardBinding(HotkeyAction::TOGGLE_SETTINGS,
                               KeyBinding(static_cast<uint8_t>(vk), static_cast<ModifierFlags>(mods)));
    HudManager::getInstance().markAllHudsDirty();
}

// Every toast posted this run (shown or not), and the last one as
// "title|detail|icon|tab|severity" (severity 0 info, 1 warning).
__declspec(dllexport) unsigned int MXBMRP3_Test_MessagesPosted() {
    return SystemMessages::getInstance().posted();
}
__declspec(dllexport) void MXBMRP3_Test_MessageLast(char* out, int cap) {
    if (!out || cap <= 0) return;
    const SystemMessages::Toast& t = SystemMessages::getInstance().lastPosted();
    std::snprintf(out, static_cast<size_t>(cap), "%s|%s|%s|%d|%d", t.title, t.detail, t.icon,
                  t.tab, t.severity == SystemMessages::Severity::Warning ? 1 : 0);
}
// PluginUtils::formatSessionClock as the web JSON (shown 0) or a HUD (shown 1),
// the decks compact (+2)
// asks for it, so the HUD side of the overtime labels is checked under a pack.
__declspec(dllexport) void MXBMRP3_Test_FormatSessionClock(int lapsToGo, int ms, int lapsAfterClock, int shown,
                                                           char* out, int cap) {
    if (!out || cap <= 0) return;
    PluginUtils::formatSessionClock(lapsToGo, ms, lapsAfterClock, out, static_cast<size_t>(cap), (shown & 1) != 0, (shown & 2) != 0);
}
// PluginUtils::formatSessionFormatWords as the Event Log (shown 0) or a HUD's
// Session line and Timing Format row (shown 1) ask for it.
__declspec(dllexport) void MXBMRP3_Test_FormatSessionFormatWords(int lengthMs, int numLaps, int shown,
                                                                 char* out, int cap) {
    if (!out || cap <= 0) return;
    PluginUtils::formatSessionFormatWords(lengthMs, numLaps, out, static_cast<size_t>(cap), shown != 0);
}
// 1 while the card shows a system toast (after a draw()); its title into `out`.
__declspec(dllexport) int MXBMRP3_Test_MessageShowing(char* out, int cap) {
    if (out && cap > 0) out[0] = '\0';
    const AchievementWidget* w = HudManager::getInstance().getAchievementWidget();
    if (!w || !w->isShowingSystem()) return 0;
    if (out && cap > 0) std::snprintf(out, static_cast<size_t>(cap), "%s", w->testSystemToast().title);
    return 1;
}

// The startup-message decision, re-run with chosen inputs (the real one ran at
// startup against the test's save dir). Resets the queue and stored state first.
__declspec(dllexport) void MXBMRP3_Test_MessagesStartup(int freshInstall, const char* line,
                                                        const char* storedLine) {
    SystemMessages& m = SystemMessages::getInstance();
    m.testReset();
    if (storedLine) m.setStoredLine(storedLine);
    if (!freshInstall) m.setWelcomeState(1);
    m.onStartup(freshInstall != 0, line);
}

// Answer every startup message still owed, as a returning player would have:
// the harness does this after each startup (PluginHost::startup).
__declspec(dllexport) void MXBMRP3_Test_MessagesSettle() {
    SystemMessages::getInstance().onSettingsOpened();
}

// The startup message owed (SystemMessages::Startup: 0 none, 1 update,
// 2 updated, 3 welcome), and the one the Dash's card drew last into *onCard.
__declspec(dllexport) int MXBMRP3_Test_StartupMessage(int* onCard) {
    if (onCard) *onCard = static_cast<int>(HudManager::getInstance().getDashHud().testShownMessage());
    return static_cast<int>(SystemMessages::getInstance().pendingStartup());
}
// A HUD the frame holds back (HudManager::isHeldBack), by harness id: 1 held
// back, 0 drawn by its own visibility, -1 no such HUD.
__declspec(dllexport) int MXBMRP3_Test_HudHeldBack(const char* name) {
    HudManager& hm = HudManager::getInstance();
    for (const auto& hud : hm.getHuds()) {
        if (hud && name && std::strcmp(hud->getHarnessId(), name) == 0)
            return hm.isHeldBack(hud.get()) ? 1 : 0;
    }
    return -1;
}
// 1 while the Dash, switched off, is shown for a message (DashHud::isBorrowed).
__declspec(dllexport) int MXBMRP3_Test_DashBorrowed() {
    return HudManager::getInstance().getDashHud().isBorrowed() ? 1 : 0;
}
// Settings > Updates on or off ("Updated to" borrows the Dash only while on).
__declspec(dllexport) void MXBMRP3_Test_UpdateCheckEnabled(int on) {
    UpdateChecker::getInstance().setEnabled(on != 0);
}

// Time on screen for the startup message up (the Dash's card or a deck's),
// without waiting it out.
__declspec(dllexport) void MXBMRP3_Test_StartupMessageAdvance(int ms) {
    SystemMessages::getInstance().testAdvanceStartupShown(static_cast<float>(ms));
}

// One click on the active tab's Reset: arms "Confirm?" and resets nothing.
// (MXBMRP3_Test_SettingsClickResetTab clicks twice, the whole reset.)
__declspec(dllexport) int MXBMRP3_Test_SettingsClickResetTabOnce() {
    return HudManager::getInstance().getSettingsHud().testClickResetTab(1) ? 1 : 0;
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD

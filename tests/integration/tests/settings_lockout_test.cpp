// ============================================================================
// tests/integration/tests/settings_lockout_test.cpp
// There is always a way into the settings menu.
//
// THE REPORT THIS PINS. A player closed the menu, the Toggles strip (whose
// Settings icon is the way back in) was gone, and no key opened the menu, so
// they reinstalled, and a Fresh install wipes every setting. Two holes led
// there, both closed here:
//
//   1. The default key is "the key under Esc", as the welcome says, but it was
//      read as two VKs, VK_OEM_3 and VK_OEM_5. Those are that key on US,
//      German and Nordic layouts, but a UK layout calls it VK_OEM_8 and French
//      AZERTY VK_OEM_7, so there the key did nothing (and the menu opened on '
//      or ù instead). InputManager now also reads it by position, scan code
//      0x29, through the active layout (InputManager::getKeyUnderEsc).
//   2. Widgets > Toggles off plus the settings key cleared (a right-click on
//      its binding) left nothing at all. HudManager::keepWayIntoSettings puts
//      the strip back on, with a card, whenever no keyboard key opens the menu.
//
// The layout is stood in for (Wine's is US), so case 1 drives the VK a UK or
// French layout gives the key, through the stand-in keyboard.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <windows.h>
#include <string>

namespace {
constexpr int VK_OEM_8_UK = 0xDF;      // ` on UK, under Esc
constexpr int VK_OEM_7_FR = 0xDE;      // ² on French AZERTY, under Esc
constexpr int VK_F10_KEY = 0x79;
constexpr int TAB_HOTKEYS = 19;        // SettingsHud::TAB_HOTKEYS
constexpr const char* STRIP = "toggle_strip_widget";

// One press of `vk`: down, a frame, up, a frame. The menu acts on the frame after.
void press(PluginHost& host, int vk) {
    host.holdKey(vk, true);
    host.draw();
    host.draw();
    host.holdKey(vk, false);
    host.draw();
}

void startHost(PluginHost& host, const char* dir) {
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests", nullptr);
    std::string save = std::string("Z:\\tmp\\mxbmrp3-tests\\") + dir;
    CreateDirectoryA(save.c_str(), nullptr);
    save += "\\";
    host.startup(save.c_str());
}
}  // namespace

TEST_CASE("settings key: the key under Esc opens the menu on UK and French layouts") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasKeyHooks());
    REQUIRE(host.hasKeyUnderEsc());
    startHost(host, "lockout-layout");
    host.injectKeys(true);
    host.forceFocus(1);
    host.draw();
    REQUIRE_FALSE(host.settingsVisible());

    SUBCASE("UK") {
        host.keyUnderEscVk(VK_OEM_8_UK);
        press(host, VK_OEM_8_UK);
        CHECK(host.settingsVisible());
        press(host, VK_OEM_8_UK);
        CHECK_FALSE(host.settingsVisible());
    }
    SUBCASE("French AZERTY") {
        host.keyUnderEscVk(VK_OEM_7_FR);
        press(host, VK_OEM_7_FR);
        CHECK(host.settingsVisible());
    }
    SUBCASE("only while the menu is on the default key") {
        host.keyUnderEscVk(VK_OEM_8_UK);
        host.setSettingsKey(VK_F10_KEY, 0);
        press(host, VK_OEM_8_UK);
        CHECK_FALSE(host.settingsVisible());
        press(host, VK_F10_KEY);
        CHECK(host.settingsVisible());
    }

    host.keyUnderEscVk(0);
    host.injectKeys(false);
    host.forceFocus(-1);
    host.shutdown();
}

TEST_CASE("settings key: the Toggles strip stays on while no keyboard key opens the menu") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasSetSettingsKey());
    startHost(host, "lockout-strip");
    host.draw();
    REQUIRE(host.hudVisible(STRIP) == 1);

    // With a key, switching the strip off is the player's choice, and it stays off.
    REQUIRE(host.setHudVisible(STRIP, false));
    host.draw();
    CHECK(host.hudVisible(STRIP) == 0);

    // Clearing the key while it is off: back on, with a card pointing at Hotkeys.
    const unsigned int before = host.messagesPosted();
    host.setSettingsKey(0, 0);
    host.draw();
    CHECK(host.hudVisible(STRIP) == 1);
    CHECK(host.messagesPosted() == before + 1);
    const std::string card = host.lastMessage();
    CHECK(card.rfind("Toggles kept on|", 0) == 0);
    CHECK(card.find("|" + std::to_string(TAB_HOTKEYS) + "|") != std::string::npos);

    // Switching it off with no key: straight back on.
    REQUIRE(host.setHudVisible(STRIP, false));
    host.draw();
    CHECK(host.hudVisible(STRIP) == 1);

    // Nothing more while it is on: no card every frame.
    const unsigned int settled = host.messagesPosted();
    for (int i = 0; i < 3; ++i) host.draw();
    CHECK(host.messagesPosted() == settled);

    // A key again, and the switch is the player's once more.
    host.setSettingsKey(VK_F10_KEY, 0);
    REQUIRE(host.setHudVisible(STRIP, false));
    host.draw();
    CHECK(host.hudVisible(STRIP) == 0);

    host.shutdown();
}

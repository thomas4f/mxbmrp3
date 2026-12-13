// ============================================================================
// core/html_ui_bridge.h
// The settings menu in MX Bikes HTML-UI's Settings > Plugins, for a player who
// has HTML-UI installed. HTML-UI is a separate plugin by another author that
// replaces the game's menus; it offers other plugins a page there and a
// floating window over the track.
//
// ATTACH ONLY. MXBMRP3 never loads HTML-UI, never ships it and never depends on
// it: it looks for the module the game ALREADY loaded (GetModuleHandle, never
// LoadLibrary) and, without it, does nothing at all. What HTML-UI does to the
// game is HTML-UI's; this plugin keeps to the plugin API. The look-up runs at
// Startup and again at each EventInit, because the game loads plugins in no
// promised order.
//
// THE INTERFACE is HTML-UI's published plugin API, version 1: a table of C
// function pointers (MXBUI_GetApi). It is declared here from that published
// description rather than from its header, so nothing of HTML-UI's is in this
// repository. Its events arrive on HTML-UI's frame -- also in the menus, where
// the game calls no plugin callback -- and are handled on the thread that owns
// the plugin's state (the plugin worker when that mode is on).
//
// What a page holds and how a change is applied: SettingsHud::htmlUiDescribe /
// htmlUiHandle (hud/settings_hud_html_ui.cpp).
// ============================================================================
#pragma once

#include "../game/game_config.h"

namespace HtmlUiBridge {

// HTML-UI's plugin API, version 1, as published.
using EventFn = void (*)(int handle, const char* eventJson, void* user);
struct Api {
    int version;
    int (*Register)(const char* id, const char* name, const char* version, const char* author);
    void (*Publish)(int handle, const char* json);
    int (*Poll)(int handle, char* buf, int size);
    int (*IsShown)(int handle);
    void (*Unregister)(int handle);
    void (*SetCallback)(int handle, EventFn fn, void* user);
};
constexpr int API_VERSION = 1;

// Look for HTML-UI among the modules the game has loaded; register if found.
// Cheap when already connected or when it is not there. Startup and EventInit.
void attach();
// Unregister (the orchestrated Shutdown).
void detach();
// Once per frame on the state thread: republish while the page shows this
// plugin and a setting changed some other way (the menu, a hotkey). Without
// HTML-UI one pointer test; with it, its IsShown(), and while shown a pass over
// the HUDs' on/off.
void tick();
bool connected();

#if defined(MXBMRP3_TEST_BUILD)
// The harness's stand-in for HTML-UI (MXBMRP3_Test_HtmlUiAttach): connect to
// `api` as if the module had been found. nullptr detaches.
void attachForTest(const Api* api);
#endif

}  // namespace HtmlUiBridge

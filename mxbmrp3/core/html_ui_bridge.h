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
// THE INTERFACE is HTML-UI's published plugin API, version 1 (and version 4's
// input question when the loaded HTML-UI has it): a table of C function
// pointers (MXBUI_GetApi). It is declared here from that published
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

// HTML-UI's plugin API as published (MXBUI_Api in MXB-UI's
// src/mxbui_plugin_api.h; fields to version 4 as of preview-v1.2.25, dd40eee,
// which is API 5; stable v1.0.71 is API 2). Each version only appends to the
// table, and `version` says how much of it the loaded HTML-UI has: version 1
// is all this plugin needs; a field of a later version is read only once
// `version` reaches it, as an older table ends before it. The ones this plugin
// does not call are declared for the layout.
using EventFn = void (*)(int handle, const char* eventJson, void* user);
using UiFn = void (*)(int hidden, const char* by, void* user);
struct Api {
    int version;
    int (*Register)(const char* id, const char* name, const char* version, const char* author);
    void (*Publish)(int handle, const char* json);
    int (*Poll)(int handle, char* buf, int size);
    int (*IsShown)(int handle);
    void (*Unregister)(int handle);
    void (*SetCallback)(int handle, EventFn fn, void* user);
    // version 2
    int (*ShowWindow)(int handle, const char* page);
    // version 3
    int (*GetUiHidden)();
    int (*SetUiHidden)(int handle, int hidden);
    int (*ToggleUiHidden)(int handle);
    int (*AddUiListener)(UiFn fn, void* user);
    void (*RemoveUiListener)(UiFn fn, void* user);
    // version 4
    int (*OpenWindow)(int handle, const char* page);
    int (*CloseWindow)(int handle);
    int (*GetWindowState)(int handle, void* state);
    int (*GetInputCapture)();   // bits: 1 the keyboard, 2 the controller
};
constexpr int API_VERSION = 1;
constexpr int API_VERSION_INPUT_CAPTURE = 4;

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
// True while HTML-UI's own interface has the keyboard or the controller: its
// chat line, its plugin window, a key being bound there. Those presses are the
// player's input to HTML-UI, so the plugin's keys treat them as another
// program's (InputManager). Any thread, once a frame; false without HTML-UI or
// with one older than API_VERSION_INPUT_CAPTURE.
bool hasInput();

#if defined(MXBMRP3_TEST_BUILD)
// The harness's stand-in for HTML-UI (MXBMRP3_Test_HtmlUiAttach): connect to
// `api` as if the module had been found. nullptr detaches.
void attachForTest(const Api* api);
#endif

}  // namespace HtmlUiBridge

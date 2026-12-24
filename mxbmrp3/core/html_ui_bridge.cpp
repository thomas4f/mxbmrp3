// ============================================================================
// core/html_ui_bridge.cpp
// See html_ui_bridge.h. Game/state thread only, except onEvent, which HTML-UI
// calls on the game thread and which hands the event to the state thread.
// ============================================================================
#include "html_ui_bridge.h"

#include "hud_manager.h"
#include "plugin_constants.h"
#include "plugin_thread.h"
#include "settings_manager.h"
#include "../diagnostics/logger.h"
#include "../hud/settings_hud.h"

#include <windows.h>

#include <atomic>
#include <string>

namespace HtmlUiBridge {

// Built only where it can be used: on a game without HTML-UI nothing here would
// be referenced (and MSVC's /W4 /WX stops on an unreferenced local function).
#if GAME_HAS_HTML_UI || defined(MXBMRP3_TEST_BUILD)
namespace {

// Atomic: written by attach/detach (game thread, or the worker at EventInit) and
// read by onEvent on the game thread and by tick/handle on the state thread. Each
// function reads them once; HTML-UI's functions may be called from any thread,
// and it ignores a handle that is no longer registered.
std::atomic<const Api*> g_api{nullptr};
std::atomic<int> g_handle{0};
HMODULE g_module = nullptr;   // the module attach() found; nullptr for the test stand-in
// Set by detach (Shutdown): an attach still queued on the worker, or a timer
// tick, must not register again after the plugin unregistered.
std::atomic<bool> g_closed{false};
#if GAME_HAS_HTML_UI
// THE MENU-TIME LOOK. The game may load HTML-UI after this plugin, and calls no
// plugin callback in the menus, so Startup's look can miss it and EventInit's
// comes only on the first ride. A thread timer (SetTimer, no window) fires from
// the game thread's own message loop, also in the menus: it looks again a few
// times, then stops. Seen in the MX Bikes demo under Wine: Startup ran 3 s
// before HTML-UI loaded.
UINT_PTR g_timer = 0;
int g_timerTries = 0;
constexpr UINT TIMER_MS = 500;
constexpr int TIMER_TRIES = 120;   // a minute of menu time
void stopTimer();
// The game also unloads the DLL WITHOUT Shutdown(): a timer still armed would
// then dispatch into unmapped code. Static destruction runs at that unload, on
// the game thread that armed it, so the timer goes with the module.
struct TimerGuard {
    ~TimerGuard() { stopTimer(); }
} g_timerGuard;
#endif

uint32_t g_shownSerial = 0;   // SettingsManager::changeSerial() at the last publish (state thread)
uint32_t g_shownHuds = 0;     // hudsPrint() at the last publish (state thread)

// Which HUDs are on, and whether there is anything to save, as one number. A
// HUD's hotkey switches it without marking the settings dirty (they are written
// as a whole later), so the change serial alone misses the commonest change made
// outside the page; and a save (the menu's button, leaving the track) changes
// the page's footer without changing a setting.
uint32_t hudsPrint() {
    HudManager& hm = HudManager::getInstance();
    const BaseHud* menu = &hm.getSettingsHud();
    uint32_t h = 2166136261u;
    h = (h ^ (SettingsManager::getInstance().isDirty() ? 2u : 3u)) * 16777619u;
    for (const auto& hud : hm.getHuds()) {
        if (!hud || hud.get() == menu) continue;
        h = (h ^ (hud->isVisible() ? 1u : 0u)) * 16777619u;   // vis-gate: a setting's value, shown on the page
    }
    return h;
}

void publish(const Api* api, int handle, const std::string& json) {
    if (!api || handle <= 0 || json.empty()) return;
    api->Publish(handle, json.c_str());
    g_shownSerial = SettingsManager::getInstance().changeSerial();
    g_shownHuds = hudsPrint();
}

// On the state thread: apply one event and show the result.
void handle(const std::string& event) {
    try {
        const Api* api = g_api.load();
        if (!api) return;
        const std::string json = HudManager::getInstance().getSettingsHud().htmlUiHandle(event.c_str());
        publish(api, g_handle.load(), json);
    } catch (const std::exception& e) {
        DEBUG_WARN_F("HTML-UI: event not applied (%s)", e.what());
    } catch (...) {
        DEBUG_WARN("HTML-UI: event not applied");
    }
}

// HTML-UI's frame calls this. Nothing may cross back into it, so every path is
// caught; in threaded mode the event is copied to the worker that owns the state.
void onEvent(int handle, const char* eventJson, void*) {
    try {
        if (handle <= 0 || handle != g_handle.load() || !eventJson) return;
        PluginThread& pt = PluginThread::getInstance();
        if (pt.enabled() && !pt.onWorkerThread()) {
            pt.enqueue([event = std::string(eventJson)]() { HtmlUiBridge::handle(event); });
            return;
        }
        HtmlUiBridge::handle(eventJson);
    } catch (...) {
        // An allocation failure copying the event: the page keeps what it shows.
    }
}

void connect(const Api* api) {
    if (!api || api->version < API_VERSION || !api->Register || !api->Publish || !api->SetCallback ||
        !api->IsShown || !api->Unregister) {
        return;
    }
    // The id HTML-UI lists the plugin under; the name and version show in its
    // plugin dropdown and in the game's version badge.
    const int handle = api->Register("mxbmrp3", "MXBMRP3", PluginConstants::PLUGIN_VERSION,   // name-literal: HTML-UI plugin id
                                     "thomas4f");
    if (handle <= 0) return;
    g_handle.store(handle);
    g_api.store(api);
    api->SetCallback(handle, &onEvent, nullptr);
    // Pages only: a page's items are walked when it is opened.
    publish(api, handle, HudManager::getInstance().getSettingsHud().htmlUiDescribe(false));
    DEBUG_INFO("HTML-UI found: settings offered on its Plugins page");
}

}  // namespace

#if GAME_HAS_HTML_UI
namespace {

bool lookUp() {
    // ALREADY LOADED BY THE GAME, or nothing: never LoadLibrary (see the header).
    HMODULE module = GetModuleHandleA("mxb_htmlui.dlo");
    if (!module) return false;
    using GetApiFn = const Api* (*)(int version);
    const auto getApi = reinterpret_cast<GetApiFn>(reinterpret_cast<void*>(GetProcAddress(module, "MXBUI_GetApi")));
    if (!getApi) return false;
    g_module = module;
    connect(getApi(API_VERSION));
    return true;   // found: connected, or an HTML-UI this plugin cannot use (no use looking again)
}

void stopTimer() {
    if (g_timer) KillTimer(nullptr, g_timer);
    g_timer = 0;
}

void CALLBACK onTimer(HWND, UINT, UINT_PTR, DWORD) {
    try {
        PluginThread& pt = PluginThread::getInstance();
        if (g_api.load() || g_closed.load() || ++g_timerTries > TIMER_TRIES) { stopTimer(); return; }
        if (!GetModuleHandleA("mxb_htmlui.dlo")) return;
        stopTimer();
        // Connecting describes the menu: on the thread that owns it.
        if (pt.enabled() && !pt.onWorkerThread()) pt.enqueue([]() { HtmlUiBridge::attach(); });
        else attach();
    } catch (...) {
        stopTimer();
    }
}

}  // namespace
#endif

void attach() {
#if GAME_HAS_HTML_UI
    if (g_api.load() || g_closed.load()) return;
    try {
        if (lookUp()) return;
        // Not loaded (yet): look again from the game's message loop -- the game
        // thread's: a timer armed on the plugin worker would never fire.
        if (!PluginThread::getInstance().onWorkerThread() && !g_timer && g_timerTries <= TIMER_TRIES) {
            g_timer = SetTimer(nullptr, 0, TIMER_MS, &onTimer);
        }
    } catch (...) {
        g_api.store(nullptr);
        g_handle.store(0);
    }
#endif
}

void detach() {
    g_closed.store(true);
#if GAME_HAS_HTML_UI
    stopTimer();
#endif
    // Forget first, so a tick or an event already on the worker finds nothing;
    // then unregister, unless the game already freed HTML-UI's module.
    const Api* api = g_api.exchange(nullptr);
    const int handle = g_handle.exchange(0);
    const bool loaded = !g_module || GetModuleHandleA("mxb_htmlui.dlo") == g_module;
    g_module = nullptr;
    if (api && handle > 0 && loaded && api->Unregister) api->Unregister(handle);
}

void tick() {
    const Api* api = g_api.load();
    if (!api) return;
    // Only while the page or its window shows this plugin (HTML-UI takes a lock
    // for the question; the page asks again when it opens).
    const int handle = g_handle.load();
    if (api->IsShown(handle) != 1) return;
    const uint32_t serial = SettingsManager::getInstance().changeSerial();
    const uint32_t huds = hudsPrint();
    if (serial == g_shownSerial && huds == g_shownHuds) return;
    g_shownSerial = serial;
    g_shownHuds = huds;
    try {
        publish(api, handle, HudManager::getInstance().getSettingsHud().htmlUiDescribe(true));
    } catch (...) {
        // The page keeps what it shows until the next change.
    }
}

bool connected() { return g_api.load() != nullptr; }

bool hasInput() {
    const Api* api = g_api.load();
    if (!api || api->version < API_VERSION_INPUT_CAPTURE || !api->GetInputCapture) return false;
    return api->GetInputCapture() != 0;
}

#if defined(MXBMRP3_TEST_BUILD)
void attachForTest(const Api* api) {
    detach();
    g_closed.store(false);   // the stand-in connects by hand, Shutdown or not
    if (api) connect(api);
}
#endif

#else   // no HTML-UI on this game
void attach() {}
void detach() {}
void tick() {}
bool connected() { return false; }
bool hasInput() { return false; }
#endif

}  // namespace HtmlUiBridge

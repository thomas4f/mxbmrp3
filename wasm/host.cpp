// ============================================================================
// wasm/host.cpp
// The browser build's game: the integration harness's PluginHost drives the
// unchanged plugin through its real exports, exactly as the Wine tests do,
// with the plugin linked into the same WebAssembly module (wasm/shim/windows.h
// turns GetProcAddress into a lookup in the generated export table).
//
// The race is tools/demo_reel/tapegen's made-up one (8 riders, lead changes, a
// lapper, a crash, a PB), generated in the page and replayed here in real
// time, looping. The page can swap in any other tape (a real race recorded
// in game, slimmed by tape_slim.py) and jump to a moment in it. The page passes the pointer in as the injected mouse and picks
// presets; each frame is drawn by wasm/render.cpp and copied onto the canvas.
// ============================================================================
#include "plugin_host.h"
#include "../mxbmrp3/core/share_clipboard.h"

#include <emscripten.h>
#include <sapi.h>
#include <windows.h>   // the shim's clipboard text (shim/win_clipboard.h)

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" int DrawInit(int*, char**, int*, char**);
extern "C" const uint8_t* wasmRenderFrame(int state, int w, int h);
extern "C" bool wasmWebGlStart(int w, int h);
extern "C" void wasmWebGlFrame(int state, int w, int h);

namespace {

constexpr int kW = kWasmPageW, kH = kWasmPageH;   // the canvas (wasm/shim/win_window.h)
constexpr const char* kTape = "/tape/demo.tape";
constexpr long long kClockBaseUs = 1000000000LL;   // the lap timer's clock, offset from 0 (as hover_reel)

struct TapeEvent { tape::EventType type; uint64_t us; std::vector<uint8_t> data; };

bool loadTape(const char* path, std::vector<TapeEvent>& out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    tape::FileHeader fh{};
    if (fread(&fh, sizeof(fh), 1, f) != 1 || std::memcmp(fh.magic, "MXBHREC", 7) != 0) { fclose(f); return false; }
    tape::EventHeader eh{};
    while (fread(&eh, sizeof(eh), 1, f) == 1) {
        TapeEvent e{ static_cast<tape::EventType>(eh.eventType), eh.timestampUs, std::vector<uint8_t>(eh.dataSize) };
        if (eh.dataSize && fread(e.data.data(), 1, eh.dataSize, f) != eh.dataSize) break;
        out.push_back(std::move(e));
    }
    fclose(f);
    return true;
}

struct Player {
    PluginHost* host = nullptr;
    void (*setNowUs)(long long) = nullptr;
    std::vector<TapeEvent> events;
    size_t next = 0;
    double tapeUs = 0;       // where the replay is, in tape time
    double lastMs = 0;       // the browser clock at the previous frame
    unsigned frames = 0;
    long long clockUs = kClockBaseUs;   // the lap timer's clock at tape time 0 of this pass
    bool paused = false;     // the replay clock stands still (the smoke test's frame compare)
    bool gpu = false;        // WebGL2 draws (wasm/render_webgl.cpp); else the software renderer
};
Player g;

// Everything up to `untilUs`. The tape's own Draw events are skipped: the page
// draws once per browser frame instead.
void playUntil(uint64_t untilUs) {
    for (; g.next < g.events.size() && g.events[g.next].us <= untilUs; ++g.next) {
        TapeEvent& e = g.events[g.next];
        if (e.type == tape::EventType::Draw) continue;
        if (g.setNowUs) g.setNowUs(g.clockUs + static_cast<long long>(e.us));
        g.host->applyTapeEvent(e.type, e.data);
    }
}

// Back to the start. The tape's EventInit does not clear what the last pass
// left (riders, timing, position changes): the game clears that when it leaves,
// so the plugin is told it left, in the game's order, before the replay restarts.
// The lap timer's clock carries on forwards from where the pass stopped, as in
// the game: run backwards, a held lap time outlived the jump.
void rewind() {
    g.clockUs += static_cast<long long>(g.tapeUs) + 1000000;
    if (g.next > 0) {
        g.host->runStop();
        g.host->runDeinit();
        g.host->raceDeinit();
        g.host->eventDeinit();
    }
    g.next = 0;
    g.tapeUs = 0;
}

double tapeEndUs() { return g.events.empty() ? 0.0 : static_cast<double>(g.events.back().us); }

void frame() {
    const double now = emscripten_get_now();
    const double dt = std::clamp(now - g.lastMs, 0.0, 100.0);   // a background tab resumes without a jump
    g.lastMs = now;
    if (!g.paused) g.tapeUs += dt * 1000.0;
    if (g.next >= g.events.size()) rewind();   // loop
    playUntil(static_cast<uint64_t>(g.tapeUs));
    g.host->spotterPumpWorker();   // the spotter's worker, one due cue a frame (no threads here)
    if (g.setNowUs) g.setNowUs(g.clockUs + static_cast<long long>(g.tapeUs));
    if (g.gpu) wasmWebGlFrame(0, kW, kH);
    else EM_ASM({ Module.blit($0, $1, $2); }, wasmRenderFrame(0, kW, kH), kW, kH);
    ++g.frames;
}

}  // namespace

// An https link from the plugin (shim/win_shell.h), in a new browser tab.
// Under node (the smoke test) there is no window: the link is only logged.
EM_JS(void, wasmOpenUrl, (const char* url), {
  var u = UTF8ToString(url);
  if (typeof window !== 'undefined') window.open(u, '_blank', 'noopener'); else console.log('[wasm] link: ' + u);
});

// The clipboard (shim/win_clipboard.h). A copy goes to the browser's clipboard
// from the click that made it; Module.clipboardText keeps it too, for the smoke
// test, which runs under node with no clipboard. A read asks the browser for a
// fresh copy, which comes back later through wasm_clipboard_set.
EM_JS(void, wasmClipboardWrite, (const char* utf8), {
  var t = UTF8ToString(utf8);
  Module.clipboardText = t;
  if (typeof navigator !== 'undefined' && navigator.clipboard && navigator.clipboard.writeText)
    navigator.clipboard.writeText(t).catch(function (e) { console.warn('[wasm] clipboard write refused: ' + e); });
});
EM_JS(void, wasmClipboardRefresh, (), {
  if (typeof navigator === 'undefined' || !navigator.clipboard || !navigator.clipboard.readText) return;
  navigator.clipboard.readText().then(function (t) { Module.ccall('wasm_clipboard_set', null, ['string'], [t]); },
                                      function () {});
});

// A written page (Brapped's) as a tab of its own: the bytes as a Blob URL. Under
// node (the smoke test) it says how big the page was instead.
EM_JS(void, wasmOpenHtml, (const unsigned char* data, int size), {
  var bytes = HEAPU8.slice(data, data + size);
  if (typeof window === 'undefined' || typeof Blob === 'undefined') { out('[wasm] page: ' + size + ' bytes'); return; }
  var u = URL.createObjectURL(new Blob([bytes], { type: 'text/html' }));
  window.open(u, '_blank', 'noopener');
  setTimeout(function () { URL.revokeObjectURL(u); }, 60000);   // the tab has loaded it by then
});

// The spotter's voice (shim/sapi.h): Web Speech, at SAPI's rate (-10..10 is
// a third to three times normal) and volume. Null stops what is speaking.
// Every call is also noted in Module.spotterHeard (the newest 50), which is
// all there is under node (the smoke test reads it). A browser speaks only
// after the page has had a click or key (its autoplay rule); before that it
// drops the words, as it would a sound.
EM_JS(void, wasmSpeak, (const char* text, int rate, int volume), {
  var heard = Module.spotterHeard || (Module.spotterHeard = []);
  var ss = typeof speechSynthesis !== 'undefined' ? speechSynthesis : null;
  if (!text) { heard.push('stop'); if (ss) ss.cancel(); }
  else {
    var t = UTF8ToString(text);
    heard.push('say: ' + t);
    if (ss && typeof SpeechSynthesisUtterance !== 'undefined') {
      var u = new SpeechSynthesisUtterance(t);
      u.rate = Math.min(10, Math.max(0.1, Math.pow(3, rate / 10)));
      u.volume = Math.min(1, Math.max(0, volume / 100));
      ss.speak(u);
    }
  }
  if (heard.length > 50) heard.splice(0, heard.length - 50);
});

// SAPI's voice object for the shim's CoCreateInstance (windows.h declares it,
// sapi.h defines the class).
void* wasmNewSpVoice() { return new ISpVoice(); }

// The browser's language as a locale name ("sv-SE"), for the shim's
// GetUserDefaultLocaleName: the first of navigator.languages that names a
// region (units go by region), else the first at all. 0 when there is none.
EM_JS(int, wasmBrowserLocale, (char* out, int cap), {
  if (typeof navigator === 'undefined') return 0;
  var all = (navigator.languages && navigator.languages.length) ? navigator.languages : [navigator.language || ''];
  var pick = '';
  for (var i = 0; i < all.length; i++) { if (all[i] && all[i].indexOf('-') > 0) { pick = all[i]; break; } }
  if (!pick) pick = all[0] || '';
  if (!/^[A-Za-z0-9-]{1,84}$/.test(pick)) return 0;
  stringToUTF8(pick, out, cap);
  return pick.length;
});

// Whether the browser shows the time in 24-hour form, for the shim's
// GetLocaleInfoEx(LOCALE_ITIME): 1 = 24-hour (also when it cannot say), 0 = 12.
EM_JS(int, wasmBrowserClock24h, (), {
  try {
    return new Intl.DateTimeFormat(undefined, { hour: 'numeric' }).resolvedOptions().hour12 ? 0 : 1;
  } catch (e) {
    return 1;
  }
});

// Called from the page (wasm/index.html) and the smoke test (wasm/smoke.mjs).
extern "C" {
// A key, as a Windows virtual-key code the page maps from the physical key
// (KeyboardEvent.code, so the key under Esc is the same key on every layout).
// It reaches the plugin through the harness's stand-in keyboard, the one the
// Wine tests type with: the page has no GetAsyncKeyState to read.
EMSCRIPTEN_KEEPALIVE void wasm_key(int vk, int down) { g.host->holdKey(vk, down != 0); }
// The mouse wheel, in Windows units (WHEEL_DELTA = 120 a notch, positive = away
// from the player), sent to the page's stand-in window (shim/win_window.h) the
// way Windows sends WM_MOUSEWHEEL to the game's.
EMSCRIPTEN_KEEPALIVE void wasm_wheel(int delta) {
    if (delta) wasmPageSend(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<short>(delta)), 0);
}
// x, y in 0..1 of the canvas; buttons: bit 0 left, bit 1 right.
EMSCRIPTEN_KEEPALIVE void wasm_mouse(float x, float y, int buttons) { g.host->injectMouse(true, x, y, buttons); }
// "" is Default; ids from wasm_preset_list().
EMSCRIPTEN_KEEPALIVE int wasm_preset(const char* id) { return g.host->presetApply(id) ? 1 : 0; }
// The shipped presets, "id=name" per line.
EMSCRIPTEN_KEEPALIVE const char* wasm_preset_list() {
    static std::string s;
    s = g.host->presetList();
    return s.c_str();
}
EMSCRIPTEN_KEEPALIVE unsigned wasm_frames() { return g.frames; }
// 1 when WebGL2 draws the frames, 0 for the software renderer (the dev bar shows it).
EMSCRIPTEN_KEEPALIVE int wasm_gpu() { return g.gpu ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE int wasm_settings_visible() { return g.host->settingsVisible() ? 1 : 0; }
// The page's Settings button: the menu shown or hidden as the Toggles strip's
// Settings button does it, so it works whatever key the player bound.
EMSCRIPTEN_KEEPALIVE void wasm_toggle_settings() { g.host->showSettings(!g.host->settingsVisible()); }
// The settings footer's About button, as one click (the smoke test's way into
// the easter egg: five in a row start Breakout).
EMSCRIPTEN_KEEPALIVE void wasm_click_about() { g.host->clickAbout(); }
// Brapped's page as its button opens it: written by the plugin, then handed to
// ShellExecuteA (wasm/shim/win_shell.h), which opens it as a tab. 1 when opened.
EMSCRIPTEN_KEEPALIVE int wasm_open_brapped() {
    const std::string path = g.host->writeBrappedPage();
    if (path.empty()) return 0;
    return reinterpret_cast<uintptr_t>(ShellExecuteA(nullptr, "open", path.c_str(), nullptr, nullptr, 1)) > 32 ? 1 : 0;
}
// The browser's language as the plugin is told it (GetUserDefaultLocaleName).
EMSCRIPTEN_KEEPALIVE const char* wasm_locale() {
    static char out[LOCALE_NAME_MAX_LENGTH];
    wchar_t w[LOCALE_NAME_MAX_LENGTH] = {};
    const int n = GetUserDefaultLocaleName(w, LOCALE_NAME_MAX_LENGTH);
    int i = 0;
    for (; n > 0 && w[i] && i + 1 < static_cast<int>(sizeof(out)); ++i) out[i] = static_cast<char>(w[i]);
    out[i] = '\0';
    return out;
}
// The browser's clipboard text, from the page's paste event or a fresh read
// (wasmClipboardRefresh): the text the plugin's next clipboard read gets.
EMSCRIPTEN_KEEPALIVE void wasm_clipboard_set(const char* utf8) {
    EmptyClipboard();
    if (utf8) wasmClipText = utf8;
}
// The smoke test's clipboard round trip, through the plugin's own clipboard code
// (core/share_clipboard.cpp) and the shim: Copy puts a real share on the page's
// clipboard (Module.clipboardText), sent by "Tester" or, accented, "Se\xF1or"
// (CP1252, as the plugin holds it); Paste reads back what the page set
// (wasm_clipboard_set) and returns 1 when it is a share from that sender.
EMSCRIPTEN_KEEPALIVE int wasm_share_copy(int accented) {
    const char* name = accented ? "Se\xF1or" : "Tester";   // CP1252, as the plugin holds it
    auto build = g.host->sym<int (*)(const char*, int, char*, int)>("MXBMRP3_Test_ShareBuild");
    if (!build) return 0;
    std::string text(static_cast<size_t>(build(name, 1, nullptr, 0)) + 1, '\0');
    build(name, 1, &text[0], static_cast<int>(text.size()));
    text.pop_back();
    return ShareClipboard::writeText(text) ? 1 : 0;
}
EMSCRIPTEN_KEEPALIVE int wasm_share_paste(int accented) {
    auto read = g.host->sym<int (*)(const char*, char*, int, int*, int*)>("MXBMRP3_Test_ShareRead");
    std::string pasted;
    if (!read || !ShareClipboard::readText(pasted, 1 << 20)) return 0;
    char sender[128] = {};
    if (read(pasted.c_str(), sender, sizeof(sender), nullptr, nullptr) != 0) return 0;
    return std::string(sender) == (accented ? "Se\xF1or" : "Tester") ? 1 : 0;
}
// For the page test's Ctrl+V into a settings field, through the plugin's own
// test hooks: a settings control's centre by tooltip id (axis 0 = x, 1 = y; -1
// = none on screen), whether a field is taking keys, and whether the last
// frame drew `text`.
EMSCRIPTEN_KEEPALIVE float wasm_settings_region(const char* id, int axis) {
    auto center = g.host->sym<int (*)(const char*, float*, float*)>("MXBMRP3_Test_SettingsRegionCenter");
    float x = 0, y = 0;
    if (!center || !center(id, &x, &y)) return -1.0f;
    return axis ? y : x;
}
EMSCRIPTEN_KEEPALIVE int wasm_text_capturing() {
    auto capturing = g.host->sym<int (*)()>("MXBMRP3_Test_HotkeyCapturing");
    return capturing ? capturing() : 0;
}
EMSCRIPTEN_KEEPALIVE int wasm_frame_has_text(const char* text) {
    auto str = g.host->sym<int (*)(int, int, char*, int, float*, float*, unsigned*)>("MXBMRP3_Test_FrameString");
    if (!str || !text) return 0;
    char buf[256];
    const int n = str(0, -1, nullptr, 0, nullptr, nullptr, nullptr);
    for (int i = 0; i < n; ++i) {
        str(0, i, buf, sizeof(buf), nullptr, nullptr, nullptr);
        if (std::strstr(buf, text)) return 1;
    }
    return 0;
}
// A HUD's visibility by harness id (-1 = unknown id).
EMSCRIPTEN_KEEPALIVE int wasm_hud_visible(const char* id) { return g.host->hudVisible(id); }
// A HUD's offset by harness id (axis 0 = x, 1 = y), for the page test's touch drag.
EMSCRIPTEN_KEEPALIVE float wasm_hud_offset(const char* id, int axis) {
    PluginHost::HudPlace p = g.host->hudPlace(id);
    return axis ? p.y : p.x;
}
// A settings list (ScrollView::Id; 2 = achievements): where it stands
// (what = 0, -1 = not laid out) and its centre (1 = x, 2 = y), for the smoke
// test's wheel check.
EMSCRIPTEN_KEEPALIVE float wasm_settings_scroll(int id, int what) {
    const PluginHost::ScrollView v = g.host->settingsScroll(id);
    if (!v.laidOut) return -1.0f;
    return what == 1 ? v.x + v.w * 0.5f : what == 2 ? v.y + v.h * 0.5f : v.target;
}
// Opens (on = 1) the settings menu on the tab its sidebar names (""/null = as
// it was), or closes it.
EMSCRIPTEN_KEEPALIVE void wasm_show_settings(int on, const char* tab) {
    g.host->showSettings(on != 0);
    if (on && tab && *tab) g.host->setActiveTab(tab);
}
// Replays the tape at `path` (in the page's file system) from its start.
// Returns its event count; 0 = not a tape, and the current one keeps playing.
EMSCRIPTEN_KEEPALIVE unsigned wasm_load_tape(const char* path) {
    std::vector<TapeEvent> events;
    if (!loadTape(path, events) || events.empty()) return 0;
    g.events = std::move(events);
    rewind();
    return static_cast<unsigned>(g.events.size());
}
// Jumps to `seconds` into the tape. Back means replaying from the start (the
// plugin's state is built by the events, so it cannot be wound backwards).
EMSCRIPTEN_KEEPALIVE void wasm_seek(double seconds) {
    const double us = std::clamp(seconds * 1e6, 0.0, tapeEndUs());
    if (us < g.tapeUs) rewind();
    g.tapeUs = us;
    playUntil(static_cast<uint64_t>(us));
}
EMSCRIPTEN_KEEPALIVE void wasm_pause(int on) { g.paused = on != 0; }
EMSCRIPTEN_KEEPALIVE double wasm_tape_time() { return g.tapeUs / 1e6; }
EMSCRIPTEN_KEEPALIVE double wasm_tape_length() { return tapeEndUs() / 1e6; }
// Writes changed settings (only with Auto-Save on, as in the game); with
// leaving, also what leaving the track writes (run_handler.cpp): the stats with
// their PB traces, which the game never writes while riding. The demo race
// never leaves the track, so the page calls this before it stores the save
// folder (wasm/pre.js), leaving when the tab is hidden or closed.
EMSCRIPTEN_KEEPALIVE void wasm_flush(int leaving) {
    g.host->flushIfDirty();
    if (leaving) g.host->statsSave();
    g.host->flushWrites();
}
}

int main() {
    static PluginHost host("mxbmrp3");
    g.host = &host;
    g.setNowUs = host.sym<void (*)(long long)>("MXBMRP3_Test_LapTimerSetNowUs");
    // As the game starts the plugin, not as a test does: PluginHost::startup()
    // pins three things for tests' sake, and each would make this page behave
    // unlike the plugin. Kept: the startup messages (the welcome a first visit
    // owes). Undone after: the region (the browser's own, for units) and the
    // live gap clock (runs on the wall clock between classifications).
    host.keepStartupMessages();
    // No threads here: this page runs the spotter's worker loop (frame()),
    // driven before settings load can turn the spotter on.
    host.spotterDriveWorker();
    host.startup("/save/");
    host.setSystemRegion(nullptr);
    host.liveGapWallClock(true);
    // The keyboard (wasm_key): the page has focus whenever it gets keys, and
    // the key under Esc is VK_OEM_3, the key the page sends for it.
    host.forceFocus(1);
    host.injectKeys(true);
    host.keyUnderEscVk(0xC0);
    // The wheel (wasm_wheel): the page's window stands in for the game's.
    if (auto wheelWindow = host.sym<void (*)(void*)>("MXBMRP3_Test_WheelWindow")) wheelWindow(wasmPageWindow());
    int nSprites = 0, nFonts = 0;
    char* sprites = nullptr;
    char* fonts = nullptr;
    DrawInit(&nSprites, &sprites, &nFonts, &fonts);
    printf("[wasm] DrawInit: %d sprites, %d fonts\n", nSprites, nFonts);
    printf("Plugin loaded: %d images, %d fonts\n", nSprites, nFonts);
    if (!loadTape(kTape, g.events) || g.events.empty()) printf("[wasm] no tape at %s\n", kTape);
    printf("[wasm] tape: %zu events, %.1f s\n", g.events.size(), g.events.empty() ? 0.0 : g.events.back().us / 1e6);
    // The GPU when the browser has WebGL2; else (node, or a refused context) the
    // software renderer, which is the companion window's own fallback.
    g.gpu = wasmWebGlStart(kW, kH);
    if (!g.gpu) printf("Drawing in software (no WebGL2 here)\n");
    g.lastMs = emscripten_get_now();
    emscripten_set_main_loop(frame, 0, false);
    return 0;
}

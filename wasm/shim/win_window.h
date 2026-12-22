// ============================================================================
// wasm/shim/win_window.h
// The page as the one window the browser build has: the game window the plugin
// finds in front (it is, whenever the page runs: a hidden tab gets no frames),
// at the canvas's size, and for the mouse wheel.
//
// In front: with no window there, the plugin's focus check turned the cursor
// off on every frame the page's forced focus turned it back on, and logged it
// each time (60 lines a second), and its window refresh found no game window.
//
// The wheel:
// Windows keeps no wheel state to poll: the plugin sees the wheel by putting
// its procedure in front of the game window's (core/mouse_wheel.h). So the page
// stands in for that window here - a handle, a procedure slot the plugin can
// swap, and the calls that read and swap it - and host.cpp points the wheel at
// it (MXBMRP3_Test_WheelWindow) and hands it the page's wheel as WM_MOUSEWHEEL.
//
// Why not a stub: with every window call failing, the settings lists and the
// HUDs' scrolling lists could only be moved by dragging their bars. Every
// other window call still fails in windows.h (the page is no window to move
// or draw on); a handle that is not the page's gets the stub answers.
// Included by windows.h after its types; C++ only, like the rest of the shim.
// ============================================================================
#pragma once

// The game's own procedure behind the plugin's: takes every message.
inline LRESULT wasmPageGameProc(HWND, UINT, WPARAM, LPARAM) { return 0; }
inline HWND wasmPageWindow() { return reinterpret_cast<HWND>(static_cast<uintptr_t>(0x7A5D0)); }
// The canvas (host.cpp draws at this size): the plugin lays out for 16:9.
constexpr int kWasmPageW = 1920, kWasmPageH = 1080;
inline LONG_PTR& wasmPageProc() { static LONG_PTR p = reinterpret_cast<LONG_PTR>(&wasmPageGameProc); return p; }
// A message to the page window, through whichever procedure is in front.
inline LRESULT wasmPageSend(UINT msg, WPARAM wp, LPARAM lp) {
    return reinterpret_cast<WNDPROC>(wasmPageProc())(wasmPageWindow(), msg, wp, lp);
}

static inline BOOL IsWindow(HWND w) { return w == wasmPageWindow(); }
static inline HWND GetForegroundWindow() { return wasmPageWindow(); }
static inline HWND GetActiveWindow() { return wasmPageWindow(); }
static inline HWND GetFocus() { return wasmPageWindow(); }
static inline BOOL GetClientRect(HWND w, LPRECT r) {
    memset(r, 0, sizeof(*r));
    if (w != wasmPageWindow()) return FALSE;
    r->right = kWasmPageW;
    r->bottom = kWasmPageH;
    return TRUE;
}
// The page sits at the screen's origin: window and client area are one.
static inline BOOL GetWindowRect(HWND w, LPRECT r) { return GetClientRect(w, r); }
static inline DWORD GetWindowThreadProcessId(HWND w, LPDWORD pid) {
    if (w != wasmPageWindow()) return 0;
    if (pid) *pid = 1;   // GetCurrentProcessId()
    return 1;
}
static inline LONG_PTR GetWindowLongPtrW(HWND w, int i) {
    return w == wasmPageWindow() && i == GWLP_WNDPROC ? wasmPageProc() : 0;
}
static inline LONG_PTR SetWindowLongPtrW(HWND w, int i, LONG_PTR v) {
    if (w != wasmPageWindow() || i != GWLP_WNDPROC) return 0;
    const LONG_PTR was = wasmPageProc();
    wasmPageProc() = v;
    return was;
}
static inline LONG_PTR GetWindowLongPtrA(HWND w, int i) { return GetWindowLongPtrW(w, i); }
static inline LONG_PTR SetWindowLongPtrA(HWND w, int i, LONG_PTR v) { return SetWindowLongPtrW(w, i, v); }
static inline LRESULT CallWindowProcW(WNDPROC p, HWND w, UINT m, WPARAM wp, LPARAM lp) { return p ? p(w, m, wp, lp) : 0; }
static inline LRESULT CallWindowProcA(WNDPROC p, HWND w, UINT m, WPARAM wp, LPARAM lp) { return p ? p(w, m, wp, lp) : 0; }

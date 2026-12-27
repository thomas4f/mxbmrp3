// ============================================================================
// wasm/shim/win_clipboard.h
// The clipboard for the browser build: Settings > Share's Copy and Paste
// (core/share_clipboard.cpp) and the text fields' Ctrl+V (HotkeyManager), on
// the browser's own clipboard, so a share moves between the page and the game.
//
// One text, held here (wasmClipText): SetClipboardData replaces it and hands
// it to the browser (wasmClipboardWrite, host.cpp), which writes the system
// clipboard from the click that asked. The other way is slower: a browser
// gives its clipboard out only asynchronously, while the plugin reads it on
// the spot. So the page keeps this text current instead: a paste (Ctrl+V on
// the page) hands its text in at once (wasm_clipboard_set), and every read
// here asks the browser for a fresh copy (wasmClipboardRefresh) that the next
// read sees. A Paste click right after copying elsewhere can therefore find
// the old text, or nothing, the first time; Ctrl+V never does.
// That fresh read is the browser's to allow: Chrome asks once whether the page
// may see the clipboard, Firefox shows its own Paste button each time.
//
// Why not a stub: Copy reported success with the text nowhere a player could
// get it, and Paste always found nothing.
// GlobalAlloc's memory is a plain heap block with its size in front.
// Included by windows.h after its types; C++ only, like the rest of the shim.
// ============================================================================
#pragma once

#include <cstdlib>
#include <cstring>
#include <string>

extern "C" void wasmClipboardWrite(const char* utf8);   // host.cpp (EM_JS)
extern "C" void wasmClipboardRefresh();                 // host.cpp (EM_JS)

struct WasmGlobal { SIZE_T size; alignas(8) unsigned char data[1]; };

static inline HGLOBAL GlobalAlloc(UINT, SIZE_T size) {
    auto* g = static_cast<WasmGlobal*>(std::calloc(1, sizeof(WasmGlobal) + size));
    if (g) g->size = size;
    return g;
}
static inline LPVOID GlobalLock(HGLOBAL h) { return h ? static_cast<WasmGlobal*>(h)->data : nullptr; }
static inline BOOL GlobalUnlock(HGLOBAL) { return FALSE; }   // FALSE: no lock left, as Windows answers
static inline SIZE_T GlobalSize(HGLOBAL h) { return h ? static_cast<WasmGlobal*>(h)->size : 0; }
static inline HGLOBAL GlobalFree(HGLOBAL h) { std::free(h); return nullptr; }

// The clipboard's text, as UTF-8, and the handles last given out for it.
inline std::string wasmClipText;
inline HGLOBAL wasmClipHandle[2] = {nullptr, nullptr};   // CF_UNICODETEXT, CF_TEXT

static inline void wasmClipDropHandles() {
    for (HGLOBAL& h : wasmClipHandle) { GlobalFree(h); h = nullptr; }
}

static inline BOOL OpenClipboard(HWND) { return TRUE; }
static inline BOOL CloseClipboard() { return TRUE; }
static inline BOOL EmptyClipboard() {
    wasmClipText.clear();
    wasmClipDropHandles();
    return TRUE;
}

// The clipboard's own conversions: UTF-8 for the browser, through the shim's
// MultiByteToWideChar/WideCharToMultiByte (windows.h, above this include).
static inline std::string wasmWideToUtf8(const wchar_t* w, size_t maxChars) {
    size_t len = 0;
    while (len < maxChars && w[len] != L'\0') ++len;
    std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, w, static_cast<int>(len), nullptr, 0, nullptr, nullptr)), '\0');
    if (!out.empty()) WideCharToMultiByte(CP_UTF8, 0, w, static_cast<int>(len), &out[0], static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}
static inline std::wstring wasmUtf8ToWide(const std::string& s) {
    std::wstring out(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    if (!out.empty()) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], static_cast<int>(out.size()));
    return out;
}

static inline HANDLE GetClipboardData(UINT format) {
    wasmClipboardRefresh();   // for the next read: see the header
    if (wasmClipText.empty() || (format != CF_UNICODETEXT && format != CF_TEXT)) return nullptr;
    const int slot = format == CF_TEXT ? 1 : 0;
    if (!wasmClipHandle[slot]) {
        const std::wstring wide = wasmUtf8ToWide(wasmClipText);
        if (slot == 0) {
            wasmClipHandle[0] = GlobalAlloc(0, (wide.size() + 1) * sizeof(wchar_t));
            if (wasmClipHandle[0]) std::memcpy(GlobalLock(wasmClipHandle[0]), wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
        } else {
            // CF_TEXT is the system code page, CP1252 as on a western Windows.
            const int n = WideCharToMultiByte(1252, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
            wasmClipHandle[1] = GlobalAlloc(0, static_cast<SIZE_T>(n) + 1);
            if (wasmClipHandle[1] && n > 0)
                WideCharToMultiByte(1252, 0, wide.c_str(), static_cast<int>(wide.size()), static_cast<char*>(GlobalLock(wasmClipHandle[1])), n, nullptr, nullptr);
        }
    }
    return wasmClipHandle[slot];
}

static inline HANDLE SetClipboardData(UINT format, HANDLE mem) {
    if (format != CF_UNICODETEXT || !mem) return nullptr;
    wasmClipDropHandles();
    wasmClipText = wasmWideToUtf8(static_cast<const wchar_t*>(GlobalLock(mem)), GlobalSize(mem) / sizeof(wchar_t));
    wasmClipHandle[0] = mem;   // the clipboard owns it now, as on Windows
    wasmClipboardWrite(wasmClipText.c_str());
    return mem;
}

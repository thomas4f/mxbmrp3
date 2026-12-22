// ============================================================================
// wasm/shim/win_shell.h
// ShellExecuteA for the browser build: an https:// link (the settings panel's
// About and More links) opens in a new browser tab, through wasmOpenUrl in
// host.cpp, and so does a written .html page (Brapped's), its bytes handed to
// wasmOpenHtml, which opens them as a page of their own. Anything else - a
// folder, the web overlay's localhost address, which nothing serves here -
// fails as a missing file would.
//
// Why not a stub: a link that does nothing on a click reads as a broken
// button. The browser opens a tab only from a recent click (its pop-up rule),
// which a link always is.
// Included by windows.h after its types; C++ only, like the rest of the shim.
// ============================================================================
#pragma once

#include <cstdio>
#include <vector>

extern "C" void wasmOpenUrl(const char* url);                 // host.cpp (EM_JS)
extern "C" void wasmOpenHtml(const unsigned char* data, int size);   // host.cpp (EM_JS)

static inline bool wasmOpenHtmlFile(LPCSTR file) {
    const size_t len = std::strlen(file);
    if (len < 5 || std::strcmp(file + len - 5, ".html") != 0) return false;
    FILE* f = std::fopen(file, "rb");
    if (!f) return false;
    std::vector<unsigned char> bytes;
    unsigned char chunk[65536];
    for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;) bytes.insert(bytes.end(), chunk, chunk + n);
    std::fclose(f);
    if (bytes.empty()) return false;
    wasmOpenHtml(bytes.data(), static_cast<int>(bytes.size()));
    return true;
}

static inline HINSTANCE ShellExecuteA(HWND, LPCSTR, LPCSTR file, LPCSTR, LPCSTR, int) {
    if (file && std::strncmp(file, "https://", 8) == 0) {
        wasmOpenUrl(file);
        return reinterpret_cast<HINSTANCE>(static_cast<uintptr_t>(33));   // > 32: done
    }
    if (file && wasmOpenHtmlFile(file)) return reinterpret_cast<HINSTANCE>(static_cast<uintptr_t>(33));
    return reinterpret_cast<HINSTANCE>(static_cast<uintptr_t>(2));        // ERROR_FILE_NOT_FOUND
}

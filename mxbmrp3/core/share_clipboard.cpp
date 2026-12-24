// ============================================================================
// core/share_clipboard.cpp
// See share_clipboard.h.
// ============================================================================
#include "share_clipboard.h"

#include <cstring>
#include <string>
#include <vector>

#include <windows.h>

namespace {

constexpr UINT kCodePage = 1252;

#if defined(MXBMRP3_TEST_BUILD)
bool g_useTest = false;
std::string g_test;
#endif

}  // namespace

namespace ShareClipboard {

bool readText(std::string& out, size_t maxBytes) {
    out.clear();
#if defined(MXBMRP3_TEST_BUILD)
    if (g_useTest) {
        out = g_test.substr(0, maxBytes + 1);
        return !out.empty();
    }
#endif
    if (!OpenClipboard(nullptr)) return false;
    bool ok = false;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* wide = static_cast<const wchar_t*>(GlobalLock(data))) {
            // Bounded by the handle's size, not by trusting a terminator.
            const size_t bytes = GlobalSize(data);
            size_t len = 0;
            const size_t maxChars = bytes / sizeof(wchar_t);
            while (len < maxChars && wide[len] != L'\0' && len <= maxBytes) ++len;
            if (len > 0) {
                const int n = WideCharToMultiByte(kCodePage, 0, wide, static_cast<int>(len), nullptr, 0, "?", nullptr);
                if (n > 0) {
                    out.resize(static_cast<size_t>(n));
                    WideCharToMultiByte(kCodePage, 0, wide, static_cast<int>(len), &out[0], n, "?", nullptr);
                    ok = true;
                }
            }
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return ok;
}

bool writeText(const std::string& text) {
#if defined(MXBMRP3_TEST_BUILD)
    if (g_useTest) {
        g_test = text;
        return true;
    }
#endif
    const int n = MultiByteToWideChar(kCodePage, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (n < 0) return false;
    // CRLF on the clipboard: Notepad and the forum boxes it is pasted into want it.
    std::vector<wchar_t> wide(static_cast<size_t>(n));
    if (n > 0) MultiByteToWideChar(kCodePage, 0, text.c_str(), static_cast<int>(text.size()), wide.data(), n);
    std::vector<wchar_t> crlf;
    crlf.reserve(wide.size() + wide.size() / 16 + 1);
    for (wchar_t c : wide) {
        if (c == L'\n') crlf.push_back(L'\r');
        crlf.push_back(c);
    }
    crlf.push_back(L'\0');

    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, crlf.size() * sizeof(wchar_t));
    if (!mem) return false;
    void* dst = GlobalLock(mem);
    if (!dst) {
        GlobalFree(mem);
        return false;
    }
    memcpy(dst, crlf.data(), crlf.size() * sizeof(wchar_t));
    GlobalUnlock(mem);

    if (!OpenClipboard(nullptr)) {
        GlobalFree(mem);
        return false;
    }
    EmptyClipboard();
    const bool ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
    CloseClipboard();
    if (!ok) GlobalFree(mem);   // on success the clipboard owns it
    return ok;
}

#if defined(MXBMRP3_TEST_BUILD)
void setTestClipboard(bool use, const std::string& text) {
    g_useTest = use;
    g_test = text;
}
const std::string& testClipboard() { return g_test; }
#endif

}  // namespace ShareClipboard

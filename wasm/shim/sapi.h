// wasm/shim/sapi.h: SAPI for the browser build. The voice object speaks
// through the browser's own (Web Speech, wasmSpeak in host.cpp); there are no
// voice tokens, so the spotter lists none and speaks in the system default,
// as on a machine with one voice.
#pragma once
#include <windows.h>
#include <string>
typedef DWORD LCID;
#define SPF_ASYNC 1
#define SPF_PURGEBEFORESPEAK 2
#define SPF_IS_XML 8
#define SPF_IS_NOT_XML 16
#define SPCAT_VOICES L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices"
struct IUnknown { virtual ULONG Release() { return 0; } virtual ~IUnknown() {} };
struct ISpDataKey : IUnknown { HRESULT GetStringValue(LPCWSTR, LPWSTR* v) { *v = nullptr; return E_FAIL; } HRESULT OpenKey(LPCWSTR, ISpDataKey** k) { *k = nullptr; return E_FAIL; } };
struct ISpObjectToken : ISpDataKey {};
struct IEnumSpObjectTokens : IUnknown { HRESULT Next(ULONG, ISpObjectToken** t, ULONG*) { *t = nullptr; return S_FALSE; } };
struct ISpObjectTokenCategory : ISpDataKey { HRESULT SetId(LPCWSTR, BOOL) { return E_FAIL; } HRESULT EnumTokens(LPCWSTR, LPCWSTR, IEnumSpObjectTokens** e) { *e = nullptr; return E_FAIL; } };
extern "C" void wasmSpeak(const char* utf8, int rate, int volume);   // host.cpp (EM_JS); null = stop
struct ISpVoice : IUnknown {
    ULONG Release() override { delete this; return 0; }
    HRESULT SetVoice(ISpObjectToken*) { return E_FAIL; }   // no tokens exist to pass
    // Never waits: the browser queues what it is given, and the page's one
    // thread must not stop for a sentence. So WaitUntilDone is always done.
    HRESULT Speak(LPCWSTR text, DWORD flags, ULONG* stream) {
        if (stream) *stream = 0;
        if (flags & SPF_PURGEBEFORESPEAK) wasmSpeak(nullptr, 0, 0);
        if (text && *text) {
            const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
            if (n <= 1) return E_FAIL;
            std::string utf8(static_cast<size_t>(n), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text, -1, &utf8[0], n, nullptr, nullptr);
            wasmSpeak(utf8.c_str(), m_rate, m_volume);
        }
        return S_OK;
    }
    HRESULT WaitUntilDone(ULONG) { return S_OK; }
    HRESULT SetRate(LONG rate) { m_rate = static_cast<int>(rate); return S_OK; }
    HRESULT SetVolume(USHORT volume) { m_volume = volume; return S_OK; }
private:
    int m_rate = 0;       // SAPI's -10..10
    int m_volume = 100;   // 0..100
};

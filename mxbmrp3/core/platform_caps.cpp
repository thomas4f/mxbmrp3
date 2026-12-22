// ============================================================================
// core/platform_caps.cpp
// The probes behind PlatformCaps::has(); what each one asks is in the header.
// ============================================================================
#include "platform_caps.h"

#include <winsock2.h>
#include <windows.h>
#include <mmsystem.h>
#include <psapi.h>     // K32GetProcessMemoryInfo
#include <winhttp.h>

#include "xinput_reader.h"

#include <chrono>
#include <cstdint>

#ifdef _MSC_VER
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "ws2_32.lib")
#endif

namespace PlatformCaps {

namespace {

constexpr int COUNT = static_cast<int>(Cap::COUNT);

// -1 = not asked yet; 0/1 = the answer. Game thread only (the menu asks).
int8_t s_known[COUNT] = { -1, -1, -1, -1, -1, -1, -1 };
#if defined(MXBMRP3_TEST_BUILD)
int8_t s_forced[COUNT] = { -1, -1, -1, -1, -1, -1, -1 };
#endif
static_assert(sizeof(s_known) == COUNT, "one remembered answer per Cap");

bool probeInternet() {
    // A session only: no connection is opened, nothing is sent.
    HINTERNET session = WinHttpOpen(L"mxbmrp3-probe", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpCloseHandle(session);
    return true;
}

bool probeLocalServer() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    WSACleanup();   // counted: the web server's own WSAStartup is unaffected
    return true;
}

bool probeWindows() { return GetSystemMetrics(SM_CMONITORS) > 0; }

bool probeOpenGl() { return GetModuleHandleA("opengl32.dll") != nullptr; }

bool probeSound() { return waveOutGetNumDevs() > 0; }

bool probeProcessMemory() {
    PROCESS_MEMORY_COUNTERS pmc = {};
    pmc.cb = sizeof(pmc);
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)) != FALSE;
}

bool probe(Cap cap) {
    switch (cap) {
        case Cap::Internet:      return probeInternet();
        case Cap::LocalServer:   return probeLocalServer();
        case Cap::Windows:       return probeWindows();
        case Cap::OpenGl:        return probeOpenGl();
        case Cap::Sound:         return probeSound();
        case Cap::ProcessMemory: return probeProcessMemory();
        case Cap::Controllers:   return XInputReader::getInstance().ioRunning();
        case Cap::COUNT:         break;
    }
    return false;
}

}  // namespace

bool has(Cap cap) {
    const int i = static_cast<int>(cap);
    if (i < 0 || i >= COUNT) return false;
#if defined(MXBMRP3_TEST_BUILD)
    if (s_forced[i] >= 0) return s_forced[i] != 0;
#endif
    // OpenGl and Controllers are asked every time and Sound at most once a second (see the
    // header); the rest are remembered.
    if (cap == Cap::OpenGl || cap == Cap::Controllers) return probe(cap);
    if (cap == Cap::Sound) {
        using Clock = std::chrono::steady_clock;
        static Clock::time_point s_soundAsked;
        const Clock::time_point now = Clock::now();
        if (s_known[i] < 0 || now - s_soundAsked >= std::chrono::seconds(1)) {
            s_known[i] = probe(cap) ? 1 : 0;
            s_soundAsked = now;
        }
        return s_known[i] != 0;
    }
    if (s_known[i] < 0) s_known[i] = probe(cap) ? 1 : 0;
    return s_known[i] != 0;
}

#if defined(MXBMRP3_TEST_BUILD)
void testOverride(Cap cap, int state) {
    const int i = static_cast<int>(cap);
    if (i < 0 || i >= COUNT) return;
    s_forced[i] = static_cast<int8_t>(state < 0 ? -1 : (state != 0 ? 1 : 0));
    s_known[i] = -1;
}
#endif

}  // namespace PlatformCaps

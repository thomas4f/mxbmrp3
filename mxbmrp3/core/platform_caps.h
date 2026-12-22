// ============================================================================
// core/platform_caps.h
// WHAT THIS MACHINE CAN DO: the facilities a feature needs from Windows before
// it can run at all, each asked of Windows itself.
//
// A settings row whose feature cannot run here draws DISABLED, with N/A as its
// value -- the shape the Steam row has always had when the game runs without
// Steam (settings_tab_general.cpp). Greyed rather than hidden, on purpose: the
// player sees that the feature exists and that this machine is what stops it.
//
// WHY ASK WINDOWS AND NOT "WHERE AM I". There is no "running in a browser"
// flag anywhere in the plugin. The browser build (wasm/) answers these calls
// the way a machine without the facility would, so the same rows grey there
// for the same reason they would on a PC without a sound device or with a
// broken WinHTTP. One path, every environment.
//
// Each probe is one Windows call, made when a settings tab or the Performance
// HUD REBUILDS (never at load, never in a frame that rebuilds nothing) and
// remembered, except where noted: what it reports does not change while the
// game runs. Game thread only (the menu's).
//
//   Internet       WinHttpOpen gives a session: update checks, records, stream chat.
//   LocalServer    WSAStartup succeeds: the web server can listen.
//   Windows        Windows reports a monitor: the companion window can open.
//   OpenGl         opengl32.dll is resident: the game draws with GL, so Direct
//                  GL has something to join. ASKED EVERY TIME (GetModuleHandle
//                  is a lookup, and a GL layer may load late).
//   Sound          waveOut has a device: spoken callouts can play. RE-ASKED AT
//                  MOST ONCE A SECOND: a headset or Bluetooth speaker can arrive
//                  after launch, and a "no" kept for the session would grey a
//                  working row until restart; the second's cap keeps winmm off a
//                  rebuild storm (a slider drag rebuilds the tab every frame).
//                  The FIRST ask may load the audio driver stack (winmm), once,
//                  when the Spotter tab first opens: a menu, not the track.
//   ProcessMemory  GetProcessMemoryInfo answers: the Performance HUD's memory rows.
//   Controllers    the XInput reader's thread runs (XInputReader::ioRunning): the
//                  Controller row and the rumble switches. Not "a pad is plugged
//                  in" - Windows always has XInput, so this greys nothing there
//                  unless the OS refused the thread. ASKED EVERY TIME (an atomic).
// ============================================================================
#pragma once

namespace PlatformCaps {

enum class Cap : int {
    Internet = 0,
    LocalServer,
    Windows,
    OpenGl,
    Sound,
    ProcessMemory,
    Controllers,
    COUNT
};

// True when this machine can do it.
bool has(Cap cap);

#if defined(MXBMRP3_TEST_BUILD)
// Tests: force a probe's answer (0 or 1), or -1 to ask Windows again.
void testOverride(Cap cap, int state);
#endif

}  // namespace PlatformCaps

// ============================================================================
// diagnostics/window_watch.cpp
// Reads the game window's facts and logs them when they change. See
// window_watch.h.
// ============================================================================
#include "window_watch.h"

#include "logger.h"

#include <windows.h>

#include <atomic>

namespace WindowWatch {

namespace {

std::atomic<void*> s_gameWindow{ nullptr };

// The worker's alone (the test hook's in the harness, where the worker is off).
Facts s_last;
bool s_logged = false;

bool readFacts(HWND window, Facts& out) {
    if (!window || !IsWindow(window)) return false;
    Facts f;
    f.minimised = IsIconic(window) != 0;

    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    const LONG_PTR exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
    f.border = (style & WS_CAPTION) == WS_CAPTION || (style & WS_THICKFRAME) != 0;
    f.topmost = (exStyle & WS_EX_TOPMOST) != 0;

    RECT rect{};
    if (!GetWindowRect(window, &rect)) return false;
    f.width = rect.right - rect.left;
    f.height = rect.bottom - rect.top;

    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (monitor && GetMonitorInfoW(monitor, &info)) {
        const RECT& m = info.rcMonitor;
        f.monitorWidth = m.right - m.left;
        f.monitorHeight = m.bottom - m.top;
        f.coversMonitor = rect.left <= m.left && rect.top <= m.top &&
                          rect.right >= m.right && rect.bottom >= m.bottom;
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) {
            f.modeWidth = static_cast<int>(mode.dmPelsWidth);
            f.modeHeight = static_cast<int>(mode.dmPelsHeight);
        }
        DEVMODEW desktop{};
        desktop.dmSize = sizeof(desktop);
        if (EnumDisplaySettingsW(info.szDevice, ENUM_REGISTRY_SETTINGS, &desktop)) {
            f.desktopWidth = static_cast<int>(desktop.dmPelsWidth);
            f.desktopHeight = static_cast<int>(desktop.dmPelsHeight);
        }
    }
    out = f;
    return true;
}

}  // namespace

void setGameWindow(void* hwnd) {
    s_gameWindow.store(hwnd, std::memory_order_release);
}

void check(void* hwnd) {
    Facts now;
    if (!readFacts(static_cast<HWND>(hwnd), now)) return;
    if (s_logged && same(now, s_last)) return;
    char text[256];
    DEBUG_INFO_F("%s: %s", s_logged ? "Game window changed" : "Game window",
                 describe(now, text, sizeof(text)));
    s_last = now;
    s_logged = true;
}

void tick() {
    check(s_gameWindow.load(std::memory_order_acquire));
}

}  // namespace WindowWatch

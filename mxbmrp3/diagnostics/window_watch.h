// ============================================================================
// diagnostics/window_watch.h
// One log line saying how the game's window sits on its monitor, and one more
// each time that changes:
//
//   Game window: 1920x1080 on a 1920x1080 monitor, covers it, no border, topmost; display mode 1920x1080, the desktop's
//   Game window changed: minimised; display mode 1920x1080, the desktop's
//
// WHY. A player's log showed the game's memory start climbing 1.4 GB a second
// within a second of the game losing focus, and nothing in the log said what
// the window did at that alt-tab: whether the game runs windowed, borderless
// or fullscreen, and whether it minimised or the screen mode switched back.
// That had to be asked for and tested by hand.
//
// FACTS, NOT A LABEL. Windows has no flag that says "exclusive fullscreen" for
// an OpenGL game, and fullscreen optimizations blur it with borderless. So the
// line states what can be read for certain (size against the monitor, border,
// topmost, minimised, the display mode against the desktop's own) and leaves
// the name to the reader.
//
// WHERE IT RUNS. tick() is called by the disk writer's worker, the plugin's one
// tick that also runs in menus and while the game is not drawing (about once a
// second, beside MemoryWatch::tick). So a change is in the log within about a
// second, even when the game thread is parked behind another window. The game
// thread only hands over the window it already found (setGameWindow, an
// atomic). The last facts are the worker's alone.
//
// Read-only: documented Windows calls about a window of our own process and
// the monitor it is on. Nothing of the game's memory is read, nothing is
// hooked, nothing is changed. docs/what-it-does.md lists it.
//
// Evaluated instead: nothing off the shelf reports this from inside a plugin;
// the alternative was asking each player, which is what this replaces.
// ============================================================================
#pragma once

#include <cstddef>
#include <cstdio>

namespace WindowWatch {

// What the line states. All plain values, so a tick compares without allocating.
struct Facts {
    bool minimised = false;
    bool border = false;         // a caption or a sizing frame
    bool topmost = false;
    bool coversMonitor = false;  // the window's rectangle holds the monitor's
    int width = 0;               // the window, outer size
    int height = 0;
    int monitorWidth = 0;        // the monitor the window is on
    int monitorHeight = 0;
    int modeWidth = 0;           // that monitor's display mode now; 0 = unknown
    int modeHeight = 0;
    int desktopWidth = 0;        // and the mode the desktop is set to; 0 = unknown
    int desktopHeight = 0;
};

inline bool same(const Facts& a, const Facts& b) {
    // A minimised window's size is Windows' parking spot, not a fact about it.
    if (a.minimised != b.minimised) return false;
    if (a.modeWidth != b.modeWidth || a.modeHeight != b.modeHeight ||
        a.desktopWidth != b.desktopWidth || a.desktopHeight != b.desktopHeight) {
        return false;
    }
    if (a.minimised) return true;
    return a.border == b.border && a.topmost == b.topmost && a.coversMonitor == b.coversMonitor &&
           a.width == b.width && a.height == b.height &&
           a.monitorWidth == b.monitorWidth && a.monitorHeight == b.monitorHeight;
}

// The text after "Game window: ". Returns `out`.
inline const char* describe(const Facts& f, char* out, size_t outSize) {
    char mode[96];
    if (f.modeWidth <= 0 || f.modeHeight <= 0) {
        snprintf(mode, sizeof(mode), "display mode unknown");
    } else if (f.desktopWidth <= 0 || f.desktopHeight <= 0) {
        snprintf(mode, sizeof(mode), "display mode %dx%d", f.modeWidth, f.modeHeight);
    } else if (f.modeWidth == f.desktopWidth && f.modeHeight == f.desktopHeight) {
        snprintf(mode, sizeof(mode), "display mode %dx%d, the desktop's", f.modeWidth, f.modeHeight);
    } else {
        snprintf(mode, sizeof(mode), "display mode %dx%d, not the desktop's %dx%d",
                 f.modeWidth, f.modeHeight, f.desktopWidth, f.desktopHeight);
    }
    if (f.minimised) {
        snprintf(out, outSize, "minimised; %s", mode);
    } else {
        snprintf(out, outSize, "%dx%d on a %dx%d monitor, %s, %s%s; %s",
                 f.width, f.height, f.monitorWidth, f.monitorHeight,
                 f.coversMonitor ? "covers it" : "does not cover it",
                 f.border ? "border" : "no border",
                 f.topmost ? ", topmost" : "", mode);
    }
    return out;
}

// Game thread: the game's window, once found (null = none). Only stores it.
void setGameWindow(void* hwnd);

// The worker's tick: reads the window's facts and logs them the first time and
// whenever they differ from the last line's.
void tick();

// The same for a given window, now. tick() calls it; so does the test hook,
// because the worker is off in the harness.
void check(void* hwnd);

}  // namespace WindowWatch

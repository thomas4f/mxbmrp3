// ============================================================================
// tests/unit/test_window_watch.cpp
// The log's "Game window" line (diagnostics/window_watch.h): what it says for
// a set of window facts, and which differences count as a change.
//
// The wording is pinned because support reads it: a player's memory started
// climbing the second the game lost focus, and the log could not say what the
// window did then. The line states facts (covers the monitor, border,
// topmost, minimised, display mode against the desktop's) and no mode name,
// because Windows gives none that can be trusted for an OpenGL game.
// Reading the facts from a real window is environment_report_test.cpp's.
// ============================================================================
#include "doctest.h"

#include "../../mxbmrp3/diagnostics/window_watch.h"

#include <string>

namespace {
std::string text(const WindowWatch::Facts& f) {
    char buf[256];
    return WindowWatch::describe(f, buf, sizeof(buf));
}
WindowWatch::Facts fullscreen() {
    WindowWatch::Facts f;
    f.width = 1920; f.height = 1080;
    f.monitorWidth = 1920; f.monitorHeight = 1080;
    f.coversMonitor = true;
    f.topmost = true;
    f.modeWidth = 1920; f.modeHeight = 1080;
    f.desktopWidth = 1920; f.desktopHeight = 1080;
    return f;
}
}  // namespace

TEST_CASE("window watch: the line states the facts") {
    WindowWatch::Facts f = fullscreen();
    CHECK(text(f) == "1920x1080 on a 1920x1080 monitor, covers it, no border, topmost; "
                     "display mode 1920x1080, the desktop's");

    // A window with a title bar on a larger monitor.
    f = fullscreen();
    f.width = 1296; f.height = 759;
    f.monitorWidth = 3440; f.monitorHeight = 1440;
    f.coversMonitor = false; f.border = true; f.topmost = false;
    f.modeWidth = f.desktopWidth = 3440; f.modeHeight = f.desktopHeight = 1440;
    CHECK(text(f) == "1296x759 on a 3440x1440 monitor, does not cover it, border; "
                     "display mode 3440x1440, the desktop's");

    // The game switched the screen's mode.
    f = fullscreen();
    f.width = f.monitorWidth = f.modeWidth = 1280;
    f.height = f.monitorHeight = f.modeHeight = 720;
    CHECK(text(f) == "1280x720 on a 1280x720 monitor, covers it, no border, topmost; "
                     "display mode 1280x720, not the desktop's 1920x1080");

    // Minimised: the size Windows parks it at says nothing, so it is left out.
    f = fullscreen();
    f.minimised = true;
    f.width = 160; f.height = 28;
    CHECK(text(f) == "minimised; display mode 1920x1080, the desktop's");

    // Windows gave no mode, or no desktop mode.
    f = fullscreen();
    f.desktopWidth = f.desktopHeight = 0;
    CHECK(text(f).find("; display mode 1920x1080") == text(f).size() - 24);
    f.modeWidth = f.modeHeight = 0;
    CHECK(text(f).find("; display mode unknown") != std::string::npos);
}

TEST_CASE("window watch: what counts as a change") {
    const WindowWatch::Facts base = fullscreen();
    CHECK(WindowWatch::same(base, base));

    WindowWatch::Facts f = base;
    f.minimised = true;
    CHECK_FALSE(WindowWatch::same(base, f));
    f = base; f.border = true;
    CHECK_FALSE(WindowWatch::same(base, f));
    f = base; f.topmost = false;
    CHECK_FALSE(WindowWatch::same(base, f));
    f = base; f.coversMonitor = false;
    CHECK_FALSE(WindowWatch::same(base, f));
    f = base; f.width = 1280;
    CHECK_FALSE(WindowWatch::same(base, f));
    f = base; f.monitorHeight = 1440;
    CHECK_FALSE(WindowWatch::same(base, f));
    f = base; f.modeWidth = 1280;
    CHECK_FALSE(WindowWatch::same(base, f));
    f = base; f.desktopHeight = 1440;
    CHECK_FALSE(WindowWatch::same(base, f));

    // While minimised, the parked size and the styles are not facts: a second
    // minimised reading with another size is the same line, so it is not logged.
    WindowWatch::Facts a = base, b = base;
    a.minimised = b.minimised = true;
    b.width = 160; b.height = 28; b.coversMonitor = false; b.topmost = false;
    CHECK(WindowWatch::same(a, b));
    // But a display-mode switch while minimised is.
    b.modeWidth = 1280;
    CHECK_FALSE(WindowWatch::same(a, b));
}

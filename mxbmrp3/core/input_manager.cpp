// ============================================================================
// core/input_manager.cpp
// Manages keyboard, mouse, and XInput controller input state
// ============================================================================
#include "input_manager.h"
#include <windows.h>
#include "ui_viewport.h"
#include "cursor_idle.h"
#include "../diagnostics/logger.h"

// ui_viewport.h is deliberately too pure to include plugin_constants.h (that
// header's include graph is heavy), so it spells 16:9 as integers; this ties
// the two spellings together at compile time.
static_assert(static_cast<float>(UiViewport::kAspectW) / UiViewport::kAspectH
                  == PluginConstants::UI_ASPECT_RATIO,
              "UiViewport's integer aspect must match PluginConstants::UI_ASPECT_RATIO");
#include "../diagnostics/timer.h"
#include "../diagnostics/window_watch.h"
#include "../core/hud_manager.h"
#include "../core/ui_config.h"
#include "../core/companion_window.h"
#include "../core/html_ui_bridge.h"
#include "../hud/breakout_hud.h"
#include "../hud/toggle_strip_widget.h"
#include <windows.h>

InputManager& InputManager::getInstance() {
    static InputManager instance;
    return instance;
}

void InputManager::initialize() {
    if (m_bInitialized) return;

    m_gameWindow = nullptr;
    m_processId = GetCurrentProcessId();  // Cache once - never changes
    m_windowWidth = 0;
    m_windowHeight = 0;
    m_bCursorEnabled = false;
    m_bKeyboardFocus = false;
    m_bWasCursorEnabled = false;
    m_bShouldShowCursor = false;
    m_bWasCursorVisible = false;
    m_fLastMouseX = 0.0f;
    m_fLastMouseY = 0.0f;
    m_lastCursorActivity = {};
    m_framesSinceFocusLost = 0;

    m_bInitialized = true;
    DEBUG_INFO("InputManager initialized");
}

void InputManager::shutdown() {
    if (!m_bInitialized) return;

    DEBUG_INFO("InputManager shutting down");

    m_gameWindow = nullptr;
    m_processId = 0;
    m_windowWidth = 0;
    m_windowHeight = 0;
    m_bCursorEnabled = false;
    m_bKeyboardFocus = false;
    m_bWasCursorEnabled = false;
    m_bShouldShowCursor = false;
    m_bWasCursorVisible = false;
    m_fLastMouseX = 0.0f;
    m_fLastMouseY = 0.0f;
    m_lastCursorActivity = {};
    m_framesSinceFocusLost = 0;
    m_leftButton = MouseButton();
    m_rightButton = MouseButton();

    m_bInitialized = false;
    DEBUG_INFO("InputManager shutdown complete");
}

void InputManager::updateFrame() {
    if (!m_bInitialized) return;

    // Step 1: Store previous button and key states
    m_leftButton.wasPressed = m_leftButton.isPressed;
    m_rightButton.wasPressed = m_rightButton.isPressed;
    m_f1Key.wasPressed = m_f1Key.isPressed;
    m_f2Key.wasPressed = m_f2Key.isPressed;
    m_f3Key.wasPressed = m_f3Key.isPressed;
    m_f4Key.wasPressed = m_f4Key.isPressed;
    m_f5Key.wasPressed = m_f5Key.isPressed;
    m_f6Key.wasPressed = m_f6Key.isPressed;
    m_f7Key.wasPressed = m_f7Key.isPressed;
    m_f8Key.wasPressed = m_f8Key.isPressed;
    m_f9Key.wasPressed = m_f9Key.isPressed;
    m_oem3Key.wasPressed = m_oem3Key.isPressed;
    m_oem5Key.wasPressed = m_oem5Key.isPressed;
    m_keyUnderEsc.wasPressed = m_keyUnderEsc.isPressed;

#ifdef MXBMRP3_TEST_BUILD
    // The injected mouse (testInjectMouse): the frame's state is what the test
    // said, nothing is polled, and the window bookkeeping below is skipped.
    if (m_testMouseOn) {
        m_bCursorEnabled = true;
        m_bWasCursorEnabled = true;
        m_bShouldShowCursor = !CursorIdle::hides(m_testCursorIdle ? CursorIdle::HIDE_MS : 0, isCursorHeld());
        m_cursorPosition.x = m_testMouseX;
        m_cursorPosition.y = m_testMouseY;
        m_cursorPosition.isValid = true;
        m_leftButton.isPressed = (m_testButtons & 1) != 0;
        m_rightButton.isPressed = (m_testButtons & 2) != 0;
        // A pinned surface holds here too, or the injected mouse would drop the
        // settings menu back to the game surface (companion_demo's "hover").
        if (m_testForceSurface >= 0)
            m_activeSurface = m_testForceSurface ? Surface::Companion : Surface::Game;
        // The keyboard still reads beside it, under a forced focus only (the
        // browser build types this way); without one it stays shut, as before.
        if (m_testFocus >= 0) {
            m_bKeyboardFocus = m_testFocus == 1;
            updateKeyboardKeys();
        }
        return;
    }
#endif

    // Step 2: Check if cursor should be enabled (game is foreground - always enabled)
    updateCursorEnabled();
#ifdef MXBMRP3_TEST_BUILD
    if (m_testFocus >= 0) {
        m_bCursorEnabled = m_testFocus != 0;
        m_bKeyboardFocus = m_testFocus == 1;
    }
#endif
    // HTML-UI's own interface has the input (its chat, its plugin window, a key
    // being bound there): those presses are for it, as another program's would
    // be, so no hotkey of ours fires on them. Pinned by html_ui_test.cpp.
    if (m_bKeyboardFocus && HtmlUiBridge::hasInput()) m_bKeyboardFocus = false;

    // Step 3: Refresh window information when cursor is first enabled
    if (m_bCursorEnabled && !m_bWasCursorEnabled) {
        refreshWindowInformation();

        // Validate all HUD positions to ensure they fit within current window bounds
        HudManager::getInstance().validateAllHudPositions();
    }

    // Step 4: Update input state only if cursor is enabled
    if (m_bCursorEnabled) {
        updateMouseButtons();
        updateKeyboardKeys();
        updateCursorPosition();
        updateCursorVisibility();  // Track mouse movement for auto-hide
    }
    else {
        // Clear current button and key states but keep previous states for edge detection
        m_leftButton.isPressed = false;
        m_rightButton.isPressed = false;
        m_f1Key.isPressed = false;
        m_f2Key.isPressed = false;
        m_f3Key.isPressed = false;
        m_f4Key.isPressed = false;
        m_f5Key.isPressed = false;
        m_f6Key.isPressed = false;
        m_f7Key.isPressed = false;
        m_f8Key.isPressed = false;
        m_f9Key.isPressed = false;
        m_oem3Key.isPressed = false;
        m_oem5Key.isPressed = false;
        m_keyUnderEsc.isPressed = false;
        m_cursorPosition.isValid = false;
        m_bShouldShowCursor = false;
    }

    // Step 5: Refresh window information when cursor becomes visible after being hidden
    // This catches window resizes that happen while the game is running
    // Only do this when the actual game window is focused (not console or dialogs)
    if (m_bShouldShowCursor && !m_bWasCursorVisible && GetForegroundWindow() == m_gameWindow) {
        refreshWindowInformation();

        // Validate all HUD positions to ensure they fit within current window bounds
        HudManager::getInstance().validateAllHudPositions();
    }

    // Step 6: Track cursor enable/disable and visibility transitions
    m_bWasCursorEnabled = m_bCursorEnabled;
    m_bWasCursorVisible = m_bShouldShowCursor;
}

void InputManager::updateCursorEnabled() {
    // Cursor is enabled when a window belonging to our process is foreground
    // This is more robust than hardcoding the window title "MX Bikes"

    HWND foreground = GetForegroundWindow();
    m_bKeyboardFocus = false;   // set below only while one of our windows is in front
    if (!foreground) {
        // No foreground window - apply debouncing before disabling
        m_framesSinceFocusLost++;
        if (m_framesSinceFocusLost >= FOCUS_DEBOUNCE_FRAMES) {
            if (m_bCursorEnabled) {
                DEBUG_INFO("Cursor disabled: no foreground window");
            }
            m_bCursorEnabled = false;
        }
        return;
    }

    // Check if the foreground window belongs to our process
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(foreground, &foregroundPid);

    if (foregroundPid == m_processId) {
        // Foreground window is ours - enable cursor
        if (!m_bCursorEnabled) {
            DEBUG_INFO_F("Cursor enabled: process window focused (HWND=%p, PID=%lu)",
                         static_cast<void*>(foreground), foregroundPid);
        }
        m_framesSinceFocusLost = 0;
        m_bCursorEnabled = true;
        m_bKeyboardFocus = true;

        // Which of our surfaces is the user on? Follow the MOUSE (the window under
        // the cursor), not keyboard focus: HUD editing is mouse-driven and the game
        // commonly keeps foreground while the cursor is over the companion window on
        // a second monitor. The cursor maps into this window, so drag/click/pointer
        // all target it. Falls back to the foreground window when the cursor isn't
        // over one of our windows (between monitors / over another app).
        //
        // Single-window fast path: with the companion closed there is only ONE surface,
        // so skip the per-frame WindowFromPoint hit-test entirely — the game window is
        // always the active surface. (The companion is the only thing a second surface
        // can be; no need to probe when it can't exist.)
        HWND surfaceWin = foreground;
        bool isCompanion = false;
        if (CompanionWindow::getInstance().isEnabled()) {
            surfaceWin = surfaceWindowUnderCursor(foreground);
            isCompanion = CompanionWindow::isCompanionHwnd(surfaceWin);
        }
        m_activeWindow = surfaceWin;
        m_activeSurface = isCompanion ? Surface::Companion : Surface::Game;

        // Only update the cached GAME window if the actual game window is foreground —
        // never the companion (separate surface), and skip the console/small dialogs.
        bool foregroundIsCompanion = CompanionWindow::isCompanionHwnd(foreground);
        if (!foregroundIsCompanion && m_gameWindow != foreground) {
            // Skip console window (debug builds)
            HWND consoleWindow = GetConsoleWindow();
            if (foreground == consoleWindow) {
                // Console is focused - keep using existing game window (don't log every frame)
                return;
            }

            RECT rect;
            if (GetClientRect(foreground, &rect)) {
                int w = rect.right - rect.left;
                int h = rect.bottom - rect.top;
                // Accept if window is reasonably large (likely the game window)
                // or if we don't have a valid window yet
                if ((w >= 640 && h >= 480) || !m_gameWindow || !IsWindow(m_gameWindow)) {
                    m_gameWindow = foreground;
                    WindowWatch::setGameWindow(foreground);
                    DEBUG_INFO_F("Game window updated: HWND=%p, size=%dx%d",
                                 static_cast<void*>(foreground), w, h);
                }
                // Don't log small window skips every frame - too noisy
            }
        }
    }
    else {
        // Foreground window belongs to another process. The companion window is a
        // separate, deliberately never-activated surface (WS_EX_NOACTIVATE), so it can
        // never be the foreground window itself — yet it should stay usable whenever the
        // cursor is over it, regardless of who holds focus. That covers the game running
        // on one monitor with the companion on another, AND running an off-game replay
        // from a console (the console window belongs to cmd/conhost, not us, so it would
        // otherwise disable all input). The MOUSE follows the window under the
        // cursor; the keyboard stays off (m_bKeyboardFocus), as its keys go to
        // the program in front.
        HWND companionUnderCursor = CompanionWindow::getInstance().isEnabled()
            ? surfaceWindowUnderCursor(nullptr) : nullptr;
        if (companionUnderCursor && CompanionWindow::isCompanionHwnd(companionUnderCursor)) {
            m_framesSinceFocusLost = 0;
            m_bCursorEnabled = true;
            m_activeWindow = companionUnderCursor;
            m_activeSurface = Surface::Companion;
        } else {
            // Not over the companion - debounce before disabling (prevents alt-tab flicker).
            m_framesSinceFocusLost++;
            if (m_framesSinceFocusLost >= FOCUS_DEBOUNCE_FRAMES) {
                if (m_bCursorEnabled) {
                    DEBUG_INFO_F("Cursor disabled: foreign window focused (HWND=%p, PID=%lu, ours=%lu)",
                                 static_cast<void*>(foreground), foregroundPid, m_processId);
                }
                m_bCursorEnabled = false;
            }
        }
    }

#ifdef MXBMRP3_TEST_BUILD
    if (m_testForceSurface >= 0)
        m_activeSurface = m_testForceSurface ? Surface::Companion : Surface::Game;
#endif
}

HWND InputManager::surfaceWindowUnderCursor(HWND fallback) const {
    POINT p;
    if (GetCursorPos(&p)) {
        HWND w = WindowFromPoint(p);
        if (w) {
            w = GetAncestor(w, GA_ROOT);   // resolve child controls to their top-level window
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (pid == m_processId) return w;   // cursor is over one of our windows
        }
    }
    // Cursor isn't over a window of ours (e.g. between monitors, or over another app
    // while we still hold focus): return the caller's fallback (the foreground window
    // when it is ours, else null).
    return fallback;
}

void InputManager::updateCursorPosition() {
    // Map into whichever of our windows the cursor is over (game or companion). Fall
    // back to the cached game window if we somehow have no active window yet.
    HWND target = (m_activeWindow && IsWindow(m_activeWindow)) ? m_activeWindow : m_gameWindow;
    if (!target) {
        m_cursorPosition.isValid = false;
        return;
    }

    // Get cursor position in screen coordinates
    POINT screenPos;
    if (!GetCursorPos(&screenPos)) {
        m_cursorPosition.isValid = false;
        return;
    }

    // Convert to client coordinates
    POINT clientPos = screenPos;
    if (!ScreenToClient(target, &clientPos)) {
        // ScreenToClient failed - window might be invalid, refresh window info
        DEBUG_INFO("ScreenToClient failed - refreshing window information");
        refreshWindowInformation();
        m_cursorPosition.isValid = false;
        return;
    }

    // Normalize against the ACTIVE window's own client size — the game and companion
    // windows can differ. The cached m_windowWidth/Height track the game window, so
    // use them on the game path and query the companion window directly otherwise.
    int winW = m_windowWidth, winH = m_windowHeight;
    if (target != m_gameWindow) {
        RECT rc;
        if (!GetClientRect(target, &rc)) { m_cursorPosition.isValid = false; return; }
        winW = rc.right - rc.left; winH = rc.bottom - rc.top;
    }
    if (winW <= 0 || winH <= 0) {
        m_cursorPosition.isValid = false;
        return;
    }

    // Convert cursor to normalized UI coordinates against the centered 16:9 UI
    // rect — UiViewport::compute, the SAME function the companion window paints
    // with, so paint and hit-testing cannot disagree (its w/h are never 0, which
    // is the division guard the old inline copy validated by hand).
    // Note: Coordinates naturally extend beyond [0, 1] when cursor is outside UI area
    const UiViewport::Rect vp = UiViewport::compute(winW, winH);
    m_cursorPosition.x = static_cast<float>(clientPos.x - vp.x) / static_cast<float>(vp.w);
    m_cursorPosition.y = static_cast<float>(clientPos.y - vp.y) / static_cast<float>(vp.h);
    m_cursorPosition.isValid = true;
}

bool InputManager::isKeyDown(int vk) const {
    const bool mouseButton = vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON ||
                             vk == VK_XBUTTON1 || vk == VK_XBUTTON2;
    if (!(mouseButton ? m_bCursorEnabled : m_bKeyboardFocus)) return false;
#ifdef MXBMRP3_TEST_BUILD
    if (!mouseButton) ++m_testKeyReads;
    if (m_testKeysOn) return vk >= 0 && vk < 256 && m_testKeys[static_cast<size_t>(vk)];
#endif
    return (GetAsyncKeyState(vk) & 0x8000) != 0;  // banned-ok: the one key read, gated on focus above
}

void InputManager::updateMouseButtons() {
    m_leftButton.isPressed = isKeyDown(VK_LBUTTON);
    m_rightButton.isPressed = isKeyDown(VK_RBUTTON);
}

void InputManager::updateKeyboardKeys() {
    m_f1Key.isPressed = isKeyDown(VK_F1);
    m_f2Key.isPressed = isKeyDown(VK_F2);
    m_f3Key.isPressed = isKeyDown(VK_F3);
    m_f4Key.isPressed = isKeyDown(VK_F4);
    m_f5Key.isPressed = isKeyDown(VK_F5);
    m_f6Key.isPressed = isKeyDown(VK_F6);
    m_f7Key.isPressed = isKeyDown(VK_F7);
    m_f8Key.isPressed = isKeyDown(VK_F8);
    m_f9Key.isPressed = isKeyDown(VK_F9);
    m_oem3Key.isPressed = isKeyDown(VK_OEM_3);  // `~ on US, § on some EU
    m_oem5Key.isPressed = isKeyDown(VK_OEM_5);  // \| on US
    // On US, German and Nordic layouts the key under Esc IS one of the two
    // above, so it costs no extra read; UK and French read their own VK.
    const int underEsc = keyUnderEscVk();
    m_keyUnderEsc.isPressed = underEsc == VK_OEM_3 ? m_oem3Key.isPressed
                            : underEsc == VK_OEM_5 ? m_oem5Key.isPressed
                            : underEsc != 0 && isKeyDown(underEsc);
}

int InputManager::keyUnderEscVk() {
#ifdef MXBMRP3_TEST_BUILD
    if (m_testKeyUnderEscVk > 0) return m_testKeyUnderEscVk;
#endif
    // The layout of the game window's thread: the one Windows switches when
    // the player changes layout in game.
    const DWORD thread = m_gameWindow ? GetWindowThreadProcessId(m_gameWindow, nullptr) : 0;
    const HKL layout = GetKeyboardLayout(thread);
    if (layout != m_keyUnderEscLayout) {
        constexpr UINT SCAN_KEY_UNDER_ESC = 0x29;   // the same on every PC/AT keyboard
        m_keyUnderEscLayout = layout;
        m_keyUnderEscVkCached = static_cast<int>(MapVirtualKeyExA(SCAN_KEY_UNDER_ESC, MAPVK_VSC_TO_VK, layout));
    }
    return m_keyUnderEscVkCached;
}

void InputManager::refreshWindowInformation() {
    // Use cached window if valid, otherwise find a window belonging to our process
    HWND gameWindow = m_gameWindow;

    if (!gameWindow || !IsWindow(gameWindow)) {
        // Try to find a visible top-level window belonging to our process
        gameWindow = nullptr;

        // Check foreground window first (most likely candidate)
        HWND foreground = GetForegroundWindow();
        if (foreground) {
            DWORD foregroundPid = 0;
            GetWindowThreadProcessId(foreground, &foregroundPid);
            if (foregroundPid == m_processId) {
                gameWindow = foreground;
            }
        }

        if (!gameWindow) {
            DEBUG_WARN("No valid game window found for refresh");
            m_gameWindow = nullptr;
            m_windowWidth = 0;
            m_windowHeight = 0;
            return;
        }
    }

    // Get window dimensions
    RECT clientRect;
    if (!GetClientRect(gameWindow, &clientRect)) {
        DEBUG_WARN("Failed to get client rect");
        m_gameWindow = nullptr;
        m_windowWidth = 0;
        m_windowHeight = 0;
        return;
    }

    int width = clientRect.right - clientRect.left;
    int height = clientRect.bottom - clientRect.top;

    if (width <= 0 || height <= 0) {
        DEBUG_WARN("Invalid window dimensions");
        m_gameWindow = nullptr;
        m_windowWidth = 0;
        m_windowHeight = 0;
        return;
    }

    // The size is what these refreshes exist to catch, so it is the one thing
    // logged -- and only when it moved (they run on every focus/cursor change).
    if (width != m_windowWidth || height != m_windowHeight) {
        DEBUG_INFO_F("Game window client area: %dx%d", width, height);
    }

    // Update cached window information
    m_gameWindow = gameWindow;
    WindowWatch::setGameWindow(gameWindow);   // for the log's "Game window" line
    m_windowWidth = width;
    m_windowHeight = height;

    // Calculate window bounds in UI coordinate space whenever dimensions change
    // This allows HUD position validation to work without requiring cursor to be
    // enabled. Same UiViewport::compute rect as the cursor map above and the
    // companion paint loop, via UiViewport::bounds.
    const UiViewport::Bounds b = UiViewport::bounds(m_windowWidth, m_windowHeight);
    m_windowBounds.left = b.left;
    m_windowBounds.top = b.top;
    m_windowBounds.right = b.right;
    m_windowBounds.bottom = b.bottom;
}

void InputManager::updateCursorVisibility() {
    // Track mouse movement and clicks to auto-hide cursor after inactivity
    if (!m_cursorPosition.isValid) {
        m_bShouldShowCursor = false;
        return;
    }

    // Always show cursor when settings menu is open or easter egg game is active
    if (HudManager::getInstance().isSettingsVisible() ||
        HudManager::getInstance().getBreakoutHud().isGameActive()) {
        m_lastCursorActivity = std::chrono::steady_clock::now();
        m_bShouldShowCursor = true;
        m_fLastMouseX = m_cursorPosition.x;
        m_fLastMouseY = m_cursorPosition.y;
        return;
    }

    // Menu-only cursor: movement no longer summons the cursor; it appears only
    // while the settings menu is open (handled by the early-out above). For
    // controller users whose stick registers as mouse movement, this stops the
    // cursor popping in every time they steer.
    if (UiConfig::getInstance().getMenuOnlyCursor()) {
        // Capture the rest position first, so toggling the mode off later doesn't
        // count accumulated travel as one big jump.
        m_fLastMouseX = m_cursorPosition.x;
        m_fLastMouseY = m_cursorPosition.y;

        m_bShouldShowCursor = false;

        // The pointer is hidden, so it must also be non-interactive: an invisible
        // cursor that can still hover/click/drag HUD elements makes no sense.
        // Mark the cursor invalid — the contract every HUD checks before acting on
        // hover/click/drag — and release the buttons as a backstop. Scoped to this
        // branch only; normal-mode auto-hide (where any real interaction is preceded
        // by movement that reveals the cursor) is untouched.
        m_cursorPosition.isValid = false;
        m_leftButton.isPressed = false;
        m_rightButton.isPressed = false;
        return;
    }

    // Check if mouse has moved. m_fLastMouseX/Y is only updated when movement is
    // registered, so while the cursor is hidden this delta is the total travel from
    // where the mouse came to rest - i.e. it naturally accumulates small movements.
    float deltaX = m_cursorPosition.x - m_fLastMouseX;
    float deltaY = m_cursorPosition.y - m_fLastMouseY;
    float distanceSq = deltaX * deltaX + deltaY * deltaY;

    // While visible, keep using the small floor so the cursor stays responsive.
    // While hidden, require the larger (INI-configurable) activation threshold so a
    // tiny bump doesn't instantly pop the cursor + Toggles strip into view.
    float threshold = m_bShouldShowCursor
        ? MOVEMENT_THRESHOLD
        : UiConfig::getInstance().getCursorActivationThreshold();
    bool hasMoved = distanceSq > (threshold * threshold);

    // Check if either mouse button was clicked (extends cursor visibility)
    bool hasClicked = m_leftButton.isClicked() || m_rightButton.isClicked();

    if (hasMoved || hasClicked) {
        // Mouse moved or clicked - reset timer and show cursor
        m_lastCursorActivity = std::chrono::steady_clock::now();
        m_bShouldShowCursor = true;
        m_fLastMouseX = m_cursorPosition.x;
        m_fLastMouseY = m_cursorPosition.y;
    }
    else if (m_bShouldShowCursor) {
        // Mouse hasn't moved or clicked - hide cursor after timeout
        const long long idleMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - m_lastCursorActivity).count();
        if (CursorIdle::hides(idleMs, isCursorHeld())) {
            m_bShouldShowCursor = false;
        }
    }
}

void InputManager::noteCursorActivity() {
    m_lastCursorActivity = std::chrono::steady_clock::now();
    m_bShouldShowCursor = true;
}

bool InputManager::isCursorHeld() const {
    // The strip shows only with the cursor, so hiding it under a pointer that is
    // reading the icons would take the strip away mid-read.
    return HudManager::getInstance().getToggleStripWidget().isHovered();
}

void InputManager::forceWindowRefresh() {
    refreshWindowInformation();

    // Validate all HUD positions after window refresh
    if (HudManager::getInstance().isInitialized()) {
        HudManager::getInstance().validateAllHudPositions();
    }
}

bool InputManager::isAnyModifierKeyPressed() const {
    // Check if Shift, Ctrl, or Alt are currently pressed
    bool shiftPressed = isKeyDown(VK_SHIFT);
    bool ctrlPressed = isKeyDown(VK_CONTROL);
    bool altPressed = isKeyDown(VK_MENU);

    return shiftPressed || ctrlPressed || altPressed;
}

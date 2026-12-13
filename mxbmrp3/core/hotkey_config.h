// ============================================================================
// core/hotkey_config.h
// Hotkey configuration types and constants for customizable keyboard/controller bindings
// ============================================================================
#pragma once

#include <windows.h>
#include <Xinput.h>
#include <cstdint>
#include <string>
#include "i18n_mark.h"

// ============================================================================
// Hotkey Actions - All bindable actions in the plugin
// ============================================================================
enum class HotkeyAction : uint8_t {
    TOGGLE_STANDINGS = 0,
    TOGGLE_MAP,
    TOGGLE_RADAR,
    TOGGLE_LAP_LOG,
    TOGGLE_IDEAL_LAP,
    TOGGLE_TELEMETRY,
    TOGGLE_INPUT,
    TOGGLE_RECORDS,
    TOGGLE_WIDGETS,          // Toggle all widgets
    TOGGLE_PITBOARD,
    TOGGLE_TIMING,
    TOGGLE_GAP_BAR,
    TOGGLE_PERFORMANCE,
    TOGGLE_RUMBLE,
    TOGGLE_ALL_HUDS,         // Hide/show all HUDs
    TOGGLE_SETTINGS,         // Default: ` (tilde)
    RELOAD_CONFIG,           // Reload settings from .ini file
    // New actions appended here to preserve existing config indices
    TOGGLE_SESSION_CHARTS,
    TOGGLE_FMX,
    TOGGLE_STATS,
    TOGGLE_SESSION,
    TOGGLE_NOTICES,
    TOGGLE_EVENT_LOG,
    TOGGLE_HELMET,
    TOGGLE_FRIENDS,
    // Web overlay broadcaster controls: force a bottom-slot panel to slide in
    // immediately (momentary - the normal rotation resumes after). HTTP-server
    // builds only; rows/dispatch are gated on GAME_HAS_HTTP_SERVER, but the
    // enumerators stay unconditional to preserve config indices across games.
    // Names match the UI labels; the overlay-panels.js panel strings ("fastlap"/"bestlap"/
    // "tail"/"sectors") live only in HttpServer::overlayPanelName(). The battle
    // panel has no force hotkey - it's always synced to the director, so the
    // caster can't choose when it shows (it follows the camera automatically).
    OVERLAY_FORCE_LAST_LAP,      // -> "fastlap" panel (fastest last lap)
    OVERLAY_FORCE_FASTEST_LAP,   // -> "bestlap" panel (session best)
    OVERLAY_FORCE_DOWN_ORDER,    // -> "tail" panel (backmarkers)
    OVERLAY_FORCE_SECTORS,       // -> "sectors" panel (best-sectors carousel)
    OVERLAY_FORCE_CHARTS,        // -> "charts" panel (session-charts carousel)
    SEGMENT_ADD,                 // Segment timer: drop a boundary point at the current position
    SEGMENT_REMOVE,              // Segment timer: remove the last boundary point
    DIRECTOR_TOGGLE,             // Auto-director: enable/disable
    DIRECTOR_LOCK,               // Auto-director: lock onto the current rider (pin subject)
    SPOTTER_CUE,                 // Spotter: speak the pack's `hotkey_triggered` line
    CRASH_RESET,                 // Crash widget: zero the streaming tally
    TOGGLE_STREAM_CHAT,          // Stream chat HUD on/off
    TOGGLE_DELTA_TRACE,          // Delta Trace HUD on/off
    TOGGLE_DASH,                 // Dash HUD on/off
    DASH_NEXT,                   // Dash: the next page
    DASH_PREV,                   // Dash: the previous page
    TOGGLE_DECKS,                // Toggle all decks (the Decks master, like TOGGLE_WIDGETS)
    DECK_NEXT,                   // Carousel deck: the next deck
    DECK_PREV,                   // Carousel deck: the previous deck
    COUNT  // Must be last
};

// Display name for an action: the Hotkeys tab's name column, which holds 9
// characters (two bindings share a row there; HotkeysNamesFit pins it).
inline const char* getActionDisplayName(HotkeyAction action) {
    switch (action) {
        case HotkeyAction::TOGGLE_STANDINGS:    return N_("Standings");
        case HotkeyAction::TOGGLE_MAP:          return N_("Map");
        case HotkeyAction::TOGGLE_RADAR:        return N_("Radar");
        case HotkeyAction::TOGGLE_LAP_LOG:      return N_("Lap Log");
        case HotkeyAction::TOGGLE_IDEAL_LAP:    return N_("Ideal Lap");
        case HotkeyAction::TOGGLE_TELEMETRY:    return N_("Telemetry");
        case HotkeyAction::TOGGLE_INPUT:        return N_("Input");
        case HotkeyAction::TOGGLE_RECORDS:      return N_("Records");
        case HotkeyAction::TOGGLE_WIDGETS:      return N_("Widgets");
        case HotkeyAction::TOGGLE_PITBOARD:     return N_("Pitboard");
        case HotkeyAction::TOGGLE_TIMING:       return N_("Timing");
        case HotkeyAction::TOGGLE_GAP_BAR:      return N_("Gap Bar");
        case HotkeyAction::TOGGLE_PERFORMANCE:  return N_("Perf");
        case HotkeyAction::TOGGLE_RUMBLE:       return N_("Rumble");
        case HotkeyAction::TOGGLE_ALL_HUDS:     return N_("All HUDs");
        case HotkeyAction::TOGGLE_SETTINGS:     return N_("Settings");
        case HotkeyAction::RELOAD_CONFIG:          return N_("Reload");
        case HotkeyAction::TOGGLE_SESSION_CHARTS:     return N_("Charts");
        case HotkeyAction::TOGGLE_FMX:             return N_("FMX");
        case HotkeyAction::TOGGLE_STATS:           return N_("Stats");
        case HotkeyAction::TOGGLE_SESSION:         return N_("Session");
        case HotkeyAction::TOGGLE_NOTICES:         return N_("Notices");
        case HotkeyAction::TOGGLE_EVENT_LOG:       return N_("Event Log");
        case HotkeyAction::TOGGLE_HELMET:          return N_("Helmet");
        case HotkeyAction::TOGGLE_FRIENDS:         return N_("Friends");
        case HotkeyAction::OVERLAY_FORCE_LAST_LAP:    return N_("Last Lap");
        case HotkeyAction::OVERLAY_FORCE_FASTEST_LAP: return N_("Fastest");
        case HotkeyAction::OVERLAY_FORCE_DOWN_ORDER:  return N_("Rundown");
        case HotkeyAction::OVERLAY_FORCE_SECTORS:     return N_("Sectors");
        case HotkeyAction::OVERLAY_FORCE_CHARTS:      return N_("Charts");
        case HotkeyAction::SPOTTER_CUE:               return N_("Spotter");
        case HotkeyAction::CRASH_RESET:               return N_("Crashes 0");
        case HotkeyAction::SEGMENT_ADD:               return N_("Segment +");
        case HotkeyAction::SEGMENT_REMOVE:            return N_("Segment -");
        case HotkeyAction::DIRECTOR_TOGGLE:           return N_("Director");
        case HotkeyAction::DIRECTOR_LOCK:             return N_("Cam Lock");
        case HotkeyAction::TOGGLE_STREAM_CHAT:        return N_("Chat");
        case HotkeyAction::TOGGLE_DELTA_TRACE:        return N_("Delta");
        case HotkeyAction::TOGGLE_DASH:               return N_("Dash");
        case HotkeyAction::DASH_NEXT:                 return N_("Dash +");
        case HotkeyAction::DASH_PREV:                 return N_("Dash -");
        case HotkeyAction::TOGGLE_DECKS:              return N_("Decks");
        case HotkeyAction::DECK_NEXT:                 return N_("Deck +");
        case HotkeyAction::DECK_PREV:                 return N_("Deck -");
        default: return N_("Unknown");
    }
}

// Stable snake_case name used as the INI key prefix (e.g. "standings" ->
// standings_key / standings_mod / standings_btn). Name-based keys are
// self-documenting and survive enum reordering. NEVER rename an existing one
// without a migration path - it silently drops that action's saved binding.
inline const char* getActionConfigName(HotkeyAction action) {
    switch (action) {
        case HotkeyAction::TOGGLE_STANDINGS:       return "standings";
        case HotkeyAction::TOGGLE_MAP:             return "map";
        case HotkeyAction::TOGGLE_RADAR:           return "radar";
        case HotkeyAction::TOGGLE_LAP_LOG:         return "lap_log";
        case HotkeyAction::TOGGLE_IDEAL_LAP:       return "ideal_lap";
        case HotkeyAction::TOGGLE_TELEMETRY:       return "telemetry";
        case HotkeyAction::TOGGLE_INPUT:           return "input";
        case HotkeyAction::TOGGLE_RECORDS:         return "records";
        case HotkeyAction::TOGGLE_WIDGETS:         return "all_widgets";
        case HotkeyAction::TOGGLE_PITBOARD:        return "pitboard";
        case HotkeyAction::TOGGLE_TIMING:          return "timing";
        case HotkeyAction::TOGGLE_GAP_BAR:         return "gap_bar";
        case HotkeyAction::TOGGLE_PERFORMANCE:     return "performance";
        case HotkeyAction::TOGGLE_RUMBLE:          return "rumble";
        case HotkeyAction::TOGGLE_ALL_HUDS:        return "all_elements";
        case HotkeyAction::TOGGLE_SETTINGS:        return "settings_menu";
        case HotkeyAction::RELOAD_CONFIG:          return "reload_config";
        case HotkeyAction::TOGGLE_SESSION_CHARTS:     return "session_charts";
        case HotkeyAction::TOGGLE_FMX:             return "fmx";
        case HotkeyAction::TOGGLE_STATS:           return "stats";
        case HotkeyAction::TOGGLE_SESSION:         return "session";
        case HotkeyAction::TOGGLE_NOTICES:         return "notices";
        case HotkeyAction::TOGGLE_EVENT_LOG:       return "event_log";
        case HotkeyAction::TOGGLE_HELMET:          return "helmet";
        case HotkeyAction::TOGGLE_FRIENDS:         return "friends";
        case HotkeyAction::OVERLAY_FORCE_LAST_LAP:    return "overlay_last_lap";
        case HotkeyAction::OVERLAY_FORCE_FASTEST_LAP: return "overlay_fastest_lap";
        case HotkeyAction::OVERLAY_FORCE_DOWN_ORDER:  return "overlay_down_order";
        case HotkeyAction::OVERLAY_FORCE_SECTORS:     return "overlay_sectors";
        case HotkeyAction::OVERLAY_FORCE_CHARTS:      return "overlay_charts";
        case HotkeyAction::SPOTTER_CUE:               return "spotter_cue";
        case HotkeyAction::CRASH_RESET:               return "crash_reset";
        case HotkeyAction::SEGMENT_ADD:               return "segment_add";
        case HotkeyAction::SEGMENT_REMOVE:            return "segment_remove";
        case HotkeyAction::DIRECTOR_TOGGLE:           return "director_toggle";
        case HotkeyAction::DIRECTOR_LOCK:             return "director_lock";
        case HotkeyAction::TOGGLE_STREAM_CHAT:        return "stream_chat";
        case HotkeyAction::TOGGLE_DELTA_TRACE:        return "delta_trace";
        case HotkeyAction::TOGGLE_DASH:               return "dash";
        case HotkeyAction::DASH_NEXT:                 return "dash_next";
        case HotkeyAction::DASH_PREV:                 return "dash_prev";
        case HotkeyAction::TOGGLE_DECKS:              return "all_decks";
        case HotkeyAction::DECK_NEXT:                 return "deck_next";
        case HotkeyAction::DECK_PREV:                 return "deck_prev";
        default: return "unknown";
    }
}

// ============================================================================
// Modifier Keys - Can be combined with main keys
// ============================================================================
enum class ModifierFlags : uint8_t {
    NONE  = 0,
    CTRL  = 1 << 0,
    SHIFT = 1 << 1,
    ALT   = 1 << 2
};

inline ModifierFlags operator|(ModifierFlags a, ModifierFlags b) {
    return static_cast<ModifierFlags>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

inline ModifierFlags operator&(ModifierFlags a, ModifierFlags b) {
    return static_cast<ModifierFlags>(static_cast<uint8_t>(a) & static_cast<uint8_t>(b));
}

inline bool hasModifier(ModifierFlags flags, ModifierFlags mod) {
    return (static_cast<uint8_t>(flags) & static_cast<uint8_t>(mod)) != 0;
}

// ============================================================================
// Controller Buttons - XInput button identifiers for binding
// ============================================================================
enum class ControllerButton : uint16_t {
    NONE = 0,
    DPAD_UP      = XINPUT_GAMEPAD_DPAD_UP,
    DPAD_DOWN    = XINPUT_GAMEPAD_DPAD_DOWN,
    DPAD_LEFT    = XINPUT_GAMEPAD_DPAD_LEFT,
    DPAD_RIGHT   = XINPUT_GAMEPAD_DPAD_RIGHT,
    START        = XINPUT_GAMEPAD_START,
    BACK         = XINPUT_GAMEPAD_BACK,
    LEFT_THUMB   = XINPUT_GAMEPAD_LEFT_THUMB,
    RIGHT_THUMB  = XINPUT_GAMEPAD_RIGHT_THUMB,
    LEFT_SHOULDER  = XINPUT_GAMEPAD_LEFT_SHOULDER,
    RIGHT_SHOULDER = XINPUT_GAMEPAD_RIGHT_SHOULDER,
    BUTTON_A     = XINPUT_GAMEPAD_A,
    BUTTON_B     = XINPUT_GAMEPAD_B,
    BUTTON_X     = XINPUT_GAMEPAD_X,
    BUTTON_Y     = XINPUT_GAMEPAD_Y
};

// Get display name for controller button
inline const char* getControllerButtonName(ControllerButton button) {
    switch (button) {
        case ControllerButton::NONE:           return "None";
        case ControllerButton::DPAD_UP:        return "D-Pad Up";
        case ControllerButton::DPAD_DOWN:      return "D-Pad Down";
        case ControllerButton::DPAD_LEFT:      return "D-Pad Left";
        case ControllerButton::DPAD_RIGHT:     return "D-Pad Right";
        case ControllerButton::START:          return "Start";
        case ControllerButton::BACK:           return "Back";
        case ControllerButton::LEFT_THUMB:     return "L3";
        case ControllerButton::RIGHT_THUMB:    return "R3";
        case ControllerButton::LEFT_SHOULDER:  return "LB";
        case ControllerButton::RIGHT_SHOULDER: return "RB";
        case ControllerButton::BUTTON_A:       return "A";
        case ControllerButton::BUTTON_B:       return "B";
        case ControllerButton::BUTTON_X:       return "X";
        case ControllerButton::BUTTON_Y:       return "Y";
        default: return "Unknown";
    }
}

// Every button a binding can take, in the order a capture looks for a press
// (HotkeyManager::updateCapture) and the Hotkeys page lists them.
inline constexpr ControllerButton BINDABLE_BUTTONS[] = {
    ControllerButton::DPAD_UP, ControllerButton::DPAD_DOWN,
    ControllerButton::DPAD_LEFT, ControllerButton::DPAD_RIGHT,
    ControllerButton::START, ControllerButton::BACK,
    ControllerButton::LEFT_THUMB, ControllerButton::RIGHT_THUMB,
    ControllerButton::LEFT_SHOULDER, ControllerButton::RIGHT_SHOULDER,
    ControllerButton::BUTTON_A, ControllerButton::BUTTON_B,
    ControllerButton::BUTTON_X, ControllerButton::BUTTON_Y
};

// ============================================================================
// Keyboard Key Binding
// ============================================================================
struct KeyBinding {
    uint8_t keyCode;          // Windows VK code (0 = unbound)
    ModifierFlags modifiers;  // Ctrl/Shift/Alt flags

    KeyBinding() : keyCode(0), modifiers(ModifierFlags::NONE) {}
    KeyBinding(uint8_t vk, ModifierFlags mods = ModifierFlags::NONE)
        : keyCode(vk), modifiers(mods) {}

    bool isSet() const { return keyCode != 0; }
    void clear() { keyCode = 0; modifiers = ModifierFlags::NONE; }

    bool operator==(const KeyBinding& other) const {
        return keyCode == other.keyCode && modifiers == other.modifiers;
    }
};

// ============================================================================
// Complete Hotkey Binding - Keyboard + Controller
// ============================================================================
struct HotkeyBinding {
    KeyBinding keyboard;
    ControllerButton controller;

    HotkeyBinding() : controller(ControllerButton::NONE) {}
    HotkeyBinding(uint8_t vk, ModifierFlags mods = ModifierFlags::NONE)
        : keyboard(vk, mods), controller(ControllerButton::NONE) {}
    HotkeyBinding(ControllerButton btn)
        : controller(btn) {}
    HotkeyBinding(uint8_t vk, ModifierFlags mods, ControllerButton btn)
        : keyboard(vk, mods), controller(btn) {}

    bool hasKeyboard() const { return keyboard.isSet(); }
    bool hasController() const { return controller != ControllerButton::NONE; }
    bool isSet() const { return hasKeyboard() || hasController(); }

    void clearKeyboard() { keyboard.clear(); }
    void clearController() { controller = ControllerButton::NONE; }
    void clearAll() { clearKeyboard(); clearController(); }

    bool operator==(const HotkeyBinding& other) const {
        return keyboard == other.keyboard && controller == other.controller;
    }
    bool operator!=(const HotkeyBinding& other) const { return !(*this == other); }
};

// The shipped binding for an action: the settings menu and the Dash's page
// steps have one. ONE table, read by HotkeyManager::resetToDefaults() and by
// Keymaster (a binding the player made is one that differs from this, so the
// shipped key earns nothing).
inline HotkeyBinding defaultHotkeyBinding(HotkeyAction action) {
    // VK_OEM_3 is ` on US keyboards, § on some EU layouts
    if (action == HotkeyAction::TOGGLE_SETTINGS) return HotkeyBinding(VK_OEM_3);
    // Clear of the arrows, which riding on the keyboard may use.
    if (action == HotkeyAction::DASH_NEXT) return HotkeyBinding(VK_NEXT);    // Page Down
    if (action == HotkeyAction::DASH_PREV) return HotkeyBinding(VK_PRIOR);   // Page Up
    return HotkeyBinding();
}

// ============================================================================
// Key Name Utilities
// ============================================================================

// Get display name for a Windows virtual key code
inline const char* getKeyName(uint8_t vkCode) {
    switch (vkCode) {
        case 0:             return "None";
        // Function keys
        case VK_F1:         return "F1";
        case VK_F2:         return "F2";
        case VK_F3:         return "F3";
        case VK_F4:         return "F4";
        case VK_F5:         return "F5";
        case VK_F6:         return "F6";
        case VK_F7:         return "F7";
        case VK_F8:         return "F8";
        case VK_F9:         return "F9";
        case VK_F10:        return "F10";
        case VK_F11:        return "F11";
        case VK_F12:        return "F12";
        // Letters A-Z (0x41-0x5A)
        case 'A':           return "A";
        case 'B':           return "B";
        case 'C':           return "C";
        case 'D':           return "D";
        case 'E':           return "E";
        case 'F':           return "F";
        case 'G':           return "G";
        case 'H':           return "H";
        case 'I':           return "I";
        case 'J':           return "J";
        case 'K':           return "K";
        case 'L':           return "L";
        case 'M':           return "M";
        case 'N':           return "N";
        case 'O':           return "O";
        case 'P':           return "P";
        case 'Q':           return "Q";
        case 'R':           return "R";
        case 'S':           return "S";
        case 'T':           return "T";
        case 'U':           return "U";
        case 'V':           return "V";
        case 'W':           return "W";
        case 'X':           return "X";
        case 'Y':           return "Y";
        case 'Z':           return "Z";
        // Numbers 0-9 (0x30-0x39)
        case '0':           return "0";
        case '1':           return "1";
        case '2':           return "2";
        case '3':           return "3";
        case '4':           return "4";
        case '5':           return "5";
        case '6':           return "6";
        case '7':           return "7";
        case '8':           return "8";
        case '9':           return "9";
        // Numpad
        case VK_NUMPAD0:    return "Num 0";
        case VK_NUMPAD1:    return "Num 1";
        case VK_NUMPAD2:    return "Num 2";
        case VK_NUMPAD3:    return "Num 3";
        case VK_NUMPAD4:    return "Num 4";
        case VK_NUMPAD5:    return "Num 5";
        case VK_NUMPAD6:    return "Num 6";
        case VK_NUMPAD7:    return "Num 7";
        case VK_NUMPAD8:    return "Num 8";
        case VK_NUMPAD9:    return "Num 9";
        case VK_MULTIPLY:   return "Num *";
        case VK_ADD:        return "Num +";
        case VK_SUBTRACT:   return "Num -";
        case VK_DECIMAL:    return "Num .";
        case VK_DIVIDE:     return "Num /";
        // Special keys
        case VK_TAB:        return "Tab";
        case VK_SPACE:      return "Space";
        case VK_BACK:       return "Backspace";
        case VK_DELETE:     return "Delete";
        case VK_INSERT:     return "Insert";
        case VK_HOME:       return "Home";
        case VK_END:        return "End";
        case VK_PRIOR:      return "Page Up";
        case VK_NEXT:       return "Page Down";
        case VK_UP:         return "Up";
        case VK_DOWN:       return "Down";
        case VK_LEFT:       return "Left";
        case VK_RIGHT:      return "Right";
        // OEM keys (layout-dependent)
        case VK_OEM_1:      return ";";
        case VK_OEM_2:      return "/";
        case VK_OEM_3:      return "`";
        case VK_OEM_4:      return "[";
        case VK_OEM_5:      return "\\";
        case VK_OEM_6:      return "]";
        case VK_OEM_7:      return "'";
        case VK_OEM_PLUS:   return "=";
        case VK_OEM_COMMA:  return ",";
        case VK_OEM_MINUS:  return "-";
        case VK_OEM_PERIOD: return ".";
        // Misc
        case VK_PAUSE:      return "Pause";
        case VK_SCROLL:     return "Scroll Lock";
        case VK_NUMLOCK:    return "Num Lock";
        case VK_CAPITAL:    return "Caps Lock";
        default:            return "?";
    }
}

// Check if a key is blacklisted (should not be bindable)
inline bool isKeyBlacklisted(uint8_t vkCode) {
    switch (vkCode) {
        // System keys
        case VK_ESCAPE:     // System menu
        case VK_RETURN:     // Chat/confirm
        case VK_LBUTTON:    // Mouse buttons reserved for settings interaction
        case VK_RBUTTON:
        case VK_MBUTTON:
        case VK_XBUTTON1:
        case VK_XBUTTON2:
        // Modifier keys alone
        case VK_SHIFT:
        case VK_CONTROL:
        case VK_MENU:       // Alt
        case VK_LSHIFT:
        case VK_RSHIFT:
        case VK_LCONTROL:
        case VK_RCONTROL:
        case VK_LMENU:
        case VK_RMENU:
        // Windows keys
        case VK_LWIN:
        case VK_RWIN:
        case VK_APPS:       // Context menu key
        // Lock keys (Caps Lock allowed - convenient for gaming)
        case VK_NUMLOCK:
        case VK_SCROLL:
        // Print Screen (system screenshot)
        case VK_SNAPSHOT:
            return true;
        default:
            return false;
    }
}

// Format a complete key binding as a display string
// Output buffer should be at least 32 characters
inline void formatKeyBinding(const KeyBinding& binding, char* buffer, size_t bufferSize) {
    if (!binding.isSet()) {
        snprintf(buffer, bufferSize, "None");
        return;
    }

    std::string result;

    // Add modifiers
    if (hasModifier(binding.modifiers, ModifierFlags::CTRL)) {
        result += "Ctrl+";
    }
    if (hasModifier(binding.modifiers, ModifierFlags::SHIFT)) {
        result += "Shift+";
    }
    if (hasModifier(binding.modifiers, ModifierFlags::ALT)) {
        result += "Alt+";
    }

    // Add key name
    result += getKeyName(binding.keyCode);

    snprintf(buffer, bufferSize, "%s", result.c_str());
}

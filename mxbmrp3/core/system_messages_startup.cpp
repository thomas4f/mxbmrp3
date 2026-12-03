// ============================================================================
// core/system_messages_startup.cpp
// The startup messages' words and who shows them (SystemMessages::interrupts,
// formatStartup): apart from system_messages.cpp because they read the update
// checker and the hotkeys, which the unit tests of the queue do not link.
// ============================================================================
#include "system_messages.h"
#include "hotkey_manager.h"
#include "i18n.h"
#include "update_checker.h"

#include <cstdio>

bool SystemMessages::interrupts(Startup s) {
    switch (s) {
        case Startup::BrokenInstall:
        case Startup::Update:   // offered only with the update check on
        case Startup::Welcome:  // a new install ships with the Dash off
            return true;
        case Startup::Updated:
            return UpdateChecker::getInstance().isEnabled();
        case Startup::None:
        default:
            return false;
    }
}

void SystemMessages::formatStartup(Startup s, char* name, size_t nameCap, char* line, size_t lineCap) {
    switch (s) {
        case Startup::Update:
            snprintf(name, nameCap, "%s", TR("UPDATE AVAILABLE"));
            snprintf(line, lineCap, TR("Click here to get %s"),
                     UpdateChecker::getInstance().getLatestVersion().c_str());
            break;
        case Startup::Updated:
            // One fixed line: the news itself is the "New" markers in the menu.
            snprintf(name, nameCap, TR("UPDATED TO %s"), getInstance().updatedLine());
            snprintf(line, lineCap, "%s", TR("Click here to see what's new"));
            break;
        case Startup::Welcome:
        case Startup::BrokenInstall:   // the Dash's own rows
        case Startup::None:
        default:
            snprintf(name, nameCap, "%s", TR("WELCOME"));
            // The key that opens the menu, as bound; the menu button when none is.
            HotkeyManager::getInstance().formatOpenSettingsHint(line, lineCap);
            break;
    }
}

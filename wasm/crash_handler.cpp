// ============================================================================
// wasm/crash_handler.cpp
// Stands in for core/crash_handler.cpp in the browser build. That file is
// Windows structured exception handling and minidumps end to end, with nothing
// to switch off piecemeal; in a browser a crash is the page's console.
// ============================================================================
#include "core/crash_handler.h"

namespace CrashHandler {
void install(const char*) {}
void uninstall() {}
void resolveModuleOffset(void*, char* mod, size_t modSize, unsigned long long* offset) {
    if (mod && modSize) mod[0] = 0;
    if (offset) *offset = 0;
}
}  // namespace CrashHandler

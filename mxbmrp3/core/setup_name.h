// ============================================================================
// core/setup_name.h
// The bike setup's name as a rider reads it, from the raw setup FILE name the
// game hands over in the session data (m_szSetupFileName, sent each time the
// rider leaves the pits). One reading for every consumer: the Session HUD's
// Setup row, the default-setup notice and the spotter's {setup_name}.
//
// What the game actually sends (every RunInit on Thomas's tapes, Oct-Nov
// 2026): a saved setup arrives prefixed with a colon (":Husk f"), the stock
// setup arrives EMPTY. The part before the colon is empty and is not the
// setup's name in any case, so only a LEADING colon is dropped: a setup
// genuinely called "Husk: fast" keeps its name. "Default" is also read as the
// stock setup, as the notice always has.
// ============================================================================
#pragma once

#include <cstring>

namespace SetupName {

// The shown part of a raw setup file name: past one leading colon and the
// spaces after it. Points into `raw` (no copy); empty when nothing is left.
inline const char* shown(const char* raw) {
    if (!raw) return "";
    if (*raw == ':') {
        ++raw;
        while (*raw == ' ') ++raw;
    }
    return raw;
}

// True for the game's stock setup: nothing left to show, or "Default".
inline bool isStock(const char* raw) {
    const char* name = shown(raw);
    return *name == '\0' || std::strcmp(name, "Default") == 0;
}

}  // namespace SetupName

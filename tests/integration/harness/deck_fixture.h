// ============================================================================
// tests/integration/harness/deck_fixture.h
// The decks' test fixture, for every binary that draws decks (deck_hud_test,
// deck_shape_test): staging the shipped themes that hold the deck layouts
// through the user folder, starting with the Decks switch on, a race to draw
// them in, and the readers those cases share. Each binary that includes it
// gets its own copy (an unnamed namespace), cleanup included: what it stages
// leaves the shared discovery tree when that binary ends.
// ============================================================================
#pragma once

#include "doctest.h"
#include "plugin_host.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

// What these cases stage under their save dirs, the plugin's Startup syncs into
// the SHARED discovery tree (CWD-relative plugins\mxbmrp3_data), which outlives
// this binary: every later test then had these themes and decks installed --
// Appearance grew a Panel theme row and Gap Bar a Theme cycle, and
// i18n_limits_test and settings_click_test failed in the full run only
// (`run_tests.sh deck_hud_test i18n_limits_test settings_click_test`
// reproduces it). So the synced themes, decks and gauges go when the binary
// ends, as gauges_migration_test clears its own.
// Every face a shipped deck style names (Cabinet's three, then the theme
// styles'), then VT323: the tall face a player picks instead
const char* const kStagedFonts[] = { "Tomorrow-BoldItalic", "Tomorrow-SemiBoldItalic", "Audiowide-Regular",
                                     "PressStart2P-Regular", "IBMPlexSans-SemiBold", "IBMPlexSans-Regular",
                                     "IBMPlexMono-Regular", "Sora-SemiBold", "Sora-Regular", "VT323-Regular" };

// The staged faces leave the shared tree too: installed, they change how a
// later case's text fits (the Notice deck's line break)
inline void removeSyncedFonts() {
    std::error_code ec;
    for (const char* font : kStagedFonts)
        std::filesystem::remove(std::filesystem::path("plugins/mxbmrp3_data/fonts") / (std::string(font) + ".fnt"), ec);
}
struct SyncedFontsCleanup {
    ~SyncedFontsCleanup() { removeSyncedFonts(); }
};

struct SyncedPacksCleanup {
    ~SyncedPacksCleanup() {
        std::error_code ec;
        for (const char* type : { "themes", "gauges" })
            std::filesystem::remove_all(std::filesystem::path("plugins/mxbmrp3_data") / type, ec);
        removeSyncedFonts();
        for (int n = 1; n <= 4; ++n)   // the slant-edge ramps the smoothing case stages
            std::filesystem::remove("plugins/mxbmrp3_data/textures/slant_edge_" + std::to_string(n) + ".tga", ec);
        std::filesystem::remove("plugins/mxbmrp3_data/textures/glow_1.tga", ec);   // the Notice case's
    }
} g_syncedPacksCleanup;

constexpr int RACE = 6;     // PiBoSo Race1 session enum
constexpr int PLAYER = 10;  // first active RaceAddEntry after EventInit = the player

inline bool has(const std::vector<PluginHost::StringRow>& rows, const char* text) {
    for (const auto& r : rows) {
        if (r.text == text) return true;
    }
    return false;
}

inline std::string joined(const std::vector<PluginHost::StringRow>& rows) {
    std::string out;
    for (const auto& r : rows) out += "[" + r.text + "]";
    return out;
}

// A shipped pack folder (ini and images) of one pack type, staged through the
// user folder (under another name with `as`).
inline void stagePack(const std::string& save, const char* type, const char* folder, const char* as = nullptr) {
    CreateDirectoryA((save + "mxbmrp3\\" + type).c_str(), nullptr);
    const std::string dir = save + "mxbmrp3\\" + type + "\\" + (as ? as : folder) + "\\";
    CreateDirectoryA(dir.c_str(), nullptr);
    const std::string from = std::string(MXB_REPO_DATA_DIR "/") + type + "/" + folder + "/";
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((from + "*").c_str(), &fd);
    REQUIRE_MESSAGE(h != INVALID_HANDLE_VALUE, "shipped pack missing: " << from);
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        REQUIRE(CopyFileA((from + fd.cFileName).c_str(), (dir + fd.cFileName).c_str(), FALSE) != 0);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

// The shipped Cabinet Dark theme, which holds the shipped deck layouts (Cabinet
// in decks.ini, Slant in decks-slanted.ini), staged through the user-asset
// folder the plugin syncs at Startup (a test run discovers no repo data of its
// own). The global theme stays None, whose decks draw Cabinet Dark's layouts.
inline void stageCabinet(const std::string& save) {
    CreateDirectoryA(save.c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3").c_str(), nullptr);
    stagePack(save, "themes", "cabinet-dark");
}

// Every deck Upright, which the layout cases measure: the set's Shape, which
// every deck follows on its Default (his pick, 2 Dec), is Auto by default,
// which leans each deck by where it sits (deck_shape_test). Put after a
// file's [Settings] header; a later section of the same name adds to it, a
// deck's own shape= overrides it, and a 1.36 `[Decks] slanted=1` still leans
// the set.
#define UPRIGHT_DECKS "[Decks]\nshape=upright\n"

// The Decks switch ships off (a new install draws none): every case here
// starts with it on, as a player who switched the decks on has it
// (deck_hud_test's default case starts the plain way).
inline int startDecks(PluginHost& host, const char* save) {
    const int r = host.startup(save);
    host.setMasterEnabled(PluginHost::Master::Decks, true);
    return r;
}

inline void writeFile(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "wb");
    REQUIRE(f != nullptr);
    fputs(text, f);
    fclose(f);
}

// A bike with a rev range: red from 11,700, the limiter at 13,000. The
// Speed deck's meter draws only what the game says the range is.
constexpr int SHIFT_RPM = 11700, LIMITER_RPM = 13000;

// A five-lap race, the player second of two on lap 2, riding in third gear.
inline void openRace(PluginHost& host, bool revRange = true) {
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "", 0, "", 0.0f,
                   revRange ? SHIFT_RPM : 0, revRange ? LIMITER_RPM : 0, revRange ? LIMITER_RPM : 0);
    host.raceEvent("TestTrack");
    host.session(RACE, /*numLaps=*/5, /*lengthMs=*/0);
    host.addEntry(PLAYER, "Alice");
    host.addEntry(22, "Bob");
    host.runInit(RACE);
    host.classify(RACE, 100000, {
        { .num = 22, .best = 90000, .laps = 1, .gap = 0 },
        { .num = PLAYER, .best = 91000, .laps = 1, .gap = 1500 },
    });
    TelemetryRow t;
    t.time = 1.0f;
    t.gear = 3;
    t.speed = 20.0f;   // m/s: 72 km/h, 45 mph
    t.rpm = 6000;
    host.telemetryFrame(t);
    host.draw();
    host.draw();
}

// How many of a deck's quads draw a texture (art = image, or theme art).
inline int texturedQuads(PluginHost& host, const char* deck) {
    int n = 0;
    const int count = static_cast<int>(host.hudQuadRects(deck).size());
    for (int i = 0; i < count; ++i) n += host.quadSprite(deck, i) > 0 ? 1 : 0;
    return n;
}

inline void stageStyles(const std::string& save) {
    stageCabinet(save);
    for (const char* theme : { "carbon-dark", "modern-dark", "retro-dark" }) stagePack(save, "themes", theme);
}

}  // namespace

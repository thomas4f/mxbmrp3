// ============================================================================
// tests/integration/tests/settings_dropdown_sweep_test.cpp
// EVERY DROPDOWN ENTRY, PICKED THE PLAYER'S WAY. Each tab the sidebar lists is
// opened, and every list on it is stepped through all its entries by opening it
// and clicking the next one (MXBMRP3_Test_SettingsPickDropdown: handleClick on
// the box, then on the entry), back round to where it started.
//
// Why a sweep and not one case per list: a pick runs code the list's own tests
// never reach when they set the value through a hook. Picking a layout preset
// rebuilt the menu inside the click and the menu then ran a descriptor that the
// rebuild had freed -- a hard crash in game (17 Dec 2026, #1016), green in every
// test, because the preset tests applied presets through a hook. Only a pick
// through the real menu, on every list there is, closes that class.
//
// The oracle is surviving it: under Wine a use-after-free like that one page-
// faults (preset_test's menu case did, before the fix). Plus the menu still
// lists its tabs and draws after every pick.
//
// Lists out of view (a tab scrolled past its first screen) have no box to click
// and are not reached; the tab's first screen is.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <windows.h>

#include <string>
#include <vector>

namespace {

const char* SAVE = "Z:\\tmp\\mxbmrp3-tests\\settings_dropdown_sweep\\";

// The shipped presets, so Appearance shows its Layout list (it hides with none).
// The folder is shared by every test of one run_tests.sh call, so the case takes
// them out again (unstagePresets): preset_test counts what it finds there.
std::vector<std::string> stageShippedPresets() {
    std::vector<std::string> staged;
    CreateDirectoryA("plugins", nullptr);
    CreateDirectoryA("plugins\\mxbmrp3_data", nullptr);
    CreateDirectoryA("plugins\\mxbmrp3_data\\presets", nullptr);
    const std::string repoDir = std::string(MXB_REPO_DATA_DIR) + "\\presets\\";
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((repoDir + "*").c_str(), &fd);
    REQUIRE_MESSAGE(h != INVALID_HANDLE_VALUE, "no presets in " << repoDir);
    do {
        const std::string name = fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == "." || name == "..") continue;
        const std::string dir = std::string("plugins\\mxbmrp3_data\\presets\\") + name;
        CreateDirectoryA(dir.c_str(), nullptr);
        REQUIRE(ini::writeFile(dir + "\\preset.ini", ini::readFile(repoDir + name + "\\preset.ini")));
        staged.push_back(dir);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return staged;
}

void unstagePresets(const std::vector<std::string>& dirs) {
    for (const std::string& dir : dirs) {
        DeleteFileA((dir + "\\preset.ini").c_str());
        RemoveDirectoryA(dir.c_str());
    }
}

}  // namespace

TEST_CASE("settings: every entry of every dropdown can be picked from the menu") {
    CreateDirectoryA(SAVE, nullptr);
    const std::vector<std::string> staged = stageShippedPresets();

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(SAVE);
    host.showSettings(true);
    host.draw();

    const std::vector<std::string> tabs = host.settingsTabNames();
    REQUIRE(tabs.size() > 6);

    int picks = 0;
    for (const std::string& tab : tabs) {
        INFO("tab " << tab);
        REQUIRE(host.openSettingsTab(tab.c_str()));
        host.draw();
        // Counted again after each list: a pick can add or hide rows below it.
        for (int list = 0; list < host.dropdownCount(); ++list) {
            INFO("list " << list);
            // Round the whole list once; the last step wraps it home.
            const int entries = host.dropdownEntries(list);
            REQUIRE(entries > 0);
            for (int step = 0; step < entries; ++step) {
                if (!host.pickDropdown(list, /*up=*/true)) break;   // gone under its own pick
                host.draw();
                ++picks;
            }
            REQUIRE(host.openSettingsTab(tab.c_str()));   // a pick may move the menu (Find, About)
            host.draw();
        }
    }
    MESSAGE("picked " << picks << " entries on " << tabs.size() << " tabs");
    CHECK(picks > 100);
    CHECK(host.settingsTabNames() == tabs);
    host.shutdown();
    unstagePresets(staged);
}

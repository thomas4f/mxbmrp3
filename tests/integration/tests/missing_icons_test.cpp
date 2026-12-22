// ============================================================================
// tests/integration/tests/missing_icons_test.cpp
// AN ICON MISSING FROM THE ICONS FOLDER DRAWS NOTHING -- BUT THE WAY INTO THE MENU.
//
// A plugin updated without its data folder gets the broken-install warning
// (HudManager::buildInstallWarning, asset_pack_test), which tells the player to
// reinstall; the HUDs do not stand text in for each missing glyph. One
// exception: the Toggles strip's Settings button draws "=" closed and "x" open
// without its icon, so a broken install still shows the way into the menu (a
// player locked out of settings was a real report). The Dash strip's "no
// filled square for a missing glyph" is dash_test's.
// The harness ships no icons, so the first case stages the Settings pair
// alone; the second stages nothing.
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace {

std::vector<std::string> stripTexts(PluginHost& host, bool settingsOpen) {
    host.showSettings(settingsOpen);
    // The strip shows with the cursor; away from it, so no hover name is drawn.
    host.injectMouse(true, 0.45f, 0.5f, 0); host.draw();
    host.injectMouse(true, 0.5f, 0.5f, 0); host.draw();
    host.draw();
    std::vector<std::string> texts;
    for (const auto& r : host.hudStringRows("toggle_strip_widget")) texts.push_back(r.text);
    return texts;
}

}  // namespace

TEST_CASE("missing icons: the Toggles strip's switches draw nothing without their icons") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\missing_icons\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    // The Settings pair in a discovery tree of this case's own, for the length of
    // Startup (dash_test's startDash says why not the save dir).
    {
        const std::filesystem::path tree = "Z:\\tmp\\mxbmrp3-tests\\missing_icons_tree";
        const std::filesystem::path icons = tree / "plugins" / "mxbmrp3_data" / "icons";
        std::filesystem::create_directories(icons);
        for (const char* icon : { "hud-gear", "hud-close" }) {
            const std::string src = std::string(MXB_REPO_DATA_DIR "/icons/") + icon + ".tga";
            REQUIRE(CopyFileA(src.c_str(), (icons / (std::string(icon) + ".tga")).string().c_str(), FALSE) != 0);
        }
        const std::filesystem::path prev = std::filesystem::current_path();
        std::filesystem::current_path(tree);
        REQUIRE(host.startup(saveWin) >= 0);
        std::filesystem::current_path(prev);   // integration_main's sentinel is CWD-relative
    }
    REQUIRE(host.hasStringRows());
    REQUIRE_MESSAGE(host.hasInjectedMouse(), "build without the hooks");

    // The Settings icon is there, so a quad and no "="; the switches, whose
    // icons are missing, draw no text either.
    const auto texts = stripTexts(host, false);
    CHECK(texts.empty());
    host.injectMouse(false);
}

TEST_CASE("missing icons: the strip's Settings button draws = / x without its glyph") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\missing_icons_none\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(saveWin) >= 0);
    REQUIRE(host.hasStringRows());
    REQUIRE_MESSAGE(host.hasInjectedMouse(), "build without the hooks");

    const auto open = stripTexts(host, true);
    REQUIRE(open.size() == 1);
    CHECK(open[0] == "x");

    const auto closed = stripTexts(host, false);
    REQUIRE(closed.size() == 1);
    CHECK(closed[0] == "=");
    host.injectMouse(false);
}

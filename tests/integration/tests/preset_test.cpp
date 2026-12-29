// ============================================================================
// tests/integration/tests/preset_test.cpp
// LAYOUT PRESETS (core/settings_presets.cpp): Appearance > Layouts > Layout.
//
// What a pick must do, with the settings FILE as the oracle:
//   - lay the preset over the factory layout, every profile, and persist which
//     one is active;
//   - change only what draws (the per-HUD sections and presetSections()' global
//     keys: the look of [Display]/[Colors]/[Fonts], [HelmetOverlay], the card
//     and chat keys of [Achievements]/[StreamChat]), never the player's own
//     choices (units, language, analytics...), even when a preset names them;
//   - NEVER LOSE A LAYOUT: picking a preset over the player's own layout keeps
//     it as "My layout", and picking My layout puts it back key for key;
//   - say where the layout stands: the preset, "(custom)" once changed, and the
//     preset again once the change is undone.
// And of the shipped files: each one, applied, must read back exactly as itself
// (a key a preset carries but cannot set -- a renamed HUD, a key out of scope --
// breaks that), at this build's settings version.
//
// The env-driven last case is the tool behind tools/presets/make_preset.sh.
// ============================================================================
#include "deck_fixture.h"
#include "deck_ids.h"
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <windows.h>

#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr int DEFAULT = 0, MY_SETUP = 1, PRESET = 2, PRESET_CUSTOM = 3;

// The discovery tree is CWD-relative and wiped per run (run_tests.sh). Presets
// are packs read straight from it (presets\<id>\preset.ini, no registration), so
// staging is a plain copy.
const char* PRESETS_DIR = "plugins\\mxbmrp3_data\\presets";

void stagePreset(const std::string& id, const std::string& text) {
    CreateDirectoryA("plugins", nullptr);
    CreateDirectoryA("plugins\\mxbmrp3_data", nullptr);
    CreateDirectoryA(PRESETS_DIR, nullptr);
    const std::string dir = std::string(PRESETS_DIR) + "\\" + id;
    CreateDirectoryA(dir.c_str(), nullptr);
    REQUIRE(ini::writeFile(dir + "\\preset.ini", text));
}

// The synthetic presets these cases pick. Alpha also names keys a preset must
// NOT be able to set: they are the player's.
const char* ALPHA =
    "[Settings]\nversion=13\n\n"
    "[pack]\nname=Alpha\n\n"
    "[Display]\ndropShadow=0\nuiScale=0.9\nopacity=0.6\nspeedUnit=KMH\nlanguage=sv\n\n"
    "[Fonts]\ntitle=RobotoMono-Bold\n\n"
    "[General]\nautoSave=0\ndefaultReference=1\nliveUpdates=1\n\n"
    "[Achievements]\nvisible=0\n\n"
    "[HelmetOverlay]\nvisible=1\nhelmetZoom=0.3\n\n"
    "[StandingsHud]\nvisible=1\noffsetX=0.123\n\n"
    "[StandingsHud:Race]\noffsetY=0.321\n";
const char* BETA =
    "[Settings]\nversion=13\n\n"
    "[pack]\nname=Beta\n\n"
    "[TimingHud]\nvisible=1\n";

// One save folder per case, under the one run_tests.sh makes for this file, so no
// case inherits another's settings.
const char* saveDir(const char* name) {
    static std::string paths[8];
    static int used = 0;
    std::string& p = paths[used++ % 8];
    p = std::string("Z:\\tmp\\mxbmrp3-tests\\preset\\") + name + "\\";
    CreateDirectoryA(p.c_str(), nullptr);
    return p.c_str();
}

// The parts of a settings file a preset owns: every per-HUD section and the
// look keys. What My layout must restore exactly.
ini::Map layoutOf(const ini::Map& m) {
    static const std::set<std::string> lookDisplay = {
        "panelTheme", "uiScale", "opacity", "dropShadow", "motion", "glow", "glowIntensity", "glowWidth",
        "togglesCollapsed"};
    static const std::set<std::string> lookGeneral = {"liveUpdates", "defaultReference"};
    static const std::set<std::string> lookAchievements = {
        "visible", "hudX", "hudY", "hudScale", "hudOpacity", "hudTitle", "hudTexture", "hudTheme"};
    static const std::set<std::string> lookStreamChat = {
        "visible", "showTitle", "textureVariant", "theme", "backgroundOpacity", "scale", "offsetX", "offsetY",
        "showMode", "rows", "width", "autoHideMs", "displayOrder", "timestamps", "nameColors", "textColors",
        "platformIcons", "emotes"};
    static const std::set<std::string> notHud = {
        "Settings", "Profiles", "General", "Updates", "Advanced", "Display", "Colors", "Fonts", "Presets",
        "Rumble", "HelmetOverlay", "Spotter", "Director", "Achievements", "Messages", "StreamChat", "Twitch",
        "YouTube", "Recorder", "Hotkeys", "Fingerprint"};
    ini::Map out;
    for (const auto& e : m) {
        const std::string& sec = e.first.first;
        const std::string base = sec.substr(0, sec.find(':'));
        if (sec == "Colors" || sec == "Fonts" || sec == "HelmetOverlay" ||
            (sec == "Display" && lookDisplay.count(e.first.second)) ||
            (sec == "General" && lookGeneral.count(e.first.second)) ||
            (sec == "Achievements" && lookAchievements.count(e.first.second)) ||
            (sec == "StreamChat" && lookStreamChat.count(e.first.second)) || !notHud.count(base)) {
            out[e.first] = e.second;
        }
    }
    return out;
}

}  // namespace

TEST_CASE("presets: a pick lays the preset over the defaults and keeps the player's own choices") {
    const char* saveWin = saveDir("pick");
    const std::string iniPath = std::string(saveDir("pick")) + "mxbmrp3\\mxbmrp3_settings.ini";
    stagePreset("alpha", ALPHA);
    stagePreset("beta", BETA);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.save());
    const ini::Map D = ini::parse(ini::readFile(iniPath));

    CHECK(host.presetList() == "alpha=Alpha\nbeta=Beta\n");
    CHECK(host.presetState() == DEFAULT);

    REQUIRE(host.presetApply("alpha"));
    std::string id;
    CHECK(host.presetState(&id) == PRESET);
    CHECK(id == "alpha");
    // From Default there is nothing of the player's to keep.
    CHECK_FALSE(host.presetHasMySetup());

    REQUIRE(host.save());
    const ini::Map A = ini::parse(ini::readFile(iniPath));
    CHECK(A.at({"Presets", "active"}) == "alpha");
    // The settings file keeps the defaults in [Hud] and each profile's own in
    // [Hud:Profile]; the player is on Practice.
    CHECK(A.at({"StandingsHud:Practice", "visible"}) == "1");
    CHECK(std::stof(A.at({"StandingsHud:Practice", "offsetX"})) == doctest::Approx(0.123f));
    CHECK(std::stof(A.at({"StandingsHud:Race", "offsetY"})) == doctest::Approx(0.321f));
    CHECK(A.at({"Display", "dropShadow"}) == "0");
    CHECK(A.at({"Display", "uiScale"}) == "0.9");
    // Appearance > Opacity is the layout's look, and moves the HUDs following it.
    CHECK(A.at({"Display", "opacity"}) == "0.6");
    CHECK(host.hudOpacity("standings_hud") == doctest::Approx(0.6f));
    CHECK(A.at({"Fonts", "title"}) == "RobotoMono-Bold");
    // The player's own choices: untouched though the preset names them.
    CHECK(A.at({"Display", "speedUnit"}) == D.at({"Display", "speedUnit"}));
    CHECK(A.at({"Display", "language"}) == D.at({"Display", "language"}));
    CHECK(A.at({"General", "autoSave"}) == D.at({"General", "autoSave"}));
    // Live updates is the layout's: it decides which order and gaps the rows
    // draw (Thomas, 22 Dec). Off by default, on in Alpha.
    CHECK(D.at({"General", "liveUpdates"}) == "0");
    CHECK(A.at({"General", "liveUpdates"}) == "1");
    // So is General's reference lap (Thomas, 27 Dec): Session PB by default,
    // All-time PB in Alpha.
    CHECK(D.at({"General", "defaultReference"}) == "0");
    CHECK(A.at({"General", "defaultReference"}) == "1");
    // A layout never switches achievements off, and never touches the helmet.
    CHECK(A.at({"Achievements", "visible"}) == D.at({"Achievements", "visible"}));
    CHECK(A.at({"HelmetOverlay", "visible"}) == D.at({"HelmetOverlay", "visible"}));
    CHECK(A.at({"HelmetOverlay", "helmetZoom"}) == D.at({"HelmetOverlay", "helmetZoom"}));

    // It survives a reload.
    host.loadSettings(saveWin);
    CHECK(host.presetState(&id) == PRESET);
    CHECK(id == "alpha");

    // A layout that does not name it puts it back to the default: Beta rides
    // with official gaps.
    REQUIRE(host.presetApply("beta"));
    REQUIRE(host.save());
    {
        const ini::Map B = ini::parse(ini::readFile(iniPath));
        CHECK(B.at({"General", "liveUpdates"}) == "0");
        CHECK(B.at({"General", "defaultReference"}) == "0");
        CHECK(B.at({"Display", "opacity"}) == D.at({"Display", "opacity"}));
    }
    REQUIRE(host.presetApply("alpha"));

    // Reset all lands on Default.
    host.resetGlobals();
    host.resetAll();
    CHECK(host.presetState(&id) == DEFAULT);
    CHECK(id.empty());
    host.shutdown();
}

TEST_CASE("presets: a changed preset reads as custom, and as the preset again once undone") {
    const char* saveWin = saveDir("custom");
    stagePreset("alpha", ALPHA);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.presetApply("alpha"));
    REQUIRE(host.presetState() == PRESET);

    REQUIRE(host.setHudOffset("standings_hud", 0.5f, 0.25f));
    host.markDirty();   // what every real change does; the state is cached against it
    CHECK(host.presetState() == PRESET_CUSTOM);

    // Picking the same preset again puts it back as shipped. The change is not
    // kept: My layout is only ever the player's own layout.
    REQUIRE(host.presetApply("alpha"));
    CHECK(host.presetState() == PRESET);
    CHECK_FALSE(host.presetHasMySetup());
    host.shutdown();
}

TEST_CASE("presets: the player's own layout is kept as My layout and comes back exactly") {
    const char* saveWin = saveDir("mine");
    const std::string iniPath = std::string(saveDir("mine")) + "mxbmrp3\\mxbmrp3_settings.ini";
    stagePreset("alpha", ALPHA);
    stagePreset("beta", BETA);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);

    // An own layout: a HUD moved, the Race profile apart, a look key changed.
    REQUIRE(host.setHudOffset("standings_hud", 0.4f, 0.6f));
    host.markDirty();
    REQUIRE(host.save());
    REQUIRE(host.presetState() == MY_SETUP);
    const ini::Map mine = layoutOf(ini::parse(ini::readFile(iniPath)));

    REQUIRE(host.presetApply("beta"));
    CHECK(host.presetHasMySetup());
    CHECK(host.presetState() == PRESET);
    REQUIRE(host.save());
    CHECK(layoutOf(ini::parse(ini::readFile(iniPath))) != mine);

    // A changed preset left for another is NOT kept: it would overwrite the one
    // slot, and the own layout above would be gone without a word (review of #1012).
    REQUIRE(host.setHudOffset("timing_hud", 0.3f, 0.3f));
    host.markDirty();
    REQUIRE(host.presetState() == PRESET_CUSTOM);
    REQUIRE(host.presetApply("alpha"));
    CHECK(host.presetState() == PRESET);

    REQUIRE(host.presetApply("*my-setup"));
    CHECK(host.presetState() == MY_SETUP);
    REQUIRE(host.save());
    const ini::Map back = layoutOf(ini::parse(ini::readFile(iniPath)));
    CHECK(back == mine);
    host.shutdown();
}

// ONE ENTRY FOR THE PLAYER'S OWN: the list has no Default, so My layout is the
// factory layout until a copy is kept, and Reset Everything (which is how the
// factory layout comes back) keeps the player's own first, as a pick does.
TEST_CASE("presets: Reset Everything keeps the player's own layout as My layout") {
    const char* saveWin = saveDir("reset-keeps");
    const std::string iniPath = std::string(saveDir("reset-keeps")) + "mxbmrp3\\mxbmrp3_settings.ini";
    stagePreset("alpha", ALPHA);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.hasResetGlobals());

    // Untouched, with nothing kept: My layout is the factory layout, so picking
    // it changes nothing and keeps nothing.
    REQUIRE(host.presetState() == DEFAULT);
    CHECK(host.presetApply("*my-setup"));
    CHECK(host.presetState() == DEFAULT);
    CHECK_FALSE(host.presetHasMySetup());
    // And from a preset, with still nothing kept, it brings the factory layout
    // back: the list has no other way there.
    REQUIRE(host.presetApply("alpha"));
    CHECK_FALSE(host.presetHasMySetup());
    CHECK(host.presetApply("*my-setup"));
    CHECK(host.presetState() == DEFAULT);

    REQUIRE(host.setHudOffset("standings_hud", 0.4f, 0.6f));
    host.markDirty();
    REQUIRE(host.save());
    REQUIRE(host.presetState() == MY_SETUP);
    const ini::Map mine = layoutOf(ini::parse(ini::readFile(iniPath)));

    host.resetEverything();
    CHECK(host.presetState() == DEFAULT);
    CHECK(host.presetHasMySetup());

    REQUIRE(host.presetApply("*my-setup"));
    CHECK(host.presetState() == MY_SETUP);
    REQUIRE(host.save());
    CHECK(layoutOf(ini::parse(ini::readFile(iniPath))) == mine);

    // On a preset there is nothing of the player's to keep: the copy stays theirs.
    REQUIRE(host.presetApply("alpha"));
    host.resetEverything();
    REQUIRE(host.presetApply("*my-setup"));
    REQUIRE(host.save());
    CHECK(layoutOf(ini::parse(ini::readFile(iniPath))) == mine);
    host.shutdown();
}

// Colours are stored as 0xAABBGGRR text. The state compare once read them as
// numbers with a relative tolerance, so White and Aqua (255 apart in 4.29e9) were
// "the same": a preset's colour changed to Aqua still read as the preset, and My
// layout dropped it as unchanged (review of #1012-#1019).
TEST_CASE("presets: a changed colour reads as custom, however close its number") {
    const char* saveWin = saveDir("colour");
    stagePreset("white", "[Settings]\nversion=13\n\n[pack]\nname=White\n\n[Colors]\nprimary=0xffffffff\n");

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    constexpr int PRIMARY_SLOT = 0;
    constexpr unsigned long AQUA = 0xffffff00UL;
    REQUIRE(host.presetApply("white"));
    REQUIRE(host.effectiveColor(PRIMARY_SLOT) == 0xffffffffUL);
    REQUIRE(host.presetState() == PRESET);
    for (int i = 0; i < 22 && host.effectiveColor(PRIMARY_SLOT) != AQUA; ++i) host.cycleColor(PRIMARY_SLOT, true);
    REQUIRE(host.effectiveColor(PRIMARY_SLOT) == AQUA);
    host.markDirty();
    CHECK(host.presetState() == PRESET_CUSTOM);
    host.shutdown();
}

// The Helmet overlay keeps its settings in a global section, not a per-HUD one,
// yet it draws on screen like any HUD: a layout without it hides it, and My
// setup brings it back (Thomas, 17 Dec 2026: it stayed on over Aiden's layout).
// The same rule holds for the achievement card and stream chat (presetSections).
TEST_CASE("presets: the Helmet overlay stays as the player set it") {
    const char* saveWin = saveDir("helmet");
    stagePreset("beta", BETA);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE_FALSE(host.helmetVisible());
    host.helmetSetVisible(true);
    host.markDirty();
    REQUIRE(host.helmetVisible());

    REQUIRE(host.presetApply("beta"));
    CHECK(host.helmetVisible());         // a layout leaves it alone
    CHECK(host.presetState() == PRESET);

    host.helmetSetVisible(false);        // and switching it is no change to the layout
    host.markDirty();
    CHECK(host.presetState() == PRESET);

    host.helmetSetVisible(true);
    host.markDirty();
    REQUIRE(host.presetApply(""));       // nor does going back to Default
    CHECK(host.helmetVisible());
    host.shutdown();
}

// EVERYTHING THAT DRAWS is part of a layout, wherever its settings live: every
// HUD the plugin registers (the More tab's, the Rumble graph, the toast card...)
// is switched on, a preset that shows only Timing is picked, and each one must be
// where Default + that preset puts it; then My layout must bring every one back
// on. A HUD stored outside the per-HUD sections and outside presetSections()
// fails here by name. The player's own (playersOwn below) keep their on/off
// through both picks instead.
TEST_CASE("presets: every HUD the plugin draws follows the layout") {
    const char* saveWin = saveDir("allhuds");
    stagePreset("beta", BETA);   // shows Timing, nothing else

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    // Two are not settings at all, so no layout carries them: the Direct GL
    // confirm dialog and the hidden Breakout game show only while in use and
    // have no INI section.
    std::vector<std::string> ids;
    for (const std::string& id : host.hudIds()) {
        if (id != "gl_confirm" && id != "breakout_hud") ids.push_back(id);
    }
    REQUIRE(ids.size() > 30);

    // On/off plus where it sits and how big: a section only half listed (a place
    // kept, its visibility not, or the other way round) fails as surely as one
    // left out.
    //
    // Place is not compared for four that the player never places this way: the
    // Helmet overlay and the impact vignette fill the screen (no position kept),
    // the settings menu is not part of any layout, and the Map is placed by its
    // anchor (a drag sets that; the raw offset this hook writes is not what it keeps).
    static const std::set<std::string> unplaced = {"helmet_overlay", "impact_vignette", "settings_hud", "map_hud"};
    struct State { int visible; PluginHost::HudPlace place; };
    auto stateOf = [&](const std::string& id) {
        State st{host.hudVisible(id.c_str()), unplaced.count(id) ? PluginHost::HudPlace{} : host.hudPlace(id.c_str())};
        return st;
    };
    // On/off that stays the player's through any pick (settings_presets.cpp):
    // the helmet and its impact vignette, and whether achievements show.
    static const std::set<std::string> playersOwn = {"helmet_overlay", "impact_vignette", "achievement_widget"};
    auto same = [](const State& a, const State& b) {
        return a.visible == b.visible && std::fabs(a.place.x - b.place.x) < 1e-3f &&
               std::fabs(a.place.y - b.place.y) < 1e-3f && std::fabs(a.place.scale - b.place.scale) < 1e-3f;
    };

    // What Beta should look like: Default, plus Timing.
    REQUIRE(host.presetApply("beta"));
    std::map<std::string, State> expected;
    for (const std::string& id : ids) expected[id] = stateOf(id);

    // The player's own layout: everything on, each moved and resized its own way.
    REQUIRE(host.presetApply(""));
    std::map<std::string, State> mine;
    for (size_t i = 0; i < ids.size(); ++i) {
        host.setHudVisible(ids[i].c_str(), true);
        if (!unplaced.count(ids[i])) host.setHudPlace(ids[i].c_str(), 0.05f + 0.01f * static_cast<float>(i % 40), 0.3f, 0.85f);
    }
    host.markDirty();
    for (const std::string& id : ids) mine[id] = stateOf(id);
    REQUIRE(host.presetState() == MY_SETUP);

    REQUIRE(host.presetApply("beta"));
    for (const std::string& id : ids) {
        INFO("HUD " << id);
        State want = expected[id];
        if (playersOwn.count(id)) want.visible = mine[id].visible;
        CHECK(same(stateOf(id), want));
    }
    REQUIRE(host.presetApply("*my-setup"));
    for (const std::string& id : ids) {
        INFO("HUD " << id);
        CHECK(same(stateOf(id), mine[id]));
    }
    host.shutdown();
}

// Presets are packs: one the player drops into their Documents tree joins the
// list on RELOAD_CONFIG, the way a theme or a pit board does, with no restart.
TEST_CASE("presets: a preset dropped into Documents joins on RELOAD_CONFIG") {
    const char* saveWin = saveDir("user");
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    CHECK(host.presetList().find("gamma=") == std::string::npos);   // listed once already

    const std::string userDir = std::string(saveWin) + "mxbmrp3\\presets\\gamma";
    CreateDirectoryA((std::string(saveWin) + "mxbmrp3\\presets").c_str(), nullptr);
    CreateDirectoryA(userDir.c_str(), nullptr);
    REQUIRE(ini::writeFile(userDir + "\\preset.ini",
                           "[Settings]\nversion=13\n\n[pack]\nname=Gamma\n\n[TimingHud]\nvisible=1\n"));
    host.reloadAssetLayouts();

    CHECK(host.presetList().find("gamma=Gamma\n") != std::string::npos);
    REQUIRE(host.presetApply("gamma"));
    CHECK(host.presetState() == PRESET);
    host.shutdown();
}

// Picked as the player does: the menu open on Appearance, the Layout list opened
// and an entry clicked. Applying a preset rebuilds the menu inside that click, so
// the list's own copy of the ids (and the entry the click came from) was freed
// under the pick, and the id was then read from freed memory: in game that was a
// hard crash switching to Aiden's layout (v1.37.2.1110, 17 Dec 2026). Under Wine
// freed memory usually still reads back, so the case also asserts the outcome.
TEST_CASE("presets: picking one from the open Layout list in the menu") {
    const char* saveWin = saveDir("menu");
    const std::string repoDir = std::string(MXB_REPO_DATA_DIR) + "\\presets\\";
    stagePreset("aiden", ini::readFile(repoDir + "aiden\\preset.ini"));

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    host.setActiveTab("Appearance");
    host.showSettings(true);
    host.draw();

    // Layout is the tab's first list. Step through it to Aiden's: every step is a
    // real pick that applies a preset and rebuilds the menu under the click.
    std::string id;
    for (int step = 0; step < 8 && id != "aiden"; ++step) {
        REQUIRE(host.pickDropdown(0, /*up=*/true));
        host.draw();
        REQUIRE(host.presetState(&id) == PRESET);
    }
    CHECK(id == "aiden");
    host.shutdown();
    // Out again: the folder is shared by the run, and the first case counts it.
    DeleteFileA((std::string(PRESETS_DIR) + "\\aiden\\preset.ini").c_str());
    RemoveDirectoryA((std::string(PRESETS_DIR) + "\\aiden").c_str());
}

TEST_CASE("presets: every shipped preset applies as itself, at this settings version") {
    const char* saveWin = saveDir("shipped");
    const std::string iniPath = std::string(saveDir("shipped")) + "mxbmrp3\\mxbmrp3_settings.ini";

    // Stage the repo's shipped presets.
    std::vector<std::string> ids;
    WIN32_FIND_DATAA fd;
    const std::string repoDir = std::string(MXB_REPO_DATA_DIR) + "\\presets\\";
    HANDLE h = FindFirstFileA((repoDir + "*").c_str(), &fd);
    REQUIRE_MESSAGE(h != INVALID_HANDLE_VALUE, "no presets in " << repoDir);
    do {
        const std::string name = fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == "." || name == "..") continue;
        ids.push_back(name);
        stagePreset(name, ini::readFile(repoDir + name + "\\preset.ini"));
    } while (FindNextFileA(h, &fd));
    FindClose(h);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.save());
    const std::string version = ini::parse(ini::readFile(iniPath)).at({"Settings", "version"});

    for (const std::string& id : ids) {
        INFO("preset " << id);
        const ini::Map shipped = ini::parse(ini::readFile(repoDir + id + "\\preset.ini"));
        // A settings-format change may change what a preset's keys mean: bump the
        // presets with it (regenerate, or check and restamp) -- tools/presets.
        CHECK(shipped.at({"Settings", "version"}) == version);
        CHECK_FALSE(shipped.at({"pack", "name"}).empty());
        for (const auto& e : shipped)   // make_preset.sh leaves the companion window out
            CHECK_MESSAGE(e.first.second.rfind("companion", 0) != 0, e.first.first << " " << e.first.second);

        // The Toggles strip is a phone's only way into Settings in the browser
        // build, and a way in without the hotkey in game: a layout keeps it,
        // folded (Thomas, 21 Dec). The three streamer files hid it.
        CHECK(shipped.count({"ToggleStripWidget", "visible"}) == 1);
        if (shipped.count({"ToggleStripWidget", "visible"})) CHECK(shipped.at({"ToggleStripWidget", "visible"}) == "1");
        CHECK(shipped.count({"Display", "togglesCollapsed"}) == 1);
        // One setup for every session (Thomas, 28 Dec): Auto-switch ships off,
        // so a layout's Race or Qualify sections would go unseen by most players.
        for (const auto& e : shipped)
            CHECK_MESSAGE(e.first.first.find(':') == std::string::npos, e.first.first);

        REQUIRE(host.presetApply(id.c_str()));
        CHECK(host.presetState() == PRESET);
        CHECK(host.hudVisible("toggle_strip_widget") == 1);
        // Written back from the live layout, it is the file it came from: every
        // key it carries was taken, and it pins what it shows.
        ini::Map rebuilt = ini::parse(host.presetBuild(shipped.at({"pack", "name"}).c_str()));
        CHECK(rebuilt == shipped);
    }
    host.shutdown();
}

// A streamer's file can be older than a deck's size: #1011 widened the Race deck
// from 20 to 30 columns, which put it under Aiden's Fuel deck (#1014) and Lynds's
// Timing deck (#1029, its lap clock cut to "00:0"). Neither tripped a test. So
// every shipped preset, with the Decks switch on (whatever the preset ships
// with), puts no deck's slot over another's, on any session profile.
TEST_CASE("presets: no shipped preset draws one deck over another") {
    const char* saveWin = saveDir("decks");
    std::vector<std::string> ids;
    WIN32_FIND_DATAA fd;
    const std::string repoDir = std::string(MXB_REPO_DATA_DIR) + "\\presets\\";
    HANDLE h = FindFirstFileA((repoDir + "*").c_str(), &fd);
    REQUIRE_MESSAGE(h != INVALID_HANDLE_VALUE, "no presets in " << repoDir);
    do {
        const std::string name = fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == "." || name == "..") continue;
        ids.push_back(name);
        const std::string text = ini::readFile(repoDir + name + "\\preset.ini");
        // The preset with every deck Upright: its slots (below). A Shape of the
        // preset's own would beat the staged one, so none may ship one yet
        REQUIRE_MESSAGE(text.find("\nshape=") == std::string::npos,
                        name << " sets a deck Shape: stage its slots another way");
        const size_t decks = text.find("[Decks]\n");
        stagePreset(name + "-upright", decks == std::string::npos
            ? text + "\n[Decks]\nshape=upright\n"
            : text.substr(0, decks) + "[Decks]\nshape=upright\n" + text.substr(decks + 8));
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    REQUIRE_FALSE(ids.empty());

    // Every shipped theme, as a player has them: the deck layouts live in the
    // themes (a preset with none draws Cabinet Dark's), and a test run
    // discovers no repo data of its own. deck_fixture.h clears them at exit.
    const std::string themeDir = std::string(MXB_REPO_DATA_DIR) + "\\themes\\";
    CreateDirectoryA((std::string(saveWin) + "mxbmrp3").c_str(), nullptr);
    h = FindFirstFileA((themeDir + "*").c_str(), &fd);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    do {
        const std::string name = fd.cFileName;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && name != "." && name != "..")
            stagePack(saveWin, "themes", name.c_str());
    } while (FindNextFileA(h, &fd));
    FindClose(h);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.hasScreenEdges());
    openRace(host);   // a race, so the decks that need one have something to draw

    // Compared as slots: every deck Upright, in the preset's own places, sizes
    // and scale. A slot is the Upright box (his deck slots are Upright cells,
    // 2 Dec); Lean and Auto only tip the deck's end past it, and how
    // neighbouring tips nest is the theme's geometry, pinned for the starter
    // decks by default_positions_test. Leaning boxes are not compared: a scaled
    // leaning box reaches past its slot by more than one cell (Aiden's and
    // Lynds's, once Theme None leaned, #1046). Slots placed by hand, off the
    // cell grid, may share under a cell (Aiden's and Lynds's do, by a few px);
    // a real overlap, like the ones above, is whole columns.
    const int tuck = static_cast<int>(host.layoutCells().cellW * 1e6);
    auto overlaps = [&](const PluginHost::ScreenEdges& a, const PluginHost::ScreenEdges& b) {
        return a.l < b.r - tuck && b.l < a.r - tuck && a.t < b.b && b.t < a.b;
    };

    int pairs = 0;
    for (const std::string& id : ids) {
        REQUIRE(host.presetApply((id + "-upright").c_str()));
        host.setMasterEnabled(PluginHost::Master::Decks, true);
        for (int profile = 0; profile < 4; ++profile) {
            host.switchProfile(profile);
            host.draw();
            host.draw();
            std::vector<std::pair<std::string, PluginHost::ScreenEdges>> drawn;
            for (const char* deck : kDeckIds) {
                if (host.hudVisible(deck) != 1) continue;
                const PluginHost::ScreenEdges e = host.hudScreenEdges(deck);
                if (e.r > e.l && e.b > e.t) drawn.emplace_back(deck, e);
            }
            for (size_t i = 0; i < drawn.size(); ++i)
                for (size_t j = i + 1; j < drawn.size(); ++j) {
                    INFO("preset " << id << ", profile " << profile << ": " << drawn[i].first << " ["
                         << drawn[i].second.l << ".." << drawn[i].second.r << " x " << drawn[i].second.t
                         << ".." << drawn[i].second.b << "] and " << drawn[j].first << " ["
                         << drawn[j].second.l << ".." << drawn[j].second.r << " x " << drawn[j].second.t
                         << ".." << drawn[j].second.b << "]");
                    CHECK_FALSE(overlaps(drawn[i].second, drawn[j].second));
                    ++pairs;
                }
        }
    }
    CHECK(pairs > 0);   // something was compared: the decks drew
    host.shutdown();
}

// THE SHIPPED LAYOUTS FIT THE SCREEN AND KEEP CLEAR OF EACH OTHER (Thomas,
// 2026-12-21: "things should not overlap or clip the screen on a regular
// resolution"). The plugin draws every HUD inside one centred 16:9 area at any
// screen shape (core/ui_viewport.h: full width and letterboxed on 16:10, 4:3
// and 5:4, full height on 21:9), so a box inside 0..1 at 16:9 is on screen on
// all of them, and 16:9 is the one shape to check. Smoksta's Map shipped 84 px
// past the left edge (a wide track drew cut, seen in game) and his Ideal Lap
// 12 px past the top.
//
// Boxes, not ink: what a HUD draws inside its box changes with the track and
// the field, and the box is what can hold it. Each layout as shipped, every
// profile, on a full grid with a track. Left out: decks against decks (their
// slanted ends nest by design; the case above compares them as slots), and
// what draws only for a moment or only with the cursor (the achievement card,
// the spotter's line, the pointer, the folded Toggles strip in its default
// spot). Hand-placed HUDs may share under one cell either way. The one named
// overlap is his own choice, kept on his pick of the card.
TEST_CASE("presets: every shipped layout fits the screen, its HUDs clear of each other") {
    const char* saveWin = saveDir("fit");
    std::vector<std::string> ids;
    WIN32_FIND_DATAA fd;
    const std::string repoDir = std::string(MXB_REPO_DATA_DIR) + "\\presets\\";
    HANDLE h = FindFirstFileA((repoDir + "*").c_str(), &fd);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    do {
        const std::string name = fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == "." || name == "..") continue;
        ids.push_back(name);
        stagePreset(name, ini::readFile(repoDir + name + "\\preset.ini"));
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    REQUIRE_FALSE(ids.empty());

    // The themes a layout may name, as a player has them (see the case above).
    const std::string themeDir = std::string(MXB_REPO_DATA_DIR) + "\\themes\\";
    CreateDirectoryA((std::string(saveWin) + "mxbmrp3").c_str(), nullptr);
    h = FindFirstFileA((themeDir + "*").c_str(), &fd);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    do {
        const std::string name = fd.cFileName;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && name != "." && name != "..")
            stagePack(saveWin, "themes", name.c_str());
    } while (FindNextFileA(h, &fd));
    FindClose(h);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.hasScreenEdges());

    // A full grid (every Standings row a layout asks for draws) on a track (the
    // Map draws its box), the player fourth.
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "", 0, "", 0.0f,
                   SHIFT_RPM, LIMITER_RPM, LIMITER_RPM);
    host.raceEvent("TestTrack");
    host.session(RACE, 10, 0);
    host.addEntry(PLAYER, "Alice");
    std::vector<ClassRow> rows;
    for (int i = 0; i < 24; ++i) {
        const int num = i == 3 ? PLAYER : 30 + i;
        if (num != PLAYER) host.addEntry(num, "Rider");
        rows.push_back({ .num = num, .best = 90000 + i * 300, .laps = 3, .gap = i * 1500 });
    }
    host.runInit(RACE);
    host.classify(RACE, 300000, rows);
    std::vector<TrackSegmentRow> track(64);
    for (TrackSegmentRow& s : track) {
        s.type = 1;
        s.length = 1600.0f / 64;
        s.radius = 1600.0f / (2.0f * 3.14159265f);
    }
    host.trackCenterline(track, { 1.0f, 400.0f, 1200.0f, 0.0f });
    TelemetryRow t;
    t.time = 1.0f;
    t.gear = 3;
    t.speed = 20.0f;
    t.rpm = 6000;
    host.telemetryFrame(t);
    host.settleStartupMessages();

    static const std::set<std::string> passing = {
        "achievement_widget", "spotter_widget", "pointer_widget", "toggle_strip_widget",
        "settings_hud", "helmet_overlay", "impact_vignette"};
    // Smoksta's Map at his own size: its box reaches over the empty bottom rows
    // of his Lap Log (a tall track can draw there). His pick, 2026-12-21.
    auto accepted = [](const std::string& id, const std::string& a, const std::string& b) {
        return id == "smoksta" && ((a == "map_hud" && b == "lap_log_hud") || (a == "lap_log_hud" && b == "map_hud"));
    };
    auto isDeck = [](const std::string& n) { return n.size() > 5 && n.compare(n.size() - 5, 5, "_deck") == 0; };
    const PluginHost::LayoutCells cells = host.layoutCells();
    const int tuckX = static_cast<int>(cells.cellW * 1e6), tuckY = static_cast<int>(cells.cellH * 1e6);
    const int edge = 1000;   // 0.001 of the screen: rounding, not a pixel

    int drawnTotal = 0;
    for (const std::string& id : ids) {
        REQUIRE(host.presetApply(id.c_str()));
        for (int profile = 0; profile < 4; ++profile) {
            host.switchProfile(profile);
            host.draw();
            host.draw();
            std::vector<std::pair<std::string, PluginHost::ScreenEdges>> drawn;
            for (const std::string& hud : host.hudIds()) {
                if (passing.count(hud) || host.hudVisible(hud.c_str()) != 1 || host.hudHeldBack(hud.c_str()) == 1) continue;
                const PluginHost::ScreenEdges e = host.hudScreenEdges(hud.c_str());
                if (e.r > e.l && e.b > e.t) drawn.emplace_back(hud, e);
            }
            drawnTotal += static_cast<int>(drawn.size());
            for (const auto& d : drawn) {
                INFO("layout " << id << ", profile " << profile << ": " << d.first << " [" << d.second.l << ".."
                     << d.second.r << " x " << d.second.t << ".." << d.second.b << "]");
                CHECK(d.second.l >= -edge);
                CHECK(d.second.t >= -edge);
                CHECK(d.second.r <= 1000000 + edge);
                CHECK(d.second.b <= 1000000 + edge);
            }
            for (size_t i = 0; i < drawn.size(); ++i)
                for (size_t j = i + 1; j < drawn.size(); ++j) {
                    const auto& a = drawn[i];
                    const auto& b = drawn[j];
                    if ((isDeck(a.first) && isDeck(b.first)) || accepted(id, a.first, b.first)) continue;
                    const int w = (std::min)(a.second.r, b.second.r) - (std::max)(a.second.l, b.second.l);
                    const int hgt = (std::min)(a.second.b, b.second.b) - (std::max)(a.second.t, b.second.t);
                    INFO("layout " << id << ", profile " << profile << ": " << a.first << " and " << b.first
                         << " share " << w << " x " << hgt);
                    CHECK_FALSE((w > tuckX && hgt > tuckY));
                }
        }
    }
    CHECK(drawnTotal > 0);
    host.shutdown();
}

TEST_CASE("presets: a settings file written out as a preset (tools/presets/make_preset.sh)") {
    const char* saveWin = saveDir("make");
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);

    // The tool's run: a player's settings file in, the preset out. Without it,
    // the same path on a layout made here.
    const char* from = std::getenv("MXBMRP3_PRESET_FROM");
    const char* out = std::getenv("MXBMRP3_PRESET_OUT");
    const char* name = std::getenv("MXBMRP3_PRESET_NAME");
    if (from && out && name) {
        const std::string text = ini::readFile(from);
        REQUIRE_MESSAGE(!text.empty(), "cannot read " << from);
        host.writeSettingsFile(saveWin, text);
        host.loadSettings(saveWin);
        // A shipped layout is one setup for every session, the player's Practice
        // one: Auto-switch ships off, so that is the one most players would see.
        host.switchProfile(0);
        host.copyProfileToAll();
        // A shipped layout is for every player, and the companion window is one
        // player's second monitor: its place and on/off stay out, or picking the
        // layout decouples those HUDs there for everyone. (My layout keeps them:
        // it is the player's own.)
        std::string preset;
        size_t at = 0;
        const std::string built = host.presetBuild(name);
        while (at < built.size()) {
            size_t end = built.find('\n', at);
            end = end == std::string::npos ? built.size() : end + 1;
            if (built.compare(at, 9, "companion") != 0) preset.append(built, at, end - at);
            at = end;
        }
        REQUIRE(ini::writeFile(out, preset));
        MESSAGE("wrote " << out);
        host.shutdown();
        return;
    }

    REQUIRE(host.setHudOffset("standings_hud", 0.2f, 0.7f));
    REQUIRE(host.setHudVisible("standings_hud", true));
    const ini::Map p = ini::parse(host.presetBuild("Test"));
    CHECK(p.at({"pack", "name"}) == "Test");
    // Changed on the profile the player is on (Practice) only, so it is that
    // profile's; a HUD that shows also pins its place in the others.
    CHECK(std::stof(p.at({"StandingsHud:Practice", "offsetX"})) == doctest::Approx(0.2f));
    CHECK(p.at({"StandingsHud:Practice", "visible"}) == "1");
    CHECK(p.count({"StandingsHud:Race", "offsetX"}) == 1);
    // Only a layout: none of the player's own sections.
    for (const auto& e : p) {
        CHECK(e.first.first != "General");
        CHECK(e.first.first != "Hotkeys");
    }
    host.shutdown();
}

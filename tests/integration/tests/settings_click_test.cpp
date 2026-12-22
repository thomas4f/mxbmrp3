// ============================================================================
// tests/integration/tests/settings_click_test.cpp
// The settings-menu CLICK path, headless. The harness can't synthesize OS mouse
// input, so two seams drive the real paths: MXBMRP3_Test_SettingsStepSlider
// presses a slider's track where its next value sits and releases
// (handleControlPress -> updateSliderDrag), and MXBMRP3_Test_SettingsPickDropdown
// opens a dropdown and clicks an entry of its list (handleClick on the box, then
// on the DROPDOWN_OPTION).
//
// Invariants pinned:
//  1. A slider moves on its own grid: GapBar Width by 1%, Range by 250 ms over
//     Auto..5000 ms, the Records count by 1, and it CLAMPS at both ends.
//  2. A dropdown pick sets that entry, wrapping past either end of the list.
//  3. Values changed through either path persist through the real save path
//     (the INI is the black-box output, same idiom as the persist/defer tests).
//
// GapBar slider layout order (settings_tab_gap_bar.cpp registration order):
//   Opacity, Scale (kStd), then Width, Range, Freeze, Marker scale.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static const char* SAVE = "Z:\\tmp\\mxbmrp3-tests\\settings_click\\";
static const char* INI  =
    "Z:\\tmp\\mxbmrp3-tests\\settings_click\\mxbmrp3\\mxbmrp3_settings.ini";

// Read "key=value" for a HUD section, honoring the sparse-save layout: a value
// the user changed lives in the ACTIVE profile's diff section ("[Sec:Practice]"
// here — tests start on the Practice profile), while an untouched value exists
// only in the base "[Sec]" section. Profile wins when present. -1 when absent.
static int iniIntOne(const char* path, const std::string& header, const std::string& key) {
    std::ifstream f(path);
    std::string line;
    bool in = false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] == '[') {
            in = (line == header);
            continue;
        }
        if (in && line.rfind(key + "=", 0) == 0) {
            return std::stoi(line.substr(key.size() + 1));
        }
    }
    return -1;
}
static int iniInt(const char* path, const std::string& section, const std::string& key) {
    int v = iniIntOne(path, "[" + section + ":Practice]", key);
    return (v >= 0) ? v : iniIntOne(path, "[" + section + "]", key);
}

// The same lookup for a key whose value is a NAME rather than a number. Empty
// when absent. (iniIntOne std::stoi's the value, so it cannot read these -- it
// throws.)
static std::string iniStrOne(const char* path, const std::string& header, const std::string& key) {
    std::ifstream f(path);
    std::string line;
    bool in = false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] == '[') {
            in = (line == header);
            continue;
        }
        if (in && line.rfind(key + "=", 0) == 0) {
            return line.substr(key.size() + 1);
        }
    }
    return std::string();
}
static std::string iniStr(const char* path, const std::string& section, const std::string& key) {
    std::string v = iniStrOne(path, "[" + section + ":Practice]", key);
    return !v.empty() ? v : iniStrOne(path, "[" + section + "]", key);
}

// labelMode's ordinal, read back from its NAME. The gap bar used to write this key
// as a bare int and now writes the name Map and Radar always wrote (one enum, one
// spelling -- see stringToLabelMode); the dropdown assertions below are about picking
// and wrapping, so they keep their modular arithmetic and this does the translation.
// -1 for an unknown or absent value, which fails the REQUIRE below rather than
// quietly reading as NONE.
// Every HUD tab opens with the standard Opacity and Scale sliders, so a tab's
// own sliders start at this index.
static const int kStd = 2;

// The Gap Bar's Reference cycle position from the saved key: Default (written
// as HudDefaults::REFERENCE_FOLLOW, 3) is state 0, then Session PB, All-time,
// Last lap and Server best (stored past Default, as 4).
static int iniRefState(const char* path, const std::string& section) {
    const int v = iniInt(path, section, "reference");
    return v == 3 ? 0 : (v < 3 ? v + 1 : v);
}

static int iniLabelMode(const char* path, const std::string& section) {
    const std::string v = iniStr(path, section, "labelMode");
    if (v == "NONE") return 0;
    if (v == "POSITION") return 1;
    if (v == "RACE_NUM") return 2;
    if (v == "BOTH") return 3;
    return -1;
}

TEST_CASE("settings clicks: sliders step on their grid, clamp, and persist") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(SAVE);

    // Open the menu on the Gap Bar tab; a draw builds the click regions.
    host.showSettings(true);
    host.setActiveTab("Gap Bar");
    host.draw();

    // The standard Opacity and Scale lead (kStd), then Width, Range, Freeze and
    // Marker scale.
    REQUIRE(host.sliderCount() == kStd + 4);

    // Baseline from the real save path.
    host.save();
    const int width0 = iniInt(INI, "GapBarHud", "barWidth");
    const int range0 = iniInt(INI, "GapBarHud", "gapRange");
    REQUIRE(width0 >= 50);
    REQUIRE(range0 == 750);   // GapBarHud::RANGE_AUTO, the default

    // --- 1. Width (index kStd, 1% grid) ---------------------------------------
    REQUIRE(host.stepSlider(kStd, /*up=*/true));
    REQUIRE(host.stepSlider(kStd, /*up=*/true));
    host.save();
    CHECK(iniInt(INI, "GapBarHud", "barWidth") == width0 + 2);

    // Clamp at the 400% max: step past it, then verify the ceiling holds and a
    // single down steps back off it.
    for (int i = 0; i < 400; ++i) host.stepSlider(kStd, true);
    host.save();
    CHECK(iniInt(INI, "GapBarHud", "barWidth") == 400);
    REQUIRE(host.stepSlider(kStd, /*up=*/false));
    host.save();
    CHECK(iniInt(INI, "GapBarHud", "barWidth") == 399);

    // --- 2. Range (index kStd + 1): 250 ms over Auto..5000 ms ------------------
    // Auto is the step below 1s: down from it clamps, up from it is 1s.
    host.stepSlider(kStd + 1, /*up=*/false);
    host.save();
    CHECK(iniInt(INI, "GapBarHud", "gapRange") == range0);         // clamped at Auto
    REQUIRE(host.stepSlider(kStd + 1, /*up=*/true));
    host.save();
    CHECK(iniInt(INI, "GapBarHud", "gapRange") == 1000);
    for (int i = 0; i < 20; ++i) host.stepSlider(kStd + 1, true);
    host.save();
    CHECK(iniInt(INI, "GapBarHud", "gapRange") == 5000);           // clamped, not wrapped
    REQUIRE(host.stepSlider(kStd + 1, /*up=*/false));
    host.save();
    CHECK(iniInt(INI, "GapBarHud", "gapRange") == 4750);

    // --- 3. Records count: whole steps of 1 ------------------------------------
    host.setActiveTab("Records");
    host.draw();
    REQUIRE(host.sliderCount() == kStd + 1);
    host.save();
    const int recs0 = iniInt(INI, "RecordsHud", "recordsToShow");
    REQUIRE(recs0 >= 3);
    REQUIRE(host.stepSlider(kStd, /*up=*/true));
    REQUIRE(host.stepSlider(kStd, /*up=*/true));
    host.save();
    CHECK(iniInt(INI, "RecordsHud", "recordsToShow") == recs0 + 2);

    // Out-of-range index is a clean miss, not a crash.
    CHECK_FALSE(host.stepSlider(99, true));

    host.shutdown();
}

// ============================================================================
// The dropdowns (CycleControl descriptors), picked through the real click path
// on the Gap Bar tab, which carries four live ones in layout order:
//   0 = Reference (N=5, Default first), 1 = Mode (marker mode, N=4),
//   2 = Marker colors (N=3), 3 = Marker labels (N=4).
// Marker icon has nothing to pick in the test install (no icons), so it draws
// greyed with no list. Splits is a tick box. The pick wraps in BOTH directions, and persistence goes
// through the real save path like the slider test above.
// ============================================================================
// (Reuses the runner-created save dir - the runner pre-creates only
// SAVE_ROOT/<test-name>, and the assertions below are relative to the freshly
// read baseline, so earlier cases' leftovers don't matter.)
static const char* SAVE_CYCLE = SAVE;
static const char* INI_CYCLE  = INI;

TEST_CASE("settings clicks: dropdown picks wrap both directions and persist") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(SAVE_CYCLE);

    // Select the tab BEFORE opening the menu: show() rebuilds the click
    // regions for the active tab, while a bare setActiveTab after show() does
    // not - the INI restored by startup() (written by the previous case) would
    // otherwise leave the previous session's tab regions in place.
    host.setActiveTab("Gap Bar");
    host.showSettings(true);
    host.draw();

    // Live dropdowns on this tab: Reference, Mode, Marker colors, Marker icon,
    // Marker labels. Marker icon is a list only where the install has shape
    // icons to pick from, which depends on what earlier gates left in the shared
    // test install, so Labels is found as the LAST one. Splits is a tick box,
    // clicked by its row below.
    const int count = host.dropdownCount();
    REQUIRE((count == 4 || count == 5));
    const int labels = count - 1;

    host.save();
    const int ref0    = iniRefState(INI_CYCLE, "GapBarHud");
    const int marker0 = iniInt(INI_CYCLE, "GapBarHud", "markerMode");
    const int label0  = iniLabelMode(INI_CYCLE, "GapBarHud");
    REQUIRE(ref0 >= 0);
    REQUIRE(marker0 >= 0);
    REQUIRE(label0 >= 0);

    // --- Marker labels (the last dropdown, N=4): full forward wrap ---------------------
    REQUIRE(host.pickDropdown(labels, /*up=*/true));
    host.save();
    CHECK(iniLabelMode(INI_CYCLE, "GapBarHud") == (label0 + 1) % 4);
    for (int i = 0; i < 3; ++i) REQUIRE(host.pickDropdown(labels, true));
    host.save();
    CHECK(iniLabelMode(INI_CYCLE, "GapBarHud") == label0);   // wrapped home

    // Backward from the base value wraps through the top end.
    REQUIRE(host.pickDropdown(labels, /*up=*/false));
    host.save();
    CHECK(iniLabelMode(INI_CYCLE, "GapBarHud") == (label0 + 3) % 4);
    REQUIRE(host.pickDropdown(labels, /*up=*/true));                       // back home
    host.save();
    CHECK(iniLabelMode(INI_CYCLE, "GapBarHud") == label0);

    // --- Mode (index 1, N=4): one step each way is symmetric -----------------
    REQUIRE(host.pickDropdown(1, true));
    host.save();
    CHECK(iniInt(INI_CYCLE, "GapBarHud", "markerMode") == (marker0 + 1) % 4);
    REQUIRE(host.pickDropdown(1, false));
    host.save();
    CHECK(iniInt(INI_CYCLE, "GapBarHud", "markerMode") == marker0);

    // --- Splits (a tick box): a click on its row flips it, a second flips back
    const int splits0 = iniInt(INI_CYCLE, "GapBarHud", "showSplits");
    REQUIRE(splits0 >= 0);
    float sx = 0.0f, sy = 0.0f;
    REQUIRE(host.settingsRegionCenter("gap_bar.splits", &sx, &sy));
    host.clickAt(sx, sy);
    host.save();
    CHECK(iniInt(INI_CYCLE, "GapBarHud", "showSplits") == 1 - splits0);
    host.draw();
    host.clickAt(sx, sy);
    host.save();
    CHECK(iniInt(INI_CYCLE, "GapBarHud", "showSplits") == splits0);

    // --- Reference (index 0, N=5): Default / Session PB / All-time / Last lap / Server best
    REQUIRE(host.pickDropdown(0, true));
    host.save();
    CHECK(iniRefState(INI_CYCLE, "GapBarHud") == (ref0 + 1) % 5);
    for (int i = 0; i < 4; ++i) REQUIRE(host.pickDropdown(0, true));
    host.save();
    CHECK(iniRefState(INI_CYCLE, "GapBarHud") == ref0);   // wrapped home
    REQUIRE(host.pickDropdown(0, false));
    host.save();
    CHECK(iniRefState(INI_CYCLE, "GapBarHud") == (ref0 + 4) % 5);
    REQUIRE(host.pickDropdown(0, true));
    host.save();
    CHECK(iniRefState(INI_CYCLE, "GapBarHud") == ref0);

    // Out-of-range index is a clean miss, not a crash.
    CHECK_FALSE(host.pickDropdown(99, true));

    host.shutdown();
}

// ============================================================================
// Rumble slider profile-binding guard (SteppedControl::valid): the Rumble
// tab's slider descriptors bind raw pointers into the ACTIVE rumble config at
// layout time. In per-bike mode a bike swap while the menu is open makes that
// binding stale - a drag through the old layout used to land on the PREVIOUS
// bike's profile. The guard drops such a drag (neither profile changes) and
// dirties the layout so the next frame rebuilds against the new profile.
// ============================================================================
static const char* SAVE_RUMBLE = SAVE;   // shared runner-created save dir

TEST_CASE("rumble sliders: bike swap under an open menu can't edit the stale profile") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(SAVE_RUMBLE);

    host.rumbleSetPerBike(true);
    host.eventInit("Guard Track", "Guard Rider", 1600.0f, 2, "Bike A");

    // Tab before show(), so the menu opens with the Rumble regions built
    // (see the dropdown case above).
    host.setActiveTab("Rumble");
    host.showSettings(true);
    host.draw();                                  // layout binds bike A's profile
    REQUIRE(host.sliderCount() >= kStd + 4);      // 4 sliders per effect row

    // Slider kStd = Bumps Light (percentFloat, default Off = 0.00), after the
    // standard Opacity and Scale.
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.0f));
    REQUIRE(host.stepSlider(kStd, /*up=*/true));   // +1% edits bike A's profile
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.01f));

    // Swap to bike B WITHOUT redrawing: the menu still shows bike A's layout.
    host.eventInit("Guard Track", "Guard Rider", 1600.0f, 2, "Bike B");
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.0f));  // B at default

    // A drag on the stale layout must be dropped: bike B stays untouched...
    REQUIRE(host.stepSlider(kStd, /*up=*/true));
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.0f));
    // ...and bike A keeps exactly its one deliberate edit (no stray +1%).
    host.eventInit("Guard Track", "Guard Rider", 1600.0f, 2, "Bike A");
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.01f));

    // After a redraw the layout rebinds to the active profile and edits it.
    host.eventInit("Guard Track", "Guard Rider", 1600.0f, 2, "Bike B");
    host.draw();                                  // the dropped drag dirtied the layout
    REQUIRE(host.stepSlider(kStd, /*up=*/true));
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.01f)); // edits B now

    // Bike A's tune survives the whole exchange.
    host.eventInit("Guard Track", "Guard Rider", 1600.0f, 2, "Bike A");
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.01f));

    host.shutdown();
}

// ============================================================================
// Gap Bar marker mode OFF draws no markers. The bar is a flat map of the lap, so
// the rider's OWN marker slides along it; a player asked for a way to stop
// "something sliding across the top of the screen", and Off is that: the marker
// row gone, the bar and the gap text kept. Asserted on the rendered quads: with a
// track position the self marker is one icon quad in Ghost mode, and Off must
// draw exactly that one fewer. Reached the way the player reaches it, by picking
// it from the Mode dropdown, and the value 3 round-trips through the file.
// ============================================================================
TEST_CASE("settings clicks: Gap Bar marker mode Off removes the marker row from the render") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(SAVE_CYCLE);
    REQUIRE(host.hasQuadRects());

    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(6, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(10, "Alice");
    host.runInit(6);
    host.runStart();
    host.raceTrackPosition({ { 10, 0.30f } });      // the self marker has somewhere to be
    REQUIRE(host.setHudVisible("gap_bar_hud", true));

    host.setActiveTab("Gap Bar");
    host.showSettings(true);
    host.draw();
    // Start from Ghost (0): no reference lap yet, so the only marker is the rider's own.
    host.save();
    int mode = iniInt(INI_CYCLE, "GapBarHud", "markerMode");
    REQUIRE(mode >= 0);
    while (mode != 0) { REQUIRE(host.pickDropdown(1, true)); host.save(); mode = iniInt(INI_CYCLE, "GapBarHud", "markerMode"); }
    host.draw();
    const size_t ghostQuads = host.hudQuadRects("gap_bar_hud").size();
    REQUIRE(ghostQuads > 0);

    // Ghost -> Opponents -> Both -> Off (Mode is dropdown 1; Reference sits before it).
    for (int i = 0; i < 3; ++i) REQUIRE(host.pickDropdown(1, true));
    host.save();
    CHECK(iniInt(INI_CYCLE, "GapBarHud", "markerMode") == 3);
    host.draw();
    const size_t offQuads = host.hudQuadRects("gap_bar_hud").size();
    CHECK_MESSAGE(offQuads + 1 == ghostQuads,
                  "Off should draw exactly the self marker fewer: " << ghostQuads << " quads in Ghost, " << offQuads << " in Off");

    // One more step wraps back to Ghost, and the marker returns.
    REQUIRE(host.pickDropdown(1, true));
    host.save();
    CHECK(iniInt(INI_CYCLE, "GapBarHud", "markerMode") == 0);
    host.draw();
    CHECK(host.hudQuadRects("gap_bar_hud").size() == ghostQuads);
}

// ============================================================================
// Every "hold the time after a split or the line" setting shares one default
// and range (hud/freeze_duration.h): Timing's Freeze, the Gap Bar's Freeze and
// the Lap Log's Gap freeze, 5 s. They had drifted to 5 s / 3 s / 3 s. Those
// three now follow the General tab's Freeze default out of the box (written as
// FreezeDuration::FOLLOW_DEFAULT, -1000), which holds that 5 s. The
// Pitboard's At Splits Freeze (a fixed 10 s until it became a setting) keeps
// 10 s and has no Off (a zero hold would hide the board for good): its slider
// runs 1 s to 10 s.
// ============================================================================
TEST_CASE("freeze settings share one default, and the Pitboard's runs 1-10 s and persists") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(SAVE);

    host.save();
    CHECK(iniInt(INI, "General",     "defaultFreeze")   == 5000);
    CHECK(iniInt(INI, "TimingHud",   "displayDuration") == -1000);
    CHECK(iniInt(INI, "GapBarHud",   "freezeDuration")  == -1000);
    CHECK(iniInt(INI, "LapLogHud",   "freezeDuration")  == -1000);
    CHECK(iniInt(INI, "PitboardHud", "freezeDuration")  == 10000);

    // Pitboard tab: Freeze is its one slider after the standard Opacity and
    // Scale (default mode At Splits, so it is live).
    host.showSettings(true);
    host.setActiveTab("Pitboard");
    host.draw();
    REQUIRE(host.sliderCount() == kStd + 1);

    // 10 s is the top: a step up stays there. Down it goes a second at a time,
    // and stops at 1 s, never 0.
    host.stepSlider(kStd, /*up=*/true);
    host.save();
    CHECK(iniInt(INI, "PitboardHud", "freezeDuration") == 10000);
    REQUIRE(host.stepSlider(kStd, /*up=*/false));
    host.save();
    CHECK(iniInt(INI, "PitboardHud", "freezeDuration") == 9000);
    for (int i = 0; i < 10; ++i) host.stepSlider(kStd, /*up=*/false);
    host.save();
    CHECK(iniInt(INI, "PitboardHud", "freezeDuration") == 1000);

    host.shutdown();
}

// ============================================================================
// Rumble's split caret (Bumps, Lockup) sits in its row's gutter, and hovering it
// must still read as hovering the row: the row's description shows. Its click
// region used to be pushed BEFORE the row's tooltip region, and hover takes the
// first match, so the caret swallowed the hover and the description reset to the
// tab's. A click on it must still split the row (clicks skip tooltip regions).
// ============================================================================
TEST_CASE("rumble split caret: hovering it shows the row's description, clicking it splits") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(SAVE_RUMBLE);
    REQUIRE(host.hasInjectedMouse());
    REQUIRE(host.hasStringRows());

    host.setActiveTab("Rumble");
    host.showSettings(true);
    host.draw();

    auto strings = [&]() {
        std::vector<std::string> out;
        for (const auto& r : host.hudStringRows("settings_hud")) out.push_back(r.text);
        return out;
    };
    auto shows = [&](const char* needle) {
        for (const auto& t : strings()) if (t.find(needle) != std::string::npos) return true;
        return false;
    };

    // The gutter starts at the table's left edge, where the "Effects" heading is
    // drawn; the row's centre line comes from its own tooltip region.
    double gutterX = -1.0;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.text == "Effects") { gutterX = r.x; break; }
    }
    REQUIRE(gutterX >= 0.0);
    float rowCx = 0.0f, rowCy = 0.0f;
    REQUIRE(host.settingsRegionCenter("rumble.bumps", &rowCx, &rowCy));
    const float caretX = static_cast<float>(gutterX) + 0.004f;

    REQUIRE_FALSE(shows("suspension travel"));
    host.injectMouse(true, caretX, rowCy, 0);
    host.draw();
    host.draw();
    CHECK(shows("suspension travel"));

    REQUIRE_FALSE(shows("- Front"));
    host.clickAt(caretX, rowCy);
    host.draw();
    CHECK(shows("- Front"));

    host.injectMouse(false);
    host.shutdown();
}

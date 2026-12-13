// ============================================================================
// tests/integration/tests/hud_group_list_test.cpp
// THE GROUPED HUD LISTS: the Widgets and Decks tabs, groups of HUDs in one
// scrolling list of cards (hud_group_list.cpp draws both).
//
// What the scrolling must not cost, each pinned here:
//   * every widget and every deck is still reachable -- stepping from the top
//     to the foot shows each row, and each list starts with its first group;
//   * the list fits the panel unthemed and under thin and fat section cards
//     (its height is priced from row counts and the theme's card terms);
//   * a Find result for a row out of view scrolls the list to it, lit, and the
//     Find index still holds every row, not the rows in view;
//   * the Prestige badge's "New" row is scrolled into view when the tab opens
//     -- a band nobody scrolls to announces nothing -- and once seen, the tab
//     opens where it was left;
//   * the Decks tab's Style and Carousel cards sit above its list, a row per
//     deck with its own Visible, Opacity and Scale and no Title or Texture
//     column (those are every deck's), reachable by scrolling; a row's Scale
//     sizes its deck alone;
//   * a dropdown opened on a scrolled row opens at that row, and the wheel
//     shuts an open one.
// The groups and their order are the settings_tab_*.cpp files'; this file names
// rows only by tooltip id, so a regrouping that keeps every row passes. The
// list mechanics themselves are settings_scroll_test.cpp's.
// ============================================================================
#include "deck_fixture.h"
#include "doctest.h"
#include "ini.h"
#include "integration_main.h"
#include "plugin_host.h"
#include <cmath>
#include <string>
#include <vector>

namespace {

const char* const kRows[] = {
    "widgets.speed", "widgets.gear", "widgets.rpm", "widgets.fuel",
    "widgets.lap", "widgets.position", "widgets.time", "widgets.crashes",
    "widgets.gamepad", "widgets.bars",
    "widgets.clock", "widgets.now_playing", "widgets.tacho", "widgets.speedo",
    "widgets.lean", "widgets.slide", "widgets.wheelie", "widgets.gforce", "widgets.compass",
    "widgets.toggles", "widgets.pointer",
};

bool drawn(PluginHost& host, const char* id) {
    float x = 0.0f, y = 0.0f;
    return host.settingsRegionCenter(id, &x, &y);
}

constexpr int WIDGETS_LIST = 4;   // ScrollView::WIDGETS

// Move the list `notches` steps (the scrollbar track's shortest move).
void scrollBy(PluginHost& host, int notches) {
    REQUIRE(host.settingsScroll(WIDGETS_LIST).laidOut);
    host.stepScroll(WIDGETS_LIST, notches);
}

void start(PluginHost& host, const char* dir) {
    REQUIRE(host.loaded());
    host.startup(dir);
    REQUIRE_MESSAGE(host.hasInjectedMouse(), "build without the mouse stand-in");
    host.showSettings(true);
    host.setActiveTab("Widgets");
    host.draw();
    // A release's "New" rows scroll the list to themselves when the tab opens
    // (the Prestige case below pins that): spend them, and start at the top.
    for (const char* id : kRows) host.hoverSettingsRow(id);
    host.draw();
    scrollBy(host, -50);
}

}  // namespace

TEST_CASE("widgets tab: one list, every widget reachable by scrolling, the most-used first, Interface last") {
    PluginHost host(dllPath());
    start(host, "Z:\\tmp\\mxbmrp3-tests\\widgets_tab_list\\");

    const PluginHost::ScrollView top = host.settingsScroll(WIDGETS_LIST);
    CHECK(top.shown == doctest::Approx(0.0f));
    CHECK(top.maxRest > 0.0f);      // more rows than the card shows: it scrolls
    CHECK(top.thumbH > 0.0f);       // ...and says so
    CHECK(host.settingsOverflowRows() == doctest::Approx(0.0));
    CHECK(drawn(host, "widgets.speed"));   // the most-used widget leads
    CHECK_FALSE(drawn(host, "widgets.compass"));
    CHECK_FALSE(drawn(host, "widgets.pointer"));   // Interface is last, out of the way

    const size_t n = sizeof(kRows) / sizeof(kRows[0]);
    std::vector<bool> seen(n, false);
    for (int guard = 0; guard < 40; ++guard) {
        for (size_t i = 0; i < n; ++i) seen[i] = seen[i] || drawn(host, kRows[i]);
        const float before = host.settingsScroll(WIDGETS_LIST).target;
        scrollBy(host, 1);
        if (host.settingsScroll(WIDGETS_LIST).target == doctest::Approx(before)) break;
    }
    CHECK(host.settingsScroll(WIDGETS_LIST).target == doctest::Approx(top.maxRest));
    CHECK(drawn(host, "widgets.pointer"));   // ...and at the foot
    CHECK_FALSE(drawn(host, "widgets.speed"));
    for (size_t i = 0; i < n; ++i) CHECK_MESSAGE(seen[i], kRows[i] << " never came into view");
    CHECK(host.settingsOverflowRows() == doctest::Approx(0.0));
    host.injectMouse(false);
    host.shutdown();
}

// HudManager::inGroup's Widgets list is kept by hand, apart from the tab's rows,
// and has dropped rows twice: Crash and Prestige, then GP Bikes' Tyre Temp and
// ECU -- each sat through a master toggle that took every other widget off
// screen. The tab's own rows are the oracle, so a row added there is held to
// the group the day it lands. Interface (Toggles, Pointer) is chrome and stays
// out. This suite loads the MX Bikes DLL, so a row another game alone has is
// compared only when that game's build runs this test; Prestige is unlocked
// here so its row has a HUD to compare.
TEST_CASE("widgets tab: every gauge row is in the Widgets master group, Interface is not") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\widgets_tab_group\\");
    host.setPrestige(1);
    CHECK(host.widgetRowsOutsideGroup() == "widgets.toggles,widgets.pointer");
    host.shutdown();
}

// Pointer Off leaves the settings menu to its hotkey (nothing to click it open
// with while racing), so the row's tooltip is a WARNING: it draws in the slot
// the Spotter tab's Beta notice uses, where every other row's draws Muted.
TEST_CASE("widgets tab: the Pointer row's tooltip is a warning, its neighbour's is not") {
    PluginHost host(dllPath());
    start(host, "Z:\\tmp\\mxbmrp3-tests\\widgets_tab_pointer_warn\\");
    scrollBy(host, 50);   // Interface is last

    // The first line of whatever tooltip the description box shows
    const auto tooltipLine = [&](const char* id, PluginHost::DrawnText* out) {
        float x = 0.0f, y = 0.0f;
        REQUIRE(host.settingsRegionCenter(id, &x, &y));
        host.injectMouse(true, x, y, 0);
        host.draw();
        for (const PluginHost::DrawnText& t : host.lastStrings()) {
            if (t.text.rfind("Off = only in the settings menu", 0) == 0) { *out = t; return true; }
        }
        return false;
    };
    PluginHost::DrawnText warn{};
    REQUIRE(tooltipLine("widgets.pointer", &warn));
    // The same box, hovering Toggles: its first line sits where Pointer's did
    float x = 0.0f, y = 0.0f;
    REQUIRE(host.settingsRegionCenter("widgets.toggles", &x, &y));
    host.injectMouse(true, x, y, 0);
    host.draw();
    bool found = false;
    for (const PluginHost::DrawnText& t : host.lastStrings()) {
        if (t.x == doctest::Approx(warn.x) && t.y == doctest::Approx(warn.y)) {
            found = true;
            CHECK(t.text.rfind("Off = only", 0) != 0);
            CHECK_MESSAGE(t.color != warn.color, "the Pointer tooltip draws like any other");
        }
    }
    CHECK(found);
    host.injectMouse(false);
    host.shutdown();
}

// The list's height is priced from row counts and the theme's card terms
// (settings_tab_widgets.cpp), so it is checked unthemed and under synthetic
// themes whose card pads differ: a thin card and a fat one.
TEST_CASE("widgets tab: the list fits, themed or not, top and foot") {
    PluginHost host(dllPath());
    start(host, "Z:\\tmp\\mxbmrp3-tests\\widgets_tab_themes\\");
    REQUIRE_MESSAGE(host.hasThemeGeometry(), "theme hooks not exported");
    struct Skin { const char* name; float frame, card; };
    for (const Skin& skin : { Skin{ "", 0.0f, 0.0f }, Skin{ "wt-thin", 1.0f, 1.0f }, Skin{ "wt-fat", 1.0f, 2.0f } }) {
        const std::string skinName = skin.name[0] ? skin.name : "unthemed";
        CAPTURE(skinName);
        if (skin.name[0]) {
            host.installTheme(skin.name, skin.frame, skin.card, /*titleBand=*/1, /*card=*/1,
                              /*cardSprites=*/true, /*buttonSprites=*/true);
        }
        host.setActiveTab("Timing");
        host.setActiveTab("Widgets");
        host.draw();
        scrollBy(host, -50);
        CHECK(host.settingsOverflowRows() == doctest::Approx(0.0));
        CHECK(drawn(host, "widgets.speed"));
        scrollBy(host, 50);
        CHECK(host.settingsOverflowRows() == doctest::Approx(0.0));
        CHECK(drawn(host, "widgets.compass"));
    }
    host.injectMouse(false);
    host.shutdown();
}

TEST_CASE("widgets tab: a Find result scrolls to its widget, and the index holds every row") {
    PluginHost host(dllPath());
    start(host, "Z:\\tmp\\mxbmrp3-tests\\widgets_tab_find\\");
    REQUIRE(drawn(host, "widgets.speed"));
    REQUIRE_FALSE(drawn(host, "widgets.compass"));   // the test needs it out of view

    std::vector<std::string> lines;
    REQUIRE(host.settingsFind("compass", &lines) > 0);
    bool found = false;
    for (const std::string& l : lines) {
        if (l.rfind("Widgets|", 0) == 0 && l.find("|widgets.compass|") != std::string::npos) found = true;
    }
    CHECK_MESSAGE(found, "the Find index lost a widget that is out of view");

    host.draw();
    float x = 0.0f, y = 0.0f;
    REQUIRE(host.settingsRegionCenter("widgets.compass", &x, &y));   // the result row
    host.clickAt(x, y);
    CHECK(host.activeTab() == "Widgets");
    CHECK(host.settingsFindLanding() == "widgets.compass");
    CHECK(drawn(host, "widgets.compass"));
    host.injectMouse(false);
    host.shutdown();
}

TEST_CASE("widgets tab: an unlocked Prestige badge's New row is scrolled into view") {
    PluginHost host(dllPath());
    start(host, "Z:\\tmp\\mxbmrp3-tests\\widgets_tab_prestige\\");
    REQUIRE_FALSE(drawn(host, "widgets.prestige"));   // not earned: no row
    host.setPrestige(1);
    REQUIRE(host.openSettingsTab("Timing"));
    REQUIRE(host.openSettingsTab("Widgets"));
    CHECK(drawn(host, "widgets.prestige"));
    // Hovered, the band is spent, and the tab opens where it was left.
    host.hoverSettingsRow("widgets.prestige");
    scrollBy(host, -50);
    REQUIRE(host.openSettingsTab("Timing"));
    REQUIRE(host.openSettingsTab("Widgets"));
    CHECK(drawn(host, "widgets.speed"));
    host.injectMouse(false);
    host.shutdown();
}

// ---------------------------------------------------------------------------
// THE DECKS TAB: the same list, under the Style and Carousel cards.
namespace {

const char* const kDeckRows[] = {
    "decks.race", "decks.standings", "decks.session", "decks.notice",
    "decks.timing", "decks.gap", "decks.rival", "decks.laplog",
    "decks.speed", "decks.fuel",
    "decks.wheelie", "decks.slide", "decks.spin", "decks.combo",
    "decks.inputs", "decks.media", "decks.carousel",
};

constexpr int DECKS_LIST = 6;   // ScrollView::DECKS

void openDecksTab(PluginHost& host, const char* dir) {
    REQUIRE(host.loaded());
    host.startup(dir);
    REQUIRE_MESSAGE(host.hasInjectedMouse(), "build without the mouse stand-in");
    host.showSettings(true);
    host.setActiveTab("Decks");
    host.draw();
    for (const char* id : kDeckRows) host.hoverSettingsRow(id);   // spend the "New" rows
    host.draw();
    REQUIRE(host.settingsScroll(DECKS_LIST).laidOut);
    host.stepScroll(DECKS_LIST, -50);
}

}  // namespace

TEST_CASE("decks tab: a row per deck, Visible, Shape, Opacity and Scale, reachable by scrolling, under fixed cards") {
    PluginHost host(dllPath());
    openDecksTab(host, "Z:\\tmp\\mxbmrp3-tests\\decks_tab_list\\");

    const PluginHost::ScrollView top = host.settingsScroll(DECKS_LIST);
    CHECK(top.shown == doctest::Approx(0.0f));
    CHECK(top.maxRest > 0.0f);      // a deck a line: it scrolls
    CHECK(host.settingsOverflowRows() == doctest::Approx(0.0));
    CHECK(drawn(host, "decks.race"));   // the first group leads
    // What every deck reads, and how the carousel turns: fixed, above
    for (const char* id : { "decks.title", "decks.bars", "decks.stamps", "decks.carousel_auto" })
        CHECK_MESSAGE(drawn(host, id), id << " is missing");
    // The labels: Visible, Shape, Opacity and Scale, and no Title or Texture
    // column (a deck's Title is the Style card's, and it draws in the panel theme).
    // "Title" is the Style card's own row label, left of the labels' line.
    float visibleY = -1.0f;
    for (const PluginHost::DrawnText& t : host.lastStrings())
        if (t.text == "Visible") visibleY = t.y;
    REQUIRE(visibleY >= 0.0f);
    int shape = 0, opacity = 0, scale = 0;
    for (const PluginHost::DrawnText& t : host.lastStrings()) {
        if (t.y != doctest::Approx(visibleY)) continue;
        CHECK_MESSAGE(t.text != "Title", "a Title column is back");
        CHECK_MESSAGE(t.text != "Texture", "a Texture column is back");
        shape += t.text == "Shape";
        opacity += t.text == "Opacity";
        scale += t.text == "Scale";
    }
    CHECK(shape == 1);
    CHECK(opacity == 1);
    CHECK(scale == 1);
    // A deck a line: Standings under Race
    float rx = 0.0f, ry = 0.0f, sx = 0.0f, sy = 0.0f;
    REQUIRE(host.settingsRegionCenter("decks.race", &rx, &ry));
    REQUIRE(host.settingsRegionCenter("decks.standings", &sx, &sy));
    CHECK(sy > ry);

    // Every deck comes into view on the way down
    const size_t n = sizeof(kDeckRows) / sizeof(kDeckRows[0]);
    std::vector<bool> seen(n, false);
    for (int guard = 0; guard < 40; ++guard) {
        for (size_t i = 0; i < n; ++i) seen[i] = seen[i] || drawn(host, kDeckRows[i]);
        const float before = host.settingsScroll(DECKS_LIST).target;
        host.stepScroll(DECKS_LIST, 1);
        if (host.settingsScroll(DECKS_LIST).target == doctest::Approx(before)) break;
    }
    for (size_t i = 0; i < n; ++i) CHECK_MESSAGE(seen[i], kDeckRows[i] << " never came into view");
    CHECK(host.settingsOverflowRows() == doctest::Approx(0.0));
    host.injectMouse(false);
    host.shutdown();
}

// The complaint this answers (a streamer, 29 Nov): "I don't think there's a
// way of me making just the standings bigger by themselves". Fails if a deck
// row's Scale moves any deck but its own.
TEST_CASE("decks tab: a deck row's Scale sizes that deck alone") {
    // Where the Standings row's Scale is in the tab's controls: found by
    // stepping through them all, in a plugin of its own (each step changes one)
    int index = -1;
    {
        PluginHost host(dllPath());
        openDecksTab(host, "Z:\\tmp\\mxbmrp3-tests\\decks_tab_scale_find\\");
        for (int i = 0; index < 0; ++i) {
            std::string id;
            const int r = host.perturbControl(i, /*alternate=*/false, id);
            REQUIRE(r >= 0);   // hook present
            if (r == 0) break;   // past the tab's last control
            if (id == "decks.standings|common.scale") index = i;
            host.draw();
        }
        host.injectMouse(false);
        host.shutdown();
    }
    REQUIRE_MESSAGE(index >= 0, "no Scale control on the Standings deck's row");

    PluginHost host(dllPath());
    openDecksTab(host, "Z:\\tmp\\mxbmrp3-tests\\decks_tab_scale\\");
    const char* const decks[] = { "race_deck", "standings_deck", "session_deck", "timing_deck", "speed_deck" };
    int before[5];
    for (int i = 0; i < 5; ++i) before[i] = host.hudScales(decks[i]).own;
    std::string id;
    REQUIRE(host.perturbControl(index, /*alternate=*/false, id) == 1);
    REQUIRE(id == "decks.standings|common.scale");
    for (int i = 0; i < 5; ++i) {
        INFO(decks[i]);
        if (std::string(decks[i]) == "standings_deck") CHECK(host.hudScales(decks[i]).own != before[i]);
        else CHECK(host.hudScales(decks[i]).own == before[i]);
    }
    host.injectMouse(false);
    host.shutdown();
}

// Each deck leans its own way (his pick, 30 Nov: a Shape per deck, Upright,
// Lean / and Lean \, in place of one Slanted switch for the set), so decks
// either side of the screen can lean toward its middle. Under Theme None
// every deck stands Upright (his pick, 2 Dec), so there the Shape column is
// greyed out, the Style card's shared Shape too: no Shape box takes a click.
// Fails if a deck row's Shape moves any deck but its own, stops being saved by
// name, or takes a click under None.
TEST_CASE("decks tab: a deck row's Shape leans that deck alone") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\decks_tab_shape\\";
    const char* const themed = "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n";
    stageCabinet(save);
    stageCabinet(save + "find\\");
    // Finds the Standings deck's Shape box, and counts every Shape box
    const auto shapeControl = [](PluginHost& host, int& shapes) {
        int found = -1;
        shapes = 0;
        for (int i = 0;; ++i) {
            std::string id;
            const int r = host.perturbControl(i, /*alternate=*/false, id);
            REQUIRE(r >= 0);   // hook present
            if (r == 0) break;   // past the tab's last control
            if ((id.size() > 12 && id.compare(id.size() - 12, 12, "|decks.shape") == 0) ||
                id.find("decks.shared_shape") != std::string::npos || id.find("decks.shape_none") != std::string::npos)
                ++shapes;
            if (id == "decks.standings|decks.shape") found = i;
            host.draw();
        }
        host.injectMouse(false);
        return found;
    };
    {
        PluginHost host(dllPath());
        openDecksTab(host, (save + "none\\").c_str());   // Theme None, the default
        int shapes = -1;
        CHECK(shapeControl(host, shapes) < 0);
        CHECK(shapes == 0);
        // ...and the Style card's, greyed too, says why on hover
        float x = 0.0f, y = 0.0f;
        CHECK(host.settingsRegionCenter("decks.shape_none", &x, &y));
        CHECK_FALSE(host.settingsRegionCenter("decks.shared_shape", &x, &y));
        host.shutdown();
    }
    int index = -1;
    {
        PluginHost host(dllPath());
        host.writeSettingsFile((save + "find\\").c_str(), themed);
        openDecksTab(host, (save + "find\\").c_str());
        int shapes = 0;
        index = shapeControl(host, shapes);
        CHECK(shapes > 1);
        float x = 0.0f, y = 0.0f;
        CHECK_FALSE(host.settingsRegionCenter("decks.shape_none", &x, &y));
        CHECK(host.settingsRegionCenter("decks.shared_shape", &x, &y));
        host.shutdown();
    }
    REQUIRE_MESSAGE(index >= 0, "no Shape control on the Standings deck's row");

    PluginHost host(dllPath());
    host.writeSettingsFile(save.c_str(), themed);
    openDecksTab(host, save.c_str());
    std::string id;
    REQUIRE(host.perturbControl(index, /*alternate=*/false, id) == 1);
    REQUIRE(id == "decks.standings|decks.shape");
    REQUIRE(host.save());
    host.injectMouse(false);
    host.shutdown();
    const ini::Map saved = ini::parse(ini::readFile(save + "mxbmrp3\\mxbmrp3_settings.ini"));
    // The profile's own value where it differs from the base section's
    const auto shapeOf = [&](const std::string& section) {
        auto it = saved.find({ section + ":Practice", "shape" });
        if (it == saved.end()) it = saved.find({ section, "shape" });
        return it == saved.end() ? std::string("(none)") : it->second;
    };
    CHECK(shapeOf("StandingsDeck") != "default");   // off the default
    CHECK(shapeOf("StandingsDeck") != "(none)");
    for (const char* other : { "RaceDeck", "SessionDeck", "TimingDeck", "SpeedDeck" }) {
        INFO(other);
        CHECK(shapeOf(other) == "default");
    }
    CHECK(shapeOf("Decks") == "auto");   // the set's, untouched
}

// The Style card's Shape is the set's: a step there redraws every deck on its
// Default that frame, not only the one the control names (DeckHud::
// setSharedShape dirties them all). Fails if the other decks wait for a
// rebuild of their own.
TEST_CASE("decks tab: the Style card's Shape redraws every deck that follows it") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\decks_tab_shared_shape\\";
    stageCabinet(save);
    const std::string settings = "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n"
                                 "[Decks]\nshape=lean\n[SpeedDeck]\nvisible=1\n[FuelDeck]\nvisible=1\n";
    stageCabinet(save + "find\\");
    int index = -1;
    {
        PluginHost host(dllPath());
        host.writeSettingsFile((save + "find\\").c_str(), settings);
        openDecksTab(host, (save + "find\\").c_str());
        for (int i = 0; index < 0; ++i) {
            std::string id;
            const int r = host.perturbControl(i, /*alternate=*/false, id);
            REQUIRE(r >= 0);
            if (r == 0) break;
            if (id.find("decks.shared_shape") != std::string::npos) index = i;
            host.draw();
        }
        host.injectMouse(false);
        host.shutdown();
    }
    REQUIRE_MESSAGE(index >= 0, "no Shape in the Style card");
    PluginHost host(dllPath());
    host.writeSettingsFile(save.c_str(), settings);
    openDecksTab(host, save.c_str());
    host.setMasterEnabled(PluginHost::Master::Decks, true);
    host.draw();
    host.draw();
    const auto width = [&](const char* deck) {
        const auto e = host.hudScreenEdges(deck);
        return e.r - e.l;
    };
    const int speed = width("speed_deck"), fuel = width("fuel_deck");
    REQUIRE(speed > 0);
    std::string id;
    REQUIRE(host.perturbControl(index, /*alternate=*/false, id) == 1);   // off Lean /
    host.draw();
    CHECK(width("speed_deck") != speed);   // both redrawn that frame
    CHECK(width("fuel_deck") != fuel);
    host.injectMouse(false);
    host.shutdown();
}

TEST_CASE("decks tab: a Find result lands on its deck, and the index holds every deck") {
    PluginHost host(dllPath());
    openDecksTab(host, "Z:\\tmp\\mxbmrp3-tests\\decks_tab_find\\");

    std::vector<std::string> lines;
    REQUIRE(host.settingsFind("carousel", &lines) > 0);
    bool found = false;
    for (const std::string& l : lines) {
        if (l.rfind("Decks|", 0) == 0 && l.find("|decks.carousel|") != std::string::npos) found = true;
    }
    CHECK_MESSAGE(found, "the Find index lost a deck");

    host.draw();
    float x = 0.0f, y = 0.0f;
    REQUIRE(host.settingsRegionCenter("decks.carousel", &x, &y));   // the result row
    host.clickAt(x, y);
    CHECK(host.activeTab() == "Decks");
    CHECK(host.settingsFindLanding() == "decks.carousel");
    CHECK(drawn(host, "decks.carousel"));
    host.injectMouse(false);
    host.shutdown();
}

// A dropdown in a scrolled list opens AT ITS ROW. The rows moved up by the
// list's offset while the open list's anchor kept the layout's y, so the list
// opened as far below its box as the list had scrolled (seen 1 Dec: the
// Widgets tab's Time and Bars lists rows below their boxes, the Carousel deck's
// Shape list off the panel's foot). Fails without SettingsLayoutContext::
// closeScrollRow moving the anchor with its row. And the wheel shuts an open
// list (SettingsHud::updateScrolls).
TEST_CASE("decks tab: a dropdown on a scrolled row opens at its row") {
    PluginHost host(dllPath());
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\decks_tab_dropdown_scrolled\\";
    stageCabinet(save);   // a theme, so the Shape boxes take a click
    host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n");
    openDecksTab(host, save.c_str());
    host.stepScroll(DECKS_LIST, 50);   // the foot: the furthest the rows ever move
    const PluginHost::ScrollView v = host.settingsScroll(DECKS_LIST);
    REQUIRE(v.shown > 2.0f);   // far enough for an unmoved anchor to miss by rows
    const float lh = v.h / v.viewLines;

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    // The first Shape box is the Carousel's: in a card above the deck rows,
    // but laid out in the list (it stays put while they scroll).
    REQUIRE(host.settingsDropdownSpan("decks.shape", &x0, &y, &w));

    // Start clean, so only the open-and-shut below can dirty it; flush and
    // draw BEFORE the snapshot, or the footer's Save -> Saved reads as a
    // string the open list added.
    host.flushIfDirty();
    REQUIRE_FALSE(host.isDirty());
    host.draw();

    using Rows = std::vector<PluginHost::StringRow>;
    Rows shut = host.hudStringRows("settings_hud");
    // How far the strings the open list added sit from the box's centre line
    // (the nearest one); -1 when the list added none (it is shut).
    const auto listGap = [&]() {
        double gap = 1e9;
        int added = 0;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            bool old = false;
            for (const auto& o : shut) {
                if (o.text == r.text && std::fabs(o.x - r.x) < 1e-5 && std::fabs(o.y - r.y) < 1e-5) old = true;
            }
            if (old) continue;
            ++added;
            gap = std::min(gap, std::fabs(r.y - y));
        }
        return added > 0 ? gap : -1.0;
    };

    host.clickAt(x0 + w * 0.5f, y);   // open
    host.draw();
    const double gap = listGap();
    REQUIRE(gap >= 0.0);      // it opened
    CHECK(gap < 1.5 * lh);    // ...at its box, not rows away

    host.clickAt(0.01f, 0.99f);   // shut
    host.draw();
    REQUIRE(listGap() < 0.0);
    // Opening and shutting a list changes no setting, so nothing is pending:
    // the box click fell through to markSettingsDirty(), and with auto-save
    // off the footer lit "Save" for a change never made.
    CHECK_FALSE(host.isDirty());

    // A dropdown above the list, on the same tab (the Carousel card's Marker),
    // opens at its box too: only a box inside a list's row moves with the row.
    REQUIRE(host.settingsDropdownSpan("decks.carousel_marker", &x0, &y, &w));
    shut = host.hudStringRows("settings_hud");
    host.clickAt(x0 + w * 0.5f, y);
    host.draw();
    const double above = listGap();
    REQUIRE(above >= 0.0);
    CHECK(above < 1.5 * lh);
    host.clickAt(0.01f, 0.99f);
    host.draw();
    REQUIRE(listGap() < 0.0);

    // At the top, open the Race deck's list (the list's first row), then wheel
    // the list a step: the list shuts. Left open, it named its control by its
    // place among the rows drawn, so with the Race row culled it opened under
    // the row that took that place.
    host.stepScroll(DECKS_LIST, -50);
    REQUIRE_MESSAGE(host.useWheelStandIn(), "build without the wheel hooks, or no X server");
    host.forceActiveSurface(0);
    float rx = 0.0f, ry = 0.0f;
    REQUIRE(host.settingsRegionCenter("decks.race", &rx, &ry));
    double shapeX = -1.0;   // the row's Shape value, in the column the Carousel's box heads
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (std::fabs(r.y + lh * 0.5 - ry) < lh * 0.3 && std::fabs(r.x - x0) < w * 0.5 &&
            r.text.rfind("Default", 0) == 0) shapeX = r.x;
    }
    REQUIRE(shapeX >= 0.0);
    const auto entries = [&]() {   // the list's names, anywhere (every deck reads Default)
        int n = 0;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.text == "Upright" || r.text == "Lean /" || r.text == "Lean \\") ++n;
        }
        return n;
    };
    host.clickAt(static_cast<float>(shapeX) + w * 0.3f, ry);
    host.draw();
    REQUIRE(entries() == 3);
    constexpr int NOTCH = 120;   // WHEEL_DELTA
    PluginHost::wheelSend(-NOTCH);
    for (int i = 0; i < 30; ++i) host.draw();
    REQUIRE(host.settingsScroll(DECKS_LIST).target > 0.0f);   // the wheel moved it
    CHECK(entries() == 0);
    host.injectMouse(false);
    host.shutdown();
}

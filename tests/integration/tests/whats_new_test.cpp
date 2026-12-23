// ============================================================================
// tests/integration/tests/whats_new_test.cpp
// THE "NEW" MARKERS APPEAR, DISMISS THE WAY THEY SAY THEY DO, AND STAY DISMISSED.
//
// The markers point players at features that landed in a settings row they have
// no reason to open (hud/settings/whats_new.h). Three things can go wrong and
// only the last is visible in a screenshot:
//
//   - they never show, and the feature stays as buried as it was;
//   - they never clear, so the menu is permanently decorated and the tag stops
//     meaning anything;
//   - they clear but do not PERSIST, so every restart re-decorates the menu --
//     which reads as the plugin having forgotten, and is the most annoying of
//     the three because it never stops.
//
// The dismissal rules are asymmetric on purpose and the asymmetry is the part
// worth pinning: opening a tab clears its TAG ("I know there is something here")
// while leaving the row BANDS, and hovering a row clears that row's band ("I have
// found it"). A test that treated them as one switch would pass against an
// implementation that cleared everything on the first click, which is the
// behaviour the split exists to avoid.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"   // writeFile

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

TEST_CASE("what's-new markers show, dismiss per rule, and persist") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\whats_new\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    // 1.38's Layouts row is CONDITIONAL too: the Appearance tab draws it only
    // with a layout installed besides My layout. Layouts are packs read from the
    // CWD-relative discovery tree, so one staged file is enough -- and it goes
    // again when the case ends, or preset_test, run after this in the same
    // process tree, would list it among its own.
    const char* kPresetDir = "plugins/mxbmrp3_data/presets/whatsnew";
    std::filesystem::create_directories(kPresetDir);
    struct RemoveDir {
        const char* dir;
        ~RemoveDir() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
    } removePreset{kPresetDir};
    REQUIRE(ini::writeFile("plugins\\mxbmrp3_data\\presets\\whatsnew\\preset.ini",
                           "[Settings]\nversion=13\n\n[pack]\nname=Whats New\n"));
    host.startup(saveWin);
    REQUIRE_MESSAGE(host.hasWhatsNew(), "MXBMRP3_Test_WhatsNew* not exported (test build?)");

    // A CONDITIONAL ROW has to have its condition met first, or its marker is
    // not live and the count below does not match the table. The Prestige row
    // is the table's Gate::Unlocked marker: the Widgets tab does not draw it
    // until a prestige level exists, and the marker is not live until then
    // either. The panel refreshes that gate as it rebuilds, so a draw with the
    // settings open is what publishes it -- which is also the only moment
    // anything in the plugin reads a marker.
    REQUIRE(host.hasPrestige());
    host.setPrestige(1);
    host.showSettings(true);
    host.draw();
    // ...and back to hidden, which is the state every subcase below starts from
    // (one of them asserts that hiding an ALREADY-hidden panel dismisses
    // nothing, and a panel left open here makes that hide a real one).
    host.showSettings(false);

    // A FRESH PLAYER: nothing dismissed, so every marker in the table is live.
    host.whatsNewReset();
    const int total = host.whatsNewLiveCount();
    REQUIRE_MESSAGE(total > 0,
                    "no live markers -- either the table is empty or every version "
                    "in it has fallen behind the build (check_whats_new.sh)");

    SUBCASE("every marker points at a row this build actually draws") {
        // THE SILENT FAILURE. A marker names a tab and a row TOOLTIP ID, and the
        // renderer bands whichever click region carries that id. Name an id no row
        // on that tab registers -- a typo, or a row that was renamed since -- and
        // nothing happens: no band, no log line, no assert. The tab still gets its
        // "New" tag, because the tag only asks whether the tab has a live marker.
        // So the menu says "something new here" and then shows nothing new, which
        // is worse than not marking it at all.
        //
        // Shared ids make this easy to get wrong in the other direction too. The pit
        // board's Texture row registers "common.texture", the id EVERY HUD's Texture
        // row uses, which is why a Marker carries a tab as well as an id -- and why
        // it is worth checking that the pairing resolves rather than assuming it.
        // (A marker on a CONDITIONAL row - 1.29's panel-theme picker, which the
        // Appearance tab hides with no themes installed - needs that condition
        // met here first, or it reads as unresolved for a reason that has nothing
        // to do with the table. installTheme() was how; 1.30's Prestige row needs
        // a prestige level, which the setup above grants.)
        REQUIRE(host.whatsNewMarkerCount() == total);
        for (int i = 0; i < host.whatsNewMarkerCount(); ++i) {
            INFO("marker " << i << ": " << host.whatsNewMarkerName(i));
            CHECK(host.whatsNewMarkerResolves(i));
            // One band per marked row. A cycler's arrows carry the row's id too,
            // and banding them spanned the whole row, over the neighbouring
            // cell of a two-column grid (Appearance > Messages, 1.32).
            CHECK(host.whatsNewBandsMatch(i));
        }
        // Opening the tabs above dismissed their tags; put the set back for the
        // cases that follow (doctest re-runs the body per subcase, but the DLL's
        // state is process-global).
        host.whatsNewReset();
    }

    SUBCASE("opening a tagged tab clears its tag and no row") {
        // The Appearance tab has room for the tag (unlike Achievements and Stream
        // Chat and Delta Trace, whose names fill their rows: WhatsNew::tabCanTag).
        REQUIRE(host.whatsNewTabTagged("Appearance"));

        REQUIRE(host.openSettingsTab("Appearance"));
        CHECK_FALSE(host.whatsNewTabTagged("Appearance"));
        // The rows on it are untouched: opening the tab says you know something
        // is here, not that you found it.
        CHECK(host.whatsNewLiveCount() == total);
    }

    SUBCASE("the Widgets tab tags again when the Prestige badge unlocks") {
        // The badge defaults off, so this marker is how a player finds it. The
        // unlock can land long after they opened the Widgets tab in this release
        // line -- and that dismissal must not swallow the tag, or the trade
        // announces itself with a band on a tab nothing points at.
        host.setPrestige(0);
        host.showSettings(true);
        host.draw();
        host.showSettings(false);
        REQUIRE(host.openSettingsTab("Widgets"));
        CHECK_FALSE(host.whatsNewTabTagged("Widgets"));
        // Off the tab before the panel next closes: closing dismisses the tab
        // it closes on, and the unlock is taken on the Achievements tab anyway.
        REQUIRE(host.openSettingsTab("General"));

        host.setPrestige(1);
        host.showSettings(true);
        host.draw();
        host.showSettings(false);
        CHECK(host.whatsNewTabTagged("Widgets"));

        // ...and opening it clears that tag like any other.
        REQUIRE(host.openSettingsTab("Widgets"));
        CHECK_FALSE(host.whatsNewTabTagged("Widgets"));
    }

    SUBCASE("a row a patch release adds tags its tab again for a player who opened it earlier in the line") {
        // A 1.35.0 player who opened the Widgets tab dismissed "T<tab>:1.35". The
        // Slide and Wheelie rows came in 1.35.1, and that old dismissal said
        // nothing about them: keyed on the line alone, the tab stayed untagged
        // and the new rows banded on a tab nothing pointed at. A tab with no
        // patch marker must keep its old dismissal, or every patch re-tags it.
        REQUIRE(host.hasWhatsNewDeserialize());
        std::string patchTab;   // a tab carrying a "MAJOR.MINOR.PATCH" marker
        for (int i = 0; i < host.whatsNewMarkerCount() && patchTab.empty(); ++i) {
            const std::string name = host.whatsNewMarkerName(i);   // "Tab / row / version"
            const std::string version = name.substr(name.rfind(" / ") + 3);
            if (std::count(version.begin(), version.end(), '.') == 2) {
                patchTab = name.substr(0, name.find(" / "));
            }
        }
        if (patchTab.empty()) {
            MESSAGE("no marker names a patch this release: the patch re-tag is unpinned "
                    "until one does");
            return;
        }
        REQUIRE(patchTab != "General");   // General is the line-only control below
        REQUIRE(host.openSettingsTab(patchTab.c_str()));
        REQUIRE(host.openSettingsTab("General"));
        const std::string now = host.whatsNewSerialize();

        // The same dismissals as the previous patch of this line wrote them: every
        // tab key's version cut back to MAJOR.MINOR.
        std::string older;
        size_t start = 0;
        while (start < now.size()) {
            size_t comma = now.find(',', start);
            if (comma == std::string::npos) comma = now.size();
            std::string key = now.substr(start, comma - start);
            const size_t colon = key.find(':');
            if (!key.empty() && key[0] == 'T' && colon != std::string::npos) {
                const size_t dot1 = key.find('.', colon);
                const size_t dot2 = dot1 == std::string::npos ? dot1 : key.find('.', dot1 + 1);
                if (dot2 != std::string::npos) key.erase(dot2);
            }
            if (!older.empty()) older += ',';
            older += key;
            start = comma + 1;
        }
        REQUIRE_MESSAGE(older != now, "opening the tab stored no patch-scoped key: " << now);
        host.whatsNewDeserialize(older.c_str());
        CHECK(host.whatsNewTabTagged(patchTab.c_str()));   // the patch's rows tag it again
        CHECK_FALSE(host.whatsNewTabTagged("General"));     // the line's dismissal still holds

        // ...and opening it clears the patch's tag like any other.
        REQUIRE(host.openSettingsTab(patchTab.c_str()));
        CHECK_FALSE(host.whatsNewTabTagged(patchTab.c_str()));
        host.whatsNewReset();
    }

    SUBCASE("a tab whose name fills the sidebar bands its sidebar row instead of the tag, and its rows band") {
        // "Delta Trace" (like "Stream Chat" and "Achievements") is 11 of the
        // sidebar's 13 label cells; the tag would overflow it. Its rows are still
        // marked. Only a release that marks a row on one of them can exercise
        // this: 1.35 marks none, so the case says so rather than passing quietly.
        const char* fullName = nullptr;
        for (const char* tab : { "Delta Trace", "Stream Chat", "Achievements" }) {
            if (host.whatsNewTabHighlighted(tab)) { fullName = tab; break; }
        }
        if (!fullName) {
            MESSAGE("no marker on a tab whose name fills the sidebar this release: "
                    "the sidebar band is unpinned until one is marked");
            return;
        }
        CHECK_FALSE(host.whatsNewTabTagged(fullName));
        // Its sidebar row is banded instead, until hovered like any banded row.
        // A tab that has room keeps the tag, unbanded, and hovering it leaves the
        // tag alone (that one clears on open).
        CHECK_FALSE(host.whatsNewTabHighlighted("General"));
        REQUIRE(host.hoverSettingsTab("General"));
        CHECK(host.whatsNewTabTagged("General"));
        REQUIRE(host.hoverSettingsTab(fullName));
        CHECK_FALSE(host.whatsNewTabHighlighted(fullName));
    }

    SUBCASE("hovering a marked row clears that row and no other") {
        REQUIRE(host.openSettingsTab("General"));
        const int before = host.whatsNewLiveCount();
        REQUIRE(before >= 1);

        host.hoverSettingsRow("general.live_updates");
        CHECK(host.whatsNewLiveCount() == before - 1);

        // Hovering it again is not a second dismissal.
        host.hoverSettingsRow("general.live_updates");
        CHECK(host.whatsNewLiveCount() == before - 1);

        // An unmarked row on the same tab dismisses nothing.
        host.hoverSettingsRow("general.freeze");
        CHECK(host.whatsNewLiveCount() == before - 1);
    }

    SUBCASE("a dismissal survives a save and reload") {
        // THROUGH THE PATH A PLAYER ACTUALLY TAKES: mark-dirty then flushIfDirty,
        // which is what RunStop/RunDeinit call when they leave the track. Written
        // against host.save() this case passed while the feature was broken in the
        // field -- save() writes unconditionally, so it proved the SERIALIZER works
        // and said nothing about whether a dismissal ever asks to be written.
        // Hovering a row touches nothing else in the panel, so if it does not mark
        // the settings dirty the flush is a no-op and every marker returns on the
        // next launch, forever. That is exactly what shipped, and only this shape of
        // the case can see it.
        REQUIRE_MESSAGE(host.hasMarkDirty(), "MXBMRP3_Test_FlushIfDirty/IsDirty absent");
        host.setAutoSave(true);
        REQUIRE(host.openSettingsTab("General"));

        // SAVE FIRST, to clear the flag. Opening a tab persists [Profiles] activeTab
        // and marks dirty by itself, so a dirty check straight after the click passes
        // whatever the dismissal did -- it did, against a build with the mark removed.
        // From a clean flag the hover is the only thing that can set it again.
        host.save();
        REQUIRE_FALSE(host.isDirty());

        host.hoverSettingsRow("general.live_updates");
        const int afterDismiss = host.whatsNewLiveCount();
        REQUIRE(afterDismiss == total - 1);
        CHECK_MESSAGE(host.isDirty(),
                      "dismissing a row left the settings clean -- nothing will ever "
                      "write whatsNewSeen, so the marker comes back next launch");

        host.flushIfDirty();
        // Wipe the in-memory set, then load: if the dismissal never reached the
        // file this reads back as a fresh player and the count returns to `total`.
        host.whatsNewReset();
        REQUIRE(host.whatsNewLiveCount() == total);
        host.loadSettings(saveWin);
        CHECK(host.whatsNewLiveCount() == afterDismiss);
        CHECK_FALSE(host.whatsNewTabTagged("General"));   // the tab dismissal too
    }

    SUBCASE("starting up does not silently dismiss a tab") {
        // SettingsHud's constructor ends with hide() so the panel starts hidden, and
        // hide() dismisses whatever tab is open -- which at construction is
        // TAB_GENERAL, before any settings file has loaded. Unguarded, every launch
        // pre-dismissed General: an INI carrying whatsNewSeen overwrote it on load
        // and hid the fault, while an INI WITHOUT that key (fresh install, or any
        // file from before this feature) kept it and saved it, spending the General
        // tab's next marker on a player who was never shown one.
        //
        // Driven through the MECHANISM rather than through the startup instant: the
        // constructor runs once, before any test line, and by the second subcase the
        // process-global set is legitimately non-empty -- a case that read it at
        // startup would pass vacuously on the first run and fail spuriously after.
        // What the guard actually says is "hide() dismisses only a panel that WAS
        // open", so that is what is asserted, and hiding an already-hidden panel is
        // exactly what the constructor does.
        //
        // Read through the dismissed SET rather than a live count: a stray General
        // key would also hide a marker on General in a release that has one, but
        // the set names it whatever the table holds.
        host.whatsNewReset();
        host.showSettings(false);           // hide an ALREADY-hidden panel
        const std::string afterNoOpHide = host.whatsNewSerialize();
        CHECK_MESSAGE(afterNoOpHide.empty(),
                      "hiding an already-hidden panel dismissed '" << afterNoOpHide
                      << "' -- the constructor's own hide() does this before the "
                      "settings file has loaded, spending that tab's next marker");

        // ...and a REAL close still dismisses, so the check above is not passing
        // because the whole path is dead.
        host.showSettings(true);
        host.showSettings(false);
        CHECK_FALSE(host.whatsNewSerialize().empty());
    }

    SUBCASE("Reset Everything does NOT bring the markers back") {
        // A dismissal is a record of what this player has already been SHOWN, not a
        // setting they chose, so a factory reset leaves it alone -- the same treatment
        // developer mode gets, and for the same reason. Restoring it would re-decorate
        // the menu with tags for features they went and looked at, which reads as the
        // plugin having forgotten rather than as a reset.
        //
        // It takes explicit code to get this right: the snapshot reset replays is
        // captured BEFORE the settings file loads, so its whatsNewSeen is empty and
        // replaying it would clear the set. replayGlobalDefaults saves and restores it
        // around the replay. Without that line this case goes red.
        //
        // resetEverything(), not resetAll(): the menu's button is TWO calls -- the
        // global snapshot replay and the per-profile reset -- and only the first goes
        // anywhere near this. Written against resetAll() alone, a test here would pass
        // while checking half a button.
        REQUIRE_MESSAGE(host.hasResetGlobals(), "MXBMRP3_Test_ResetGlobals not exported");
        REQUIRE(host.openSettingsTab("General"));
        host.hoverSettingsRow("general.live_updates");
        REQUIRE(host.whatsNewLiveCount() == total - 1);
        REQUIRE_FALSE(host.whatsNewTabTagged("General"));

        host.resetEverything();
        CHECK(host.whatsNewLiveCount() == total - 1);
        CHECK_FALSE(host.whatsNewTabTagged("General"));
    }

    host.shutdown();
}

// Every status tag is MEASURED against the tab's name as translated, so a pack
// whose name or tag runs long bands the row (news) or drops the tag (a caveat)
// instead of drawing the two as one word. A Session row has one cell fewer
// than a Global row: the scrollbar's (buildSessionList).
TEST_CASE("what's-new: a sidebar tag only where the translated name leaves room") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\whats_new_fit\\";
    const std::string dir = save + "mxbmrp3\\languages\\xx\\";
    CreateDirectoryA(save.c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3").c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3\\languages").c_str(), nullptr);
    CreateDirectoryA(dir.c_str(), nullptr);
    // A pack at the edges of the sum: 12 letters + "New" fit a Global row's 16
    // cells and a Session row's 15; 13 + "New" do not on a Session row, nor
    // "Updates" with a 13-letter "Update" tag.
    ini::writeFile(dir + "language.ini", "[pack]\nname = Long (test)\n");
    ini::writeFile(dir + "strings.po",
              "msgid \"Appearance\"\nmsgstr \"Appearance12\"\n\n"
              "msgid \"Telemetry\"\nmsgstr \"Telemetry2345\"\n\n"
              "msgid \"Map\"\nmsgstr \"Mapmapmapmap\"\n\n"
              "msgid \"Update\"\nmsgstr \"Updatepending\"\n");
    struct SyncedLanguage {   // Startup syncs the pack into the data folder
        ~SyncedLanguage() {
            std::error_code ec;
            std::filesystem::remove_all("plugins/mxbmrp3_data/languages/xx", ec);
        }
    } synced;
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(save.c_str());
    REQUIRE_MESSAGE(host.sidebarTagFits("General", "New") >= 0, "MXBMRP3_Test_SidebarTagFits not exported");

    // English: every name takes its tag -- the sidebar's width is sized for it
    // (settingsSidebarWidth), so no shipped row falls back.
    for (const char* tab : { "Appearance", "Achievements", "Stream Chat", "Performance",
                             "Delta Trace", "Telemetry", "Charts" }) {
        CHECK_MESSAGE(host.sidebarTagFits(tab, "New") == 1, tab);
    }
    CHECK(host.sidebarTagFits("Updates", "Update") == 1);
    CHECK(host.sidebarTagFits("Spotter", "Beta") == 1);

    REQUIRE(host.setLanguage("xx"));
    REQUIRE(host.translate("", "Telemetry") == "Telemetry2345");   // the pack really loaded
    CHECK(host.sidebarTagFits("Appearance", "New") == 1);   // 12 on a Global row
    CHECK(host.sidebarTagFits("Map", "New") == 1);          // 12 on a Session row
    CHECK(host.sidebarTagFits("Telemetry", "New") == 0);    // 13 on a Session row
    CHECK(host.sidebarTagFits("Updates", "Update") == 0);   // a long tag counts too
    CHECK_FALSE(host.whatsNewTabTagged("Telemetry"));        // its news bands the row instead
    REQUIRE(host.setLanguage(""));
    CHECK(host.sidebarTagFits("Telemetry", "New") == 1);
}

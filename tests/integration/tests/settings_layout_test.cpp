// ============================================================================
// tests/integration/tests/settings_layout_test.cpp
// Characterization guard for the settings panel's emitted CLICK REGIONS.
//
// WHY THIS EXISTS. The settings menu is the one large render surface with no
// automated coverage: its output is quads and strings, and its click regions
// never reach /api/state. That made every layout edit a "looks right in-game"
// change — and region ORDER and TYPE are behaviour, because a click is resolved
// by hit-testing them in emission order. A converted control that emits its two
// arrow regions in the wrong order, or drops the row's tooltip region, is a
// silently broken control that still renders perfectly.
//
// It was written to pin the General tab across the conversion of its
// hand-rolled `< value >` blocks (PB Scope / Controller / Steam / Analytics) onto
// the shared SettingsLayoutContext::addCycleControl helper — captured against the
// PRE-conversion build, so it pins the original behaviour rather than describing
// the new code. That is the same technique blueflag_test.cpp used across the
// blue-flag refactor.
//
// WHAT IT ASSERTS. Two layers, deliberately. The first pins STRUCTURE (each
// control's tooltip row exists exactly once) and survives unrelated additions to
// the tab. The second is an exact GOLDEN of the whole emitted sequence, captured
// from the pre-conversion build: that is what actually proved the conversion
// changed nothing, and it catches a reordered or dropped region that the
// structural checks would miss. The golden legitimately changes whenever a
// control is added to this tab — re-bless it by reading the diff, not reflexively.
//
// WHAT IT DOES NOT ASSERT — read this before trusting a green run. The
// signature is region TYPE + tooltip id + string count, in emission order. It
// is not GEOMETRY: a region's x/y/width/height are absent, so a control whose
// click box moved or resized still matches a passing golden. That is a real gap
// for this conversion in particular, which changed how the value column's
// x-advance is computed (`cw * VALUE_WIDTH` -> `calculateMonospaceTextWidth`);
// those are arithmetically equivalent, verified by hand, but the test is not
// what verified it. Extending the signature to carry coordinates would close
// the gap at the cost of a golden that churns on every spacing tweak — hence
// the split, stated rather than assumed.
//
// Build-gated controls: Discord and Analytics are compiled out of
// MXBMRP3_TEST_BUILD (see game_config.h), and Steam's runtime is absent under
// Wine so its row renders DISABLED (label + box muted, no click regions) —
// which is itself the interesting case, since `enabled=false` is the path that
// must emit the tooltip row but no control region.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::vector<std::string> splitRegions(const std::string& sig) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        const size_t sep = sig.find(';', start);
        if (sep == std::string::npos) break;
        out.push_back(sig.substr(start, sep - start));
        start = sep + 1;
    }
    return out;
}

int countTooltipRows(const std::vector<std::string>& regions, const char* tooltipId) {
    const std::string want = std::string(":") + tooltipId;
    return static_cast<int>(std::count_if(regions.begin(), regions.end(),
        [&](const std::string& r) {
            return r.size() > want.size() && r.compare(r.size() - want.size(), want.size(), want) == 0;
        }));
}

// ClickRegion::Type's cardinality at the time the golden below was captured.
// Bumped deliberately, together with a re-captured golden.
//
// 182 -> 186: panel themes added THEME_PREV/THEME_NEXT (the Appearance tab's
// global theme cycle) and HUD_THEME_DOWN/UP (the per-HUD override). Re-blessed
// only after checking the diff was a PURE ordinal shift -- all 66 changed
// segments moved by exactly +4, every label identical, no pair added, removed
// or reordered. That check is the whole point of this guard; a golden that
// differs any other way is a real change to the panel's click surface.
//
// 190 -> 192: the Spotter tab added SPOTTER_ENABLED_TOGGLE and
// SPOTTER_SUBTITLES_TOGGLE. Golden diff checked the same way: one new
// "91:spotter" tab row after director, the trailing themed-control ordinals
// shifted by exactly +2, and strings dropped by one (the sidebar's "Global"
// header label was removed to pay for the new tab row — see the
// TAB_SECTION_GLOBAL branch in settings_hud_render.cpp).
//
// 192 -> 194: spotter cue packs added SPOTTER_PACK_PREV/NEXT (the Voice pack
// cycle). Same pure +2 trailing-ordinal shift, no row changes on this tab.
// strings 120 -> 119: the web server's three-state helper note is gone. It said one
// of "enable to serve a live overlay" / the address / "port may be in use", and the
// row only existed in some of those -- so everything below it jumped as you toggled
// the server. The address survives as a clickable link, which is the only part of it
// worth a row.
//
// 197 -> 198, strings 122 -> 120: the Reset section became TWO BUTTONS (Profile /
// Everything, each arming on the first click and performing on the second) instead of
// two radio rows plus a shared Reset button -- four rows for two outcomes became one.
// The two RESET_*_CHECKBOX region types survive as the buttons themselves, so they
// keep their ordinals; what left the signature is the pair of tooltip rows the radios
// carried. OPEN_LINK_OVERLAY is APPENDED (the web server's address is a link now, not
// a sentence), so again only the count moved.
//
// strings 124 -> 122: the Reset row became ONE string ("Reset current profile")
// instead of three placed at fixed 6- and 9-character advances, which left a hole
// mid-sentence for any profile name shorter than its column ("Reset   Qualify
// profile"). No region ordinals moved; only the string count.
//
// 196 -> 197: the render-probe sweep's button (PROBE_SWEEP), APPENDED to the enum
// rather than filed with its relatives, so no ordinal below moved and the golden
// itself is unchanged -- only this count.
//
// 198 -> 200: GAUGES_PACK_UP/DOWN, filed with their relatives (next to the pad's
// and the board's pack cycles) rather than appended -- so unlike PROBE_SWEEP
// above, every ordinal at or past them shifted by two and the golden below moved
// with them. RE-BLESSED on exactly that basis and no other: 66 of the 91 entries
// gained 2, the other 25 (all below the insertion point) are byte-identical,
// every LABEL is unchanged, and `strings` did not move -- so the General tab's
// click surface is the same surface, renumbered. A diff with any other shape
// would have been a real change to this tab, which is what the guard is for.
//
// 200 -> 201: DIRECT_GL_TOGGLE (named OVERLAY_RENDERER_TOGGLE when it landed,
// before the renderer it toggles was renamed), APPENDED like PROBE_SWEEP, so no
// ordinal moved -- only this count.
//
// The golden itself then gained ONE row when that control landed on the GENERAL
// tab (it started on Appearance) as a TOGGLE rather than a two-value cycler:
// `143:general.direct_gl;200:-;200:-` after screen_clamp, and strings
// 123 -> 128. RE-BLESSED on exactly that basis: the inserted triple is
// byte-identical in SHAPE to the screen_clamp and grid_snap rows beside it
// (tooltip row + the control's two regions), every other entry is unchanged and
// nothing was reordered -- what a control added to the end of an existing
// section should look like, and what made the diff readable instead of a wall
// of shifted ordinals.
//
// 210 -> 206: Standings' "Rows to show" / "Top positions" became data-driven
// addSteppedControl rows (as on the Charts tab), so their dedicated pairs
// ROW_COUNT_UP/DOWN and STANDINGS_TOP_COUNT_UP/DOWN left the enum. Every one of
// the 72 golden entries at or past them shifted by exactly -4, every label is
// unchanged and `strings` did not move -- a pure renumbering, re-blessed on
// that basis.
//
// 206 -> 204: the Hotkeys tab's HOTKEY_KEYBOARD_CLEAR / HOTKEY_CONTROLLER_CLEAR
// left the enum (two bindings share a row now, and a right-click on a field
// clears it). Every ordinal past them dropped by exactly 2, every label is
// unchanged and `strings` did not move -- a pure renumbering, re-blessed on
// that basis.
//
// The golden then LOST the Help & Community footer (its two link regions,
// `193:-;194:-` after reset_all, and five strings: heading, two labels, two
// URLs) when the docs and discussion links moved to the About page. Nothing
// else moved -- re-blessed on that basis.
//
// SLIDER, DROPDOWN and DROPDOWN_OPTION were then appended before COUNT (the
// settings slider and dropdown). Appended, so no ordinal moved; the General
// tab draws neither, so only the count changed.
//
// The Helmet tab's 22 arrow-pair types then left the enum (its rows are shared
// slider and dropdown descriptors now). Every ordinal past them dropped by
// exactly 22, every label and `strings` are unchanged -- a pure renumbering.
//
// DIRECTOR_HUD_VISIBLE then left the enum with the director's camera button
// (the Toggles strip carries it now): one fewer type.
//
// OPEN_LINK_RELEASES (the Updates tab's release-notes link) was appended:
// one more type, no ordinal moved.
//
// NOW_PLAYING_TOGGLE (the Now playing row) was appended: one more type, no
// ordinal moved.
//
// LIVE_GAPS_TOGGLE then left the enum (Standings' Live gaps switch became the
// Live updates dropdown, a shared cycle descriptor): one fewer type, and every
// ordinal past it dropped by one -- a pure renumbering.
//
// The Find box appended FIND_FIELD, FIND_RESULT, FIND_PAGE_PREV and
// FIND_PAGE_NEXT: four more types, no ordinal moved.
//
// The Widgets tab's pager appended WIDGETS_PAGE_PREV and WIDGETS_PAGE_NEXT:
// two more types, no ordinal moved.
//
// The lists then scrolled instead of paging: all ten pager types left the
// enum and SCROLL_BAR was added -- nine fewer, and the ordinals past the
// riders' pager dropped.
//
// OPEN_LINK_RELEASES then left the enum: the Updates tab's release notes
// scroll whole, with no link to the rest. One fewer type.
//
// DECKS_TOGGLE (the Decks master switch) was filed beside WIDGETS_TOGGLE:
// one more type, and every ordinal from 52 up gained one.
//
// Then the two became one MASTER_TOGGLE (HudManager::MasterGroup, the tab in
// the region): one type fewer, every ordinal from 53 down one.
//
// OPEN_BRAPPED (the title band's Brapped button) was appended last: one more
// type, no ordinal moved.
//
// SPEED_UNIT_TOGGLE, FUEL_UNIT_TOGGLE and TEMP_UNIT_TOGGLE then left the enum
// (the unit rows are shared dropdown descriptors, with System): three fewer
// types, and every ordinal from 34 up dropped by three -- a pure renumbering.
//
// Every bespoke on/off type (the *_TOGGLE family, CHECKBOX, HUD_TOGGLE,
// TITLE_TOGGLE, MASTER_TOGGLE...) then left the enum: an on/off is a two-state
// CycleControl on CYCLE_UP now. 71 fewer types, every ordinal renumbered. The
// dead RESET_BUTTON (kept only so no ordinal moved) went with them: 72 fewer.
//
// The arrows went (a choice is a dropdown, a number a slider): STEPPED_UP/DOWN,
// CYCLE_DOWN, PROFILE_CYCLE_UP/DOWN and WEB_SERVER_PORT_DOWN/UP left, the port
// became one WEB_SERVER_PORT_EDIT and CYCLE_UP became TOGGLE: 40 -> 34.
// The Share tab (name, Copy, Paste, Import, Cancel) and a part's
// Preset Remove were appended: 34 -> 40.
constexpr int kClickRegionTypeCount = 40;

// settings Share tab (below): its regions from the Name field on, and the tab's
// string count (66 with 1.39.0's What's New tags).
const char* const kShareGolden =
    "34:share.name;14:share.name;14:share.part;0:share.part;14:share.part;0:share.part;14:share.part;"
    "0:share.part;14:share.part;0:share.part;14:share.part;0:share.part;35:share.copy;36:share.paste;"
    "8:-;13:-;30:find.field;33:brapped.open;typecount=40;strings=67";

}  // namespace

TEST_CASE("settings General tab: click regions survive the layout-helper conversion") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    // In Brapped's season, so the title band's Brapped button (hidden Feb-Nov)
    // is in the sequence (the test build otherwise fixes the clock in June).
    host.setLocalTime(2026, 12, 5, 12);
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout\\");
    host.setPlatformCap(PluginHost::PlatformCap::OpenGl, 1);   // as the golden case below
    // MARKERS RESET FIRST. The sidebar draws a "New" tag per tagged tab, so the
    // string count below depends on how many are undismissed -- and dismissals
    // persist to the INI, which survives between runs of this test. Without this
    // the golden would pass on a clean machine and fail on one that had run the
    // suite before, which is the worst kind of golden. See hud/settings/whats_new.h.
    if (host.hasWhatsNew()) host.whatsNewReset();

    host.showSettings(true);
    host.setActiveTab("General");
    host.draw();

    const std::string sig = host.regionSignature();
    REQUIRE_MESSAGE(!sig.empty(), "region signature hook missing or tab rendered nothing");
    MESSAGE("General tab signature: " << sig);

    const auto regions = splitRegions(sig);
    REQUIRE(regions.size() > 5);

    // Every converted control keeps exactly ONE row-wide tooltip region. A
    // conversion that forgets to pass tooltipId silently loses the row's hover
    // help; one that passes it twice double-registers the hover target. A
    // dropdown's box carries the id too, so count the ROW region alone (the
    // first region with the id is the row's, emitted before its field).
    CHECK(countTooltipRows(regions, "general.pb_scope") == 2);   // the row and its box
    const auto pbRow = std::find_if(regions.begin(), regions.end(),
        [](const std::string& r) { return r.find(":general.pb_scope") != std::string::npos; });
    REQUIRE(pbRow != regions.end());
    const std::string rowType = pbRow->substr(0, pbRow->find(':'));
    CHECK(std::count(regions.begin(), regions.end(), rowType + ":general.pb_scope") == 1);
    CHECK(std::count(regions.begin(), regions.end(), rowType + ":general.controller") == 1);
    // The Profile/Everything reset pair: their tooltips existed but the pair
    // helper took no id, so neither was ever shown.
    CHECK(sig.find("general.reset_profile") != std::string::npos);
    CHECK(sig.find("general.reset_all") != std::string::npos);

    // The tab's own tooltip and at least one control row must be present, i.e.
    // the tab actually rendered its content and not just a frame.
    CHECK(sig.find("general.pb_scope") != std::string::npos);

    // The panel emits strings as well as regions; a tab that rendered no strings
    // means the content area was skipped entirely.
    CHECK(sig.find("strings=") != std::string::npos);
    CHECK(sig.find("strings=0") == std::string::npos);
    // Explicit teardown through the orchestrated Shutdown export. ~PluginHost
    // now does this too (it used to be a bare FreeLibrary, which is what made
    // the unload-without-Shutdown() path reachable from a test), so this is
    // belt-and-braces — shutdown() is idempotent. Kept because it tears down
    // while the test's own scope is still intact rather than during
    // destruction, which keeps a teardown failure attributable to this case.
    host.shutdown();
}

TEST_CASE("settings General tab: the emitted region sequence is unchanged") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    // In Brapped's season, so the title band's Brapped button (hidden Feb-Nov)
    // is in the sequence (the test build otherwise fixes the clock in June).
    host.setLocalTime(2026, 12, 5, 12);
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout2\\");
    // The game draws with GL, so Direct GL is a live row; this harness has not
    // loaded opengl32, which would grey it (platform_caps_test).
    host.setPlatformCap(PluginHost::PlatformCap::OpenGl, 1);

    host.showSettings(true);
    host.setActiveTab("General");
    host.draw();

    const std::string sig = host.regionSignature();
    REQUIRE(!sig.empty());

    // Ordinal-shift guard, asserted BEFORE the golden. The golden encodes region
    // types as raw ClickRegion::Type ordinals, and that enum is unnumbered and
    // grouped by topic — so a control inserted next to its relatives shifts every
    // later value and rewrites the whole golden, for a change that never touched
    // this tab. Checking the cardinality first turns that into ONE readable line.
    // If this fails and the golden does too, the golden is almost certainly fine:
    // re-capture it, don't go looking for a layout bug.
    // REQUIRE, not CHECK: on a CHECK the case continues into the golden compare
    // and prints the wall of shifted ordinals anyway — the exact outcome this
    // guard exists to replace with one readable line.
    REQUIRE_MESSAGE(sig.find("typecount=" + std::to_string(kClickRegionTypeCount)) != std::string::npos,
                    "ClickRegion::Type gained or lost a value, so every region ordinal below shifted; "
                    "re-capture the golden and update kClickRegionTypeCount");

    // GOLDEN. Equality here is what proves a refactor emitted the same regions, of
    // the same types, in the same order.
    //
    // Re-blessing this is a DELIBERATE act: it means the panel's click surface
    // changed. Print the new value (the MESSAGE below) and read the diff before
    // pasting it in — a changed count or a reordered pair is exactly the bug this
    // exists to catch, not noise to silence.
    //
    // RE-BLESSED once, and this is the diff that justified it: types 11
    // (COPY_BUTTON) and 7 (RESET_BUTTON) LEFT the General tab's region list. Both
    // are disabled in this test's state -- no copy target is selected and neither
    // reset checkbox is ticked -- and addActionButton registers no region for a
    // disabled button. That was the stricter of the two policies the five button
    // sites used before they were unified (Check Now suppressed the region; Copy
    // and Reset pushed one anyway and re-checked the condition in their handlers).
    // Both buttons still RENDER greyed, which is why `strings` was unchanged then:
    // only their clickability went, which is what disabled means.
    //
    // RE-BLESSED again, 119 -> 120 strings, and the diff is one string with no
    // region: the "Beta" status tag drawn after the Spotter row's label. It shows on
    // EVERY tab because the sidebar is drawn on every tab, which is why the General
    // tab's signature moved for a change to the Spotter row. No region, because the
    // tag is not clickable -- the row it sits on already is.
    //
    // AND AGAIN, 120 -> 125: the five "New" tags, same shape as the Beta one -- one
    // string each, no region, drawn on every tab because the sidebar is. The count
    // is the number of TAGGED TABS (Appearance, Pitboard, Widgets, Timing, Hotkeys),
    // so it moves when the marker table is curated for a release; the whatsNewReset()
    // above is what keeps it from ALSO moving with whatever this machine dismissed on
    // a previous run.
    // RENAMED, 2026-09-01: the "Overlay Renderer" row now drives the in-context GL
    // backend and is called "Direct GL Rendering", so its tooltip id moved from
    // general.overlay_renderer to general.direct_gl. The diff is EXACTLY that one
    // token: typecount stays 201, strings stays 128, and the row still emits label
    // + two regions. Which is the interesting part - the control ALSO changed from
    // a toggle to a status cycler (it has to show Off/On/Failed, because the
    // backend can stand down on its own and a boolean cannot say so), and that
    // conversion turned out to be structurally free. A golden that moved by one
    // string is the evidence for that claim.
    // MOVED, 2026-08-25: the Ko-fi link left this tab for the About page, taking
    // region 195 (OPEN_LINK_KOFI) and its two strings with it -- 125 -> 123. That the
    // diff was exactly one region and exactly two strings is what says the move
    // touched nothing else on the tab.
    // ADDED, 2026-09-03: an Achievements row joined the global group after Spotter,
    // with a master-toggle checkbox in front of it ("189:-;93:achievements" --
    // ACHIEVEMENTS_TOASTS_TOGGLE, then the tab region). Three new ClickRegion
    // types (the toggle and the list's two pager arrows) took the typecount
    // 201 -> 204 and shifted every ordinal after them by three. The Stats tab
    // stayed where it was in the profile group ("14:-;93:stats" after FMX): it
    // was folded into Achievements for a day and put back, so 128 -> 130 strings
    // is the Achievements row's label and its checkbox (no badge, see the registry
    // row) on top of the unchanged profile group. 130 -> 124 at 1.30: the six
    // 1.29 "New" tags retired with their release, and 1.30's one marker sits on
    // the tab that draws no tag. 204 -> 205 with ACHIEVEMENTS_PRESTIGE, which
    // shifted the three types after it (the two GL-confirm regions and the two
    // easter-egg ones) by one -- a change that never touched this tab, which is
    // exactly the shape the typecount guard above exists to name in one line.
    // 205 -> 206 with OPEN_LINK_GITHUB, APPENDED for the About page's thanks
    // links: no ordinal before it moved, so only the count changes here.
    // 206 -> 207 with TWITCH_CHANNEL_EDIT, APPENDED (no ordinal moved), and a
    // Twitch row joined the global group after Director: "14:-;93:twitch" -- a
    // plain HUD_TOGGLE checkbox (its backing HUD is the chat), then the tab
    // region. strings 124 -> 126 is that row's label and checkbox icon.
    // 207 -> 208 with TWITCH_ENABLED_TOGGLE, APPENDED: only the count moves.
    // 208 -> 210 with YOUTUBE_CHANNEL_EDIT/YOUTUBE_ENABLED_TOGGLE, APPENDED: only the count moves.
    // The chat tab's region token follows its tooltip id: "93:twitch" became
    // "93:stream_chat" when the tab became Stream Chat for YouTube (only the
    // name moved).
    // strings 126 -> 127: the Twitch tab's "New" tag (its 1.30 What's New
    // marker), drawn on the sidebar row until the tab is opened.
    // strings 127 -> 129 at 1.31: the tab became "Stream Chat", whose name fills
    // the sidebar and so draws no tag (-1), and the Standings, Lap Log and Gap
    // Bar rows gained one each for their new rows' markers (+3).
    // strings 129 -> 130: the Pitboard row's tag, for its new Freeze row.
    // The reset pair's two regions (12, 13) now carry their tooltip ids:
    // "12:-;13:-" became "12:general.reset_profile;13:general.reset_all".
    // strings 130 -> 132 and "55:delta_trace;14:-" after the Gap Bar: the Delta
    // Trace tab's sidebar row (its name, and the "[ ]" its checkbox draws with no
    // icons staged).
    // REORDERED with the More groups: each section lists its tabs most-used first
    // and closes with a "More" header -- one "55:-" region, a TAB region carrying no
    // tooltip id, so hovering it can't dismiss its first tab's news -- over the rest.
    // Only the active tab's group draws its rows, so with General open both Mores
    // are closed: Hotkeys, Riders, Director, Spotter and Stream Chat leave the
    // global group, and ten HUD rows leave the profile group. strings 132 -> 108
    // is those rows' labels and icons, less the headers' names, carets and tags.
    // Stream Chat moved above Global's More ("55:stream_chat" after Updates):
    // it carries what's-new markers, and the More header shows its on-count in
    // place of a "New" tag (whats_new_test pins that no marked tab sits in More).
    // strings 108 -> 111: Stream Chat's row, and each More's count drawn apart from its name.
    // strings 111 -> 109: the More carets have no text stand-in any more (no icons
    // are staged here, so each closed caret used to draw ">").
    // Each More row opens the More page now and carries its "more" tooltip id:
    // both "55:-" became "55:more". The rows draw the same strings as before.
    // Global's More group is gone and its four tabs are sidebar rows again, in
    // their old order: "55:hotkeys"/"55:riders" after Appearance, "55:director"
    // after Helmet, "55:spotter" after Stream Chat; each row's label and icon add
    // strings, Global's More row (name and count) removes two: strings 109 -> 114.
    // Preferences' five switches went side by side and the Controller row, whose
    // value is a device name, stays full width BELOW them: "72:general.controller;
    // 93:-;92:-" moved from after the PB scope arrows to after Direct GL's.
    // General's Reference (a dropdown: arrows 4/3, box 116) and Freeze (a
    // slider: arrows 2/1, track 115) follow PB scope: strings 111 -> 119.
    // At 1.32 the 1.31 tags (Standings, Lap Log, Gap Bar, Pitboard) gave way to
    // General, Appearance, Hotkeys, Map and Gap Bar's; Delta Trace and Stream
    // Chat band their rows instead (tabCanTag): strings 119 -> 120.
    // The Timing tab's Gap (1.32, #439) tags the Timing sidebar row: 120 -> 121.
    // ClickRegion::Type gained MAP_RANGE_ADAPTIVE_TOGGLE (appended): typecount 118 -> 119.
    // The RPM widget (1.32) tags the Widgets sidebar row: strings 121 -> 122.
    // The Dash tab's sidebar row after Widgets ("52:dash;10:-"): strings 122 -> 124.
    // At 1.33 the 1.32 tags (General, Appearance, Hotkeys, Map, Gap Bar, Timing,
    // Widgets) gave way to Appearance, Hotkeys, Helmet and Dash's; Delta Trace
    // still bands its row: strings 124 -> 121.
    // DIRECTOR_HUD_VISIBLE left the enum (the Toggles strip took the camera button):
    // typecount 119 -> 118, and every later ordinal one lower -- a pure renumbering.
    // The Toggles widget (1.33) tags the Widgets sidebar row: strings 121 -> 122.
    // OPEN_LINK_RELEASES (appended): typecount 118 -> 119.
    // Now playing: one disabled row after Steam (no WinRT in this build, so like
    // Steam it renders without click regions); one appended type, typecount
    // 119 -> 120, strings 122 -> 126.
    // At 1.34 the 1.33 tags (Appearance, Hotkeys, Helmet, Dash, Widgets) gave
    // way to General, Widgets, Dash and Notices: strings 126 -> 125.
    // At 1.35 they gave way to Standings and Updates: strings 125 -> 123.
    // 1.35 shipped as 1.34.1, which also marks General (Gap reference, Now
    // playing) and Widgets: strings 123 -> 125.
    // Records took Delta Trace's sidebar row after the Gap Bar and Delta Trace
    // moved into More: "52:delta_trace" became "52:records", strings unchanged.
    // LIVE_GAPS_TOGGLE left ClickRegion::Type: 115/114/108 became 114/113/107,
    // typecount 120 -> 119, nothing else moved.
    // The Find box in the title band: one appended "119:find.field" region,
    // typecount 119 -> 123, strings 125 -> 127 (the field and its text).
    // 1.34.2 marks the Timing tab's Target row, which tags its sidebar row:
    // strings 127 -> 128.
    // 1.35 prunes the 1.34 markers, and with them four sidebar "New" tags:
    // strings 128 -> 124.
    // 1.35.1 marks the Slide and Wheelie rows, which tags the Widgets sidebar
    // row: strings 124 -> 125.
    // The settings lists scroll instead of paging: the ten pager types left
    // ClickRegion::Type and SCROLL_BAR joined it. 71/72/77/78/93/107/113/114/119
    // became 67/68/73/74/89/101/107/108/113, typecount 125 -> 116; every label
    // and `strings` unchanged -- a pure renumbering.
    // OPEN_LINK_RELEASES left the enum (the Updates tab's notes scroll whole, no
    // link): typecount 116 -> 115, every later ordinal one lower.
    // The Decks tab joins the profile section after Widgets: a sidebar row
    // with its section icon and its label plus a "New" tag: strings 125 -> 127.
    // The Decks master switch: DECKS_TOGGLE filed beside WIDGETS_TOGGLE, so
    // every ordinal from 52 up gained one (typecount 115 -> 116), and the Decks
    // row gained its checkbox ("52:-" before "53:decks"): strings 127 -> 128.
    // Live updates moved here from the Standings tab, after Freeze: one more
    // dropdown row (label, arrows, list), strings 128 -> 132.
    // WIDGETS_TOGGLE and DECKS_TOGGLE became one MASTER_TOGGLE (51): "51:-"
    // on both rows, typecount 116 -> 115, every ordinal from 53 down one;
    // strings unchanged.
    // OPEN_BRAPPED appended last: typecount 115 -> 116, no ordinal moved. The
    // Brapped button then joined the title band after the Find field, on every
    // tab: one region (115:brapped.open), strings 132 -> 133.
    // RUMBLE_HUD_TOGGLE left ClickRegion::Type (nothing emitted or handled it):
    // typecount 113 -> 112, every ordinal from 58 up one lower; every label and
    // `strings` unchanged -- a pure renumbering.
    // ONE ON/OFF PATH: every on/off (the sidebar boxes, Auto-save and its
    // neighbours, the status cyclers) steps a CycleControl descriptor through
    // CYCLE_UP, so 71 bespoke toggle types left the enum, and the dead
    // RESET_BUTTON with them: typecount 112 -> 40 and every ordinal renumbered. A box row now emits its row tooltip and ONE
    // CYCLE_UP region carrying the row's id ("20:general.auto_save;2:general.
    // auto_save") where it had two unnamed toggle regions; strings 131 -> 105
    // because a box draws no "< On >" text and an empty box no stand-in glyph.
    // Preferences opens with its boxes (beginToggles): Auto-save, Grid snap and
    // Screen clamp moved ahead of PB scope, the same six regions, nothing else.
    // A HUD's sidebar box now names "common.visible" (its hover shows the
    // Visible row's description): those 2:- became 2:common.visible, nothing else.
    // Integrations opens with its plain on/offs as boxes: Now playing moved
    // ahead of Steam (greyed here: no WinRT in the test build, so no region),
    // and its "< N/A >" text went with the stepper: strings 105 -> 102.
    // NO ARROWS: a choice is a dropdown (TOOLTIP_ROW + DROPDOWN carrying the row's
    // id), a number a slider, the status switches (Direct GL, Web server) tick
    // boxes, the web port a typed field (WEB_SERVER_PORT_EDIT) and the sidebar's
    // profile picker a dropdown ("28:-" after Updates). STEPPED_*, CYCLE_DOWN,
    // PROFILE_CYCLE_* and the port's pair left the enum, CYCLE_UP became TOGGLE:
    // typecount 40 -> 34, every ordinal renumbered; strings 102 -> 80 without the
    // "<" and ">" glyphs.
    // ONE SCROLLING SESSION LIST: the More row ("7:more") is gone and its tabs
    // are rows of the list after Pitboard, as far as the view reaches here
    // (Radar, Ideal Lap, Session, Performance, each with its box); the list's
    // scrollbar adds its three SCROLL_BAR regions ("32:-" x3) after the last
    // row drawn. strings 80 -> 82: the four rows' labels, less More's name and
    // count.
    // LIVE UPDATES IS A BOX: it joins Preferences' boxes after Screen clamp
    // ("14:general.live_updates;0:general.live_updates", its dropdown gone), and
    // the choices below run Gap reference, Freeze, PB scope, Direct GL. The web
    // port and the overlay link share a row, the link unlabelled: strings
    // 82 -> 80 (the list's value and "Live overlay").
    // 1.38.1's Session rows are marked new, so the Session row in the list
    // carries a "New" tag: strings 80 -> 81.
    // 1.39's Share sat between Session profiles and Reset for a while, then got
    // a tab of its own ("7:share" after Riders): General is back to its rows, and
    // the Global list's extra row costs the Session list one (it now ends at
    // Session): strings 81; 1.38.2's "New" tag on Share makes it 82.
    // LOCK LAYOUT is Preferences' fifth box, after Screen clamp
    // ("14:general.lock_layout;0:general.lock_layout"): strings 82 -> 83. 1.39.0's
    // What's New table (Lock layout marked, Map/General "New" tabs) makes it 85.
    static const char* kGolden =
        "7:general;7:appearance;7:hotkeys;7:riders;7:share;0:-;7:rumble;0:-;7:helmet;0:-;7:director;0:common."
        "visible;7:stream_chat;0:-;7:spotter;0:-;7:achievements;0:-;7:updates;28:-;0:-;7:widgets;0:-;7:decks;"
        "0:common.visible;7:dash;0:common.visible;7:map;0:common.visible;7:notices;0:common.visible;7:standin"
        "gs;0:common.visible;7:friends;0:common.visible;7:timing;0:common.visible;7:lap_log;0:common.visible;"
        "7:gap_bar;0:common.visible;7:records;0:common.visible;7:pitboard;0:common.visible;7:radar;0:common.v"
        "isible;7:ideal_lap;0:common.visible;7:session;32:-;32:-;32:-;14:general.auto_save;0:general.auto_sav"
        "e;14:general.grid_snap;0:general.grid_snap;14:general.screen_clamp;0:general.screen_clamp;14:general"
        ".lock_layout;0:general.lock_layout;14:general"
        ".live_updates;0:general.live_updates;14:general.reference;28:general.reference;14:general.freeze;27:"
        "general.freeze;14:general.pb_scope;28:general.pb_scope;14:general.direct_gl;0:general.direct_gl;14:g"
        "eneral.controller;28:general.controller;14:general.now_playing;14:general.steam_friends;14:general.w"
        "eb_server;0:general.web_server;6:general.web_port;14:general.web_port;14:general.auto_switch;0:gener"
        "al.auto_switch;14:general.copy_profile;28:general.copy_profile;3:general.reset_profile;4:general.res"
        "et_all;8:-;1:-;13:-;30:find.field;33:brapped.open;typecount=40;strings=86";

    MESSAGE("General tab signature: " << sig);
    CHECK(sig == kGolden);
    // Explicit teardown through the orchestrated Shutdown export. ~PluginHost
    // now does this too (it used to be a bare FreeLibrary, which is what made
    // the unload-without-Shutdown() path reachable from a test), so this is
    // belt-and-braces — shutdown() is idempotent. Kept because it tears down
    // while the test's own scope is still intact rather than during
    // destruction, which keeps a teardown failure attributable to this case.
    host.shutdown();
}

// The Share tab, pinned whole: two sections, one per direction (Send yours:
// Name, the five part boxes, Copy; Take someone's: Paste), each ending in its one
// muted line. The General golden above cannot see this tab, so a dropped hint
// line or a button moved back beside the other passed every test before this.
TEST_CASE("settings Share tab: two sections, a hint line each") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.setLocalTime(2026, 12, 5, 12);
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_share\\");
    host.setPlatformCap(PluginHost::PlatformCap::OpenGl, 1);
    if (host.hasWhatsNew()) host.whatsNewReset();
    host.showSettings(true);
    host.setActiveTab("Share");
    host.draw();
    const std::string sig = host.regionSignature();
    const size_t tail = sig.find("34:share.name");
    REQUIRE_MESSAGE(tail != std::string::npos, sig);
    // From the Name field on: the sidebar before it is the General golden's.
    MESSAGE("Share tab signature: " << sig.substr(tail));
    CHECK(sig.substr(tail) == kShareGolden);
    host.shutdown();
}

// A row whose setting is moot is DISABLED, not drawn with an "Off" value: no
// field to click, and the same grey label and value every tab uses. The Helmet
// tab's Tint opacity and Tint color passed enabled=true with the "Off" styling
// while the visor was off, so they kept a white label and live controls that
// changed a setting with no effect - the one tab whose greyed-out rows looked
// different.
// The tint rows are the last two on the tab, so their fields (Tint opacity's
// slider and Tint color's dropdown box) are the only regions the visor mode can
// add or remove.
TEST_CASE("settings Helmet tab: the tint rows lose their fields while the visor is off") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\settings_layout_helmet\\";
    auto tokens = [](const std::string& sig) {
        return static_cast<int>(std::count(sig.begin(), sig.end(), ';'));
    };
    auto helmetSig = [&](int visorMode) {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(saveWin);
        {
            std::filesystem::create_directories(std::string(saveWin) + "mxbmrp3");
            std::ofstream ini(std::string(saveWin) + "mxbmrp3\\mxbmrp3_settings.ini", std::ios::trunc);
            REQUIRE(ini.is_open());
            ini << "[Settings]\nversion=6\n\n[HelmetOverlay]\nvisorMode=" << visorMode << "\n";
        }
        host.loadSettings(saveWin);
        host.showSettings(true);
        host.setActiveTab("Helmet");
        host.draw();
        std::string sig = host.regionSignature();
        host.shutdown();
        return sig;
    };

    const std::string off = helmetSig(0);
    const std::string goggles = helmetSig(1);
    REQUIRE(!off.empty());
    REQUIRE(!goggles.empty());
    // Two rows, one field each.
    CHECK_MESSAGE(tokens(goggles) - tokens(off) == 2,
                  "visor off should drop exactly the tint rows' two fields");
}

// THE SESSION CARD'S TABS ARE ONE SCROLLING LIST (buildSessionList): every
// per-element tab is a row of it, most-used first, and the rows the view cannot
// show are not drawn (so hold no region) until the list is scrolled to them.
// Opening a tab by any other route -- here setActiveTab, as Find and the menu's
// opening on news do -- scrolls its row into view. A tab region is
// "7:<tooltip id>", so what the sidebar lists reads straight off the signature.
TEST_CASE("settings sidebar: the Session tabs are one scrolling list") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_groups\\");
    host.showSettings(true);

    auto has = [](const std::string& sig, const char* token) {
        return sig.find(std::string(token) + ";") != std::string::npos;
    };
    constexpr int kSidebar = 7;   // ScrollView::SIDEBAR

    host.setActiveTab("Map");
    host.draw();
    const std::string top = host.regionSignature();
    REQUIRE(!top.empty());
    CHECK(has(top, "7:map"));             // the most-used tabs, at the top
    CHECK(has(top, "7:widgets"));
    CHECK(has(top, "7:general"));         // ...and every global tab
    CHECK(has(top, "7:spotter"));
    CHECK_FALSE(has(top, "7:more"));      // no More row, and no More page
    CHECK_FALSE(has(top, "7:session_charts"));   // the last: below the view
    REQUIRE(host.settingsScroll(kSidebar).maxRest > 0.0f);
    // The bar takes the Session rows' last cell: a Session tab's name area ends
    // a cell short of a Global one's, which start at the same x, so no name runs
    // under the bar.
    {
        float gx = 0, gy = 0, gw = 0, sx = 0, sy = 0, sw = 0;
        REQUIRE(host.settingsTabSpan("general", &gx, &gy, &gw));
        REQUIRE(host.settingsTabSpan("map", &sx, &sy, &sw));
        CHECK(sx == doctest::Approx(gx));
        CHECK(sw < gw - 0.5f * (gw / 16.0f));   // a Global row: 16 label cells
    }

    // Scrolled to the end, the last tab is a row and the first is not.
    host.stepScroll(kSidebar, 100);
    host.draw();
    const std::string end = host.regionSignature();
    CHECK(has(end, "7:session_charts"));
    CHECK_FALSE(has(end, "7:widgets"));
    CHECK(has(end, "7:general"));         // the Global card does not scroll

    // Back at the top, opening the list's last tab brings its row into view.
    host.stepScroll(kSidebar, -100);
    host.draw();
    REQUIRE_FALSE(has(host.regionSignature(), "7:session_charts"));
    host.setActiveTab("Charts");
    host.draw();
    host.draw();
    CHECK(has(host.regionSignature(), "7:session_charts"));
    // ...and the list then stays where it is put: scrolled away, it is not
    // pulled back while the tab stays open.
    host.stepScroll(kSidebar, -100);
    host.draw();
    host.draw();
    CHECK_FALSE(has(host.regionSignature(), "7:session_charts"));
    host.shutdown();
}

// THE MENU OPENS WITH THE OPEN TAB IN VIEW: reopened on a tab at the foot of the
// list (the menu opens on the first tab with news, wherever it sits), the row
// is there to be seen.
TEST_CASE("settings sidebar: reopening the menu shows the open tab's row") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_reveal\\");
    host.showSettings(true);
    host.setActiveTab("Charts");
    host.draw();
    host.stepScroll(7, -100);   // scrolled away from it
    host.draw();
    host.showSettings(false);
    host.showSettings(true);
    host.draw();
    host.draw();
    CHECK(host.regionSignature().find("7:session_charts;") != std::string::npos);
    host.shutdown();
}

// The settings menu draws IDENTITY icons only: the flat hud-* copies. The
// status/marker set carries a baked 2px outline for contrast over the track
// (assets/icons/README.md), so one of those among the sidebar's flat glyphs
// reads as a single heavy, outlined icon -- the Find box's "magnifying-glass"
// did exactly that. The harness stages no icons, so both names are injected as
// theme overrides at sprite indices nothing else uses, and the drawn quads say
// which one the menu reached for.
TEST_CASE("settings: the Find box draws the flat identity icon") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasIconTheming());
    REQUIRE(host.hasQuadSprite());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_flat_icons\\");
    host.installTheme("tflat", 1.0f, 1.0f, /*titleBand=*/1, /*card=*/1);
    constexpr int kFindFlat = 900013, kFindOutlined = 900014;
    REQUIRE(host.setThemeIcon("hud-find", kFindFlat, 1));
    REQUIRE(host.setThemeIcon("magnifying-glass", kFindOutlined, 1));
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();

    auto drawn = [&](int sprite) {
        const int n = static_cast<int>(host.hudQuadRects(PluginHost::HUD_SETTINGS).size());
        for (int i = 0; i < n; ++i) {
            if (host.quadSprite(PluginHost::HUD_SETTINGS, i) == sprite) return true;
        }
        return false;
    };
    CHECK_MESSAGE(drawn(kFindFlat), "the Find box should draw hud-find");
    CHECK_MESSAGE(!drawn(kFindOutlined), "the Find box drew the outlined magnifying-glass");

    host.showSettings(false);
    host.clearTheme();
}

// TICK BOXES LIGHT ON HOVER EVERYWHERE. Hover takes the first region under the
// pointer, and a row's tooltip region is pushed first and spans the row, so a
// box inside such a row never saw the hover: the Widgets and Decks tables'
// Visible/Title boxes never lit at all, while every other box in the menu
// (addToggleControl, the sidebar) does. The fix: a table cell lights from the
// control under the row region (SettingsHud::m_hoveredControlIndex), keeping
// the row's band and text.
namespace {
std::vector<unsigned long> settingsInks(PluginHost& host) {
    std::vector<unsigned long> out;
    const size_t n = host.hudQuadRects("settings_hud").size();
    for (size_t i = 0; i < n; ++i) out.push_back(host.quadColor("settings_hud", static_cast<int>(i)));
    return out;
}
bool settingsShows(PluginHost& host, const char* needle) {
    for (const auto& r : host.hudStringRows("settings_hud"))
        if (r.text.find(needle) != std::string::npos) return true;
    return false;
}
void hoverAt(PluginHost& host, float x, float y) {
    host.injectMouse(true, x, y, 0);
    host.draw();
    host.draw();
}
}  // namespace

TEST_CASE("settings Widgets table: hovering the Visible box lights it, the row keeps its band and text") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    REQUIRE(host.hasInkHooks());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_widgets_hover\\");
    host.showSettings(true);
    host.setActiveTab("Widgets");
    host.draw();
    float x = 0.0f, y = 0.0f;
    REQUIRE(host.settingsRegionCenter("widgets.speed", &x, &y));

    // The row's name sits at its left edge; hovering it lights the band only.
    double nameX = -1.0;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.text == "Speed") { nameX = r.x; break; }
    }
    REQUIRE(nameX >= 0.0);
    hoverAt(host, static_cast<float>(nameX) + 0.002f, y);
    const std::vector<unsigned long> overName = settingsInks(host);
    const size_t quads = overName.size();

    // Across the row, somewhere a box lights: a quad changes colour, none is
    // added or lost (the band stays the row's, the same width throughout).
    int lit = 0;
    for (float px = static_cast<float>(nameX) + 0.004f; px < x + (x - static_cast<float>(nameX)); px += 0.003f) {
        hoverAt(host, px, y);
        const std::vector<unsigned long> inks = settingsInks(host);
        if (inks.size() != quads) continue;   // a cell's dropdown or slider draws its own hover
        if (inks != overName) ++lit;
    }
    CHECK(lit > 0);

    host.injectMouse(false);
    host.shutdown();
}

// THE APPEARANCE TAB'S COLOURS ARE TWO COLUMNS OF FIVE, side by side
// (SettingsLayoutContext::beginColumns). Pins what a two-column row can get wrong
// and a one-column one cannot: the pairs sharing a row, the cells emitted in slot
// order (left column, then right), and each cell's dropdown sitting in its own
// cell and picking its OWN slot -- a payload stamped onto the wrong regions, or a
// right cell whose box sits under the left cell's tooltip region, still renders
// perfectly.
//
// The cell bounds are derived from the two cells' tooltip-region centres: they
// are 32 characters apart (a cell of 29 and a gap of 3), which gives the
// character width without a hook.
TEST_CASE("settings Appearance tab: the colours are two columns of five") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_colors\\");
    host.showSettings(true);
    host.setActiveTab("Appearance");
    host.draw();

    const char* left[]  = { "primary", "secondary", "tertiary", "muted", "background" };
    const char* right[] = { "accent", "positive", "neutral", "warning", "negative" };
    float lx[5], ly[5], rx[5], ry[5];
    for (int i = 0; i < 5; ++i) {
        const std::string l = std::string("appearance.color_") + left[i];
        const std::string r = std::string("appearance.color_") + right[i];
        REQUIRE(host.settingsRegionCenter(l.c_str(), &lx[i], &ly[i]));
        REQUIRE(host.settingsRegionCenter(r.c_str(), &rx[i], &ry[i]));
        CHECK(ly[i] == doctest::Approx(ry[i]));   // a pair shares its row
        CHECK(rx[i] > lx[i]);                     // ...the right cell to the right
        if (i > 0) {
            CHECK(ly[i] > ly[i - 1]);             // each column runs down
            CHECK(lx[i] == doctest::Approx(lx[0]));
            CHECK(rx[i] == doctest::Approx(rx[0]));
        }
    }

    // Emission order is the slot order it always was: the left column, then the right.
    const std::vector<std::string> regions = splitRegions(host.regionSignature());
    auto indexOf = [&](const char* slot) {
        const std::string want = std::string(":appearance.color_") + slot;
        for (size_t i = 0; i < regions.size(); ++i) {
            const std::string& r = regions[i];
            if (r.size() > want.size() && r.compare(r.size() - want.size(), want.size(), want) == 0)
                return static_cast<int>(i);
        }
        return -1;
    };
    int prev = -1;
    for (const char* slot : { "primary", "secondary", "tertiary", "muted", "background",
                              "accent", "positive", "neutral", "warning", "negative" }) {
        const int at = indexOf(slot);
        CHECK_MESSAGE(at > prev, slot);
        prev = at;
    }

    // Each cell's dropdown sits in its own cell and picks its own slot.
    // ColorSlot ordinals: PRIMARY 0, BACKGROUND 4, POSITIVE 5, NEGATIVE 8, ACCENT 9.
    const float cw = (rx[0] - lx[0]) / 32.0f;
    const float leftCellX = lx[0] - 14.5f * cw;
    const float rightCellX = leftCellX + 32.0f * cw;
    auto inCell = [&](const char* slot, float cellX) {
        const std::string id = std::string("appearance.color_") + slot;
        float x0 = 0.0f, y = 0.0f, w = 0.0f;
        REQUIRE(host.settingsDropdownSpan(id.c_str(), &x0, &y, &w));
        CHECK_MESSAGE(x0 >= cellX - 0.01f * cw, slot);
        CHECK_MESSAGE(x0 + w <= cellX + 29.0f * cw + 0.01f * cw, slot);
    };
    inCell("background", leftCellX);
    inCell("accent", rightCellX);
    inCell("negative", rightCellX);
    // The dropdowns' places in the tab's list (pickDropdown counts content
    // dropdowns in layout order): a slot's box is the second region carrying its
    // id, after the row's tooltip.
    auto dropdownIndex = [&](const char* slot) {
        const std::string want = std::string("appearance.color_") + slot;
        std::string boxType;   // the type of the id's second region
        int seen = 0;
        for (const std::string& r : regions) {
            const size_t colon = r.find(':');
            if (r.substr(colon + 1) == want && ++seen == 2) { boxType = r.substr(0, colon); break; }
        }
        REQUIRE(!boxType.empty());
        int n = 0;
        for (const std::string& r : regions) {
            const size_t colon = r.find(':');
            if (r.substr(0, colon) != boxType || r.substr(colon + 1) == "-") continue;   // "-": the sidebar's profile box
            if (r.substr(colon + 1) == want) return n;
            ++n;
        }
        return -1;
    };
    REQUIRE(host.colorOverridden(9) == 0);
    REQUIRE(host.pickDropdown(dropdownIndex("accent"), /*up=*/true));
    CHECK(host.colorOverridden(9) == 1);
    CHECK(host.colorOverridden(0) == 0);
    REQUIRE(host.colorOverridden(5) == 0);
    host.draw();
    REQUIRE(host.pickDropdown(dropdownIndex("background"), /*up=*/true));
    CHECK(host.colorOverridden(4) == 1);
    CHECK(host.colorOverridden(8) == 0);              // not Negative, its row-mate
    host.draw();
    REQUIRE(host.pickDropdown(dropdownIndex("negative"), /*up=*/true));
    CHECK(host.colorOverridden(8) == 1);
    CHECK(host.colorOverridden(5) == 0);
    host.shutdown();
}

// EVERY HUD TAB OPENS WITH ITS APPEARANCE BLOCK: the boxes on one row
// (beginToggles: Visible, Title), then two columns (beginColumns): Theme and
// Opacity down the left, Scale on the right, emitted in that order. A run that
// forgot to rewind would put Scale under Opacity; one that never advanced would
// stack every cell on one row.
TEST_CASE("settings HUD tab: the Appearance block is boxes, then two columns") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_block\\");
    host.showSettings(true);
    host.setActiveTab("Standings");
    host.draw();

    float vx = 0.0f, vy = 0.0f, tx = 0.0f, ty = 0.0f, hx = 0.0f, hy = 0.0f;
    float ox = 0.0f, oy = 0.0f, sx = 0.0f, sy = 0.0f;
    // The boxes by their labels: "common.visible" also names the sidebar's
    // boxes, which are built first.
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.text == "Visible") { vx = static_cast<float>(r.x); vy = static_cast<float>(r.y); }
        if (r.text == "Title") { tx = static_cast<float>(r.x); ty = static_cast<float>(r.y); }
    }
    REQUIRE(vx > 0.0f);
    REQUIRE(tx > 0.0f);
    // Theme when themes are installed, Texture otherwise (none are staged here).
    REQUIRE((host.settingsRegionCenter("common.theme", &hx, &hy) ||
             host.settingsRegionCenter("common.texture", &hx, &hy)));
    REQUIRE(host.settingsRegionCenter("common.opacity", &ox, &oy));
    REQUIRE(host.settingsRegionCenter("common.scale", &sx, &sy));
    CHECK(ty == doctest::Approx(vy));         // the boxes share a row...
    CHECK(tx > vx);                           // ...side by side
    CHECK(hy > vy);                           // the choices below them
    CHECK(oy > hy);                           // Opacity under Theme...
    CHECK(ox == doctest::Approx(hx));
    CHECK(sy == doctest::Approx(hy));         // ...Scale beside Theme
    CHECK(sx > hx);

    // The next section starts under the taller column, not under the last cell.
    float rx = 0.0f, ry = 0.0f;
    REQUIRE(host.settingsRegionCenter("standings.rows", &rx, &ry));
    CHECK(ry > oy);
    host.shutdown();
}

// A bounded number draws as a slider under its value (SettingsLayoutContext::
// addSliderTrack): a press on the track sets the value at that point, a drag
// follows the cursor, and a drag past either end stops at that end. Read back
// from the value the row draws, which is what the player sees.
TEST_CASE("settings slider: press and drag set the value, clamped at the ends") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_slider\\");
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();

    // The value string drawn on the slider's row: inside the track's span, and
    // the nearest one whose top is above the track's centre line (the next row's
    // top is below it).
    auto valueOn = [&](float centreY, float x0, float w) {
        std::string best;
        double bestGap = 1.0;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.x < x0 - 0.001 || r.x >= x0 + w || r.y > centreY) continue;
            if (centreY - r.y < bestGap) { bestGap = centreY - r.y; best = r.text; }
        }
        return best;
    };

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsSliderSpan("common.opacity", &x0, &y, &w));
    REQUIRE(w > 0.0f);
    host.leftDragAt(x0 + w * 0.1f, y, x0 + w * 0.5f, y);
    host.draw();
    INFO("opacity reads " << valueOn(y, x0, w));
    CHECK(valueOn(y, x0, w).rfind("50%", 0) == 0);

    host.leftDragAt(x0 + w * 0.5f, y, x0 - w, y);   // past the left end
    host.draw();
    CHECK(valueOn(y, x0, w).rfind("0%", 0) == 0);

    REQUIRE(host.settingsSliderSpan("common.scale", &x0, &y, &w));
    host.leftDragAt(x0 + w * 0.05f, y, x0 + w * 2.0f, y);   // past the right end
    host.draw();
    INFO("scale reads " << valueOn(y, x0, w));
    CHECK(valueOn(y, x0, w).rfind("300%", 0) == 0);

    // Every number is a slider, a duration that once wrapped round to Off too:
    // Off is its left end.
    host.setActiveTab("Notices");
    host.draw();
    float nx = 0.0f, ny = 0.0f, nw = 0.0f;
    CHECK(host.settingsSliderSpan("notices.duration", &nx, &ny, &nw));
    host.shutdown();
}

// A held drag sets the value step by step; the settings were marked for save
// only on the release. Closing the menu with the button still down left the new
// value in memory and unsaved (review of #1009): the end of a drag that set a
// value marks it, however the drag ends.
TEST_CASE("settings slider: a drag the menu closes on is still saved") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    REQUIRE(host.hasMarkDirty());
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\settings_layout_slider_close\\";
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests", nullptr);
    CreateDirectoryA(save.c_str(), nullptr);
    host.startup(save.c_str());
    // One open and close first: a first close marks settings dirty on its own
    // (What's New dismisses the tab's markers), which would pass this case
    // without the fix.
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();
    host.showSettings(false);
    host.draw();
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();
    REQUIRE(host.save());
    REQUIRE_FALSE(host.isDirty());
    host.showSettings(false);   // the close alone marks nothing now
    host.draw();
    REQUIRE_FALSE(host.isDirty());
    host.showSettings(true);
    host.draw();

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsSliderSpan("common.opacity", &x0, &y, &w));
    host.injectMouse(true, x0 + w * 0.1f, y, 0); host.draw();
    host.injectMouse(true, x0 + w * 0.1f, y, 1); host.draw();
    host.injectMouse(true, x0 + w * 0.5f, y, 1); host.draw();
    host.showSettings(false);                       // closed with the button held
    host.draw();
    CHECK(host.isDirty());
    host.shutdown();
}

// UI scale resizes the settings panel itself, so applied live the track slid
// out from under a held cursor and the knob drifted away from it. A drag only
// moves the value shown (SteppedControl::dragSet); the release applies it.
TEST_CASE("settings slider: UI scale applies on release, not while held") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_uiscale\\");
    host.showSettings(true);
    host.setActiveTab("Appearance");
    host.draw();
    REQUIRE(host.hudScales("settings_hud").drawn == 1000);

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsSliderSpan("appearance.ui_scale", &x0, &y, &w));
    auto rowSays = [&](const char* text) {
        for (const auto& r : host.hudStringRows("settings_hud")) {
            // The value is padded to the slider's width: match its start.
            if (r.text.rfind(text, 0) == 0 && r.x >= x0 - 0.001 && r.x < x0 + w) return true;
        }
        return false;
    };
    host.injectMouse(true, x0 + w * 0.5f, y, 0); host.draw();
    host.injectMouse(true, x0 + w * 0.5f, y, 1); host.draw();
    host.injectMouse(true, x0 + w * 0.75f, y, 1); host.draw();
    host.draw();
    CHECK(rowSays("125%"));                                  // the row follows the drag...
    CHECK(host.hudScales("settings_hud").drawn == 1000);     // ...the panel does not
    host.injectMouse(true, x0 + w * 0.75f, y, 0); host.draw();
    host.draw();
    CHECK(host.hudScales("settings_hud").drawn == 1250);
    host.shutdown();
}

// A dragged panel sits at its offset on screen, while the regions stay in build
// space: the slider once took the track's build-space left edge as the cursor's
// origin, so with the menu moved right by a track's width every press read as
// the right end (100%, 300%) and a drag stayed pinned there.
TEST_CASE("settings slider: the value follows the cursor on a moved panel") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_slider_moved\\");
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsSliderSpan("common.opacity", &x0, &y, &w));
    const auto before = host.hudScreenEdges("settings_hud");
    const float dx = w * 1.5f;
    REQUIRE(host.setHudOffset("settings_hud", dx, 0.0f));
    host.draw();
    const auto moved = host.hudScreenEdges("settings_hud");
    const float shift = static_cast<float>(moved.l - before.l) / 1e6f;
    REQUIRE(shift > w);   // really moved by more than a track

    auto valueOn = [&](float centreY) {   // the strings are on screen, moved too
        std::string best;
        double bestGap = 1.0;
        const float sx = x0 + shift;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.x < sx - 0.001 || r.x >= sx + w || r.y > centreY) continue;
            if (centreY - r.y < bestGap) { bestGap = centreY - r.y; best = r.text; }
        }
        return best;
    };
    host.leftDragAt(x0 + shift + w * 0.1f, y, x0 + shift + w * 0.5f, y);
    host.draw();
    INFO("opacity reads " << valueOn(y));
    CHECK(valueOn(y).rfind("50%", 0) == 0);
    host.shutdown();
}

// A dropdown's caret sits in the cell its row's right arrow region also spans,
// and hit-testing takes the first region pushed: a click on the caret stepped the
// value (and repeated while held) instead of opening the list.
TEST_CASE("settings dropdown: a click on the caret opens the list") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_caret\\");
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsDropdownSpan("map.colorize", &x0, &y, &w));
    auto brandBelow = [&]() {
        int n = 0;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.y > y && r.x >= x0 - 0.001 && r.x < x0 + w && r.text.rfind("Brand", 0) == 0) ++n;
        }
        return n;
    };
    REQUIRE(brandBelow() == 0);
    host.clickAt(x0 + w * 0.97f, y);   // the caret, at the box's right end
    host.draw();
    CHECK(brandBelow() == 1);
    host.shutdown();
}

// A range whose Off is stored as 0 but sits one step below its low end (the
// Director's Max shot) puts Off at the slider's left end: a drag there turns it
// off, and a drag back lands on a real number again, never 1..4 seconds.
TEST_CASE("settings slider: Off at the left end of an Off-below range") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_offbelow\\");
    host.directorSetEnabled(true);
    host.showSettings(true);
    host.setActiveTab("Director");
    host.draw();

    auto valueOn = [&](float centreY, float x0, float w) {
        std::string best;
        double bestGap = 1.0;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.x < x0 - 0.001 || r.x >= x0 + w || r.y > centreY) continue;
            if (centreY - r.y < bestGap) { bestGap = centreY - r.y; best = r.text; }
        }
        return best;
    };

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsSliderSpan("director.max_shot", &x0, &y, &w));
    host.leftDragAt(x0 + w * 0.5f, y, x0 + w * 2.0f, y);   // past the right end
    host.draw();
    CHECK(valueOn(y, x0, w).rfind("40s", 0) == 0);

    host.leftDragAt(x0 + w * 0.5f, y, x0 - w, y);   // past the left end
    host.draw();
    CHECK(valueOn(y, x0, w).rfind("Off", 0) == 0);

    host.leftDragAt(x0 + w * 0.5f, y, x0 + w * 0.03f, y);   // just inside it
    host.draw();
    CHECK(valueOn(y, x0, w).rfind("5s", 0) == 0);
    host.shutdown();
}

// A cycle of three or more named states draws as a dropdown (SettingsLayout-
// Context::addDropdownBox): a click on the box opens the list under it, a click
// on an entry picks it and closes the list, and a click anywhere else closes it
// and does nothing else. The list draws over the rows below, so the text it
// covers must be gone -- the game draws every string after every quad.
// Unthemed, each section gets a faint tint box reaching a little past its rows.
// It must not reach across the gutter: the sidebar's tints and the content's met
// edge to edge, so the two columns read as one block, where a theme's cards keep a
// gap. A quad straddling the gutter's midline is one that closes it -- only the
// panel's own background may span both columns.
TEST_CASE("settings unthemed: the section tints keep the sidebar gutter open") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasQuadRects());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_gutter\\");
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();
    const auto g = host.settingsGutter();
    REQUIRE(g.contentCardLeft > g.sidebarCardRight);
    const double mid = (g.sidebarCardRight + g.contentCardLeft) / 2.0;
    const double colW = g.contentCardLeft - g.sidebarCardRight;
    const auto e = host.hudScreenEdges(PluginHost::HUD_SETTINGS);
    const double panelW = (e.r - e.l) / 1e6;
    REQUIRE(panelW > 0.0);
    int tints = 0, straddling = 0;
    for (const auto& q : host.hudQuadRects("settings_hud")) {
        const double w = q.r - q.l;
        if (w <= colW * 4.0) continue;           // icons, carets, sliders: nowhere near
        const bool reachesGutter = (q.r > g.sidebarCardRight && q.r < g.contentCardLeft) ||
                                   (q.l > g.sidebarCardRight && q.l < g.contentCardLeft);
        if (reachesGutter) ++tints;              // a tint edge inside the gutter, as designed
        if (q.l < mid && q.r > mid && w < panelW * 0.9) ++straddling;   // not the frame or band
    }
    CHECK(tints > 0);                            // the case is looking at the tints at all
    CHECK(straddling == 0);
}

// Every list of three or more values names its values, so it draws as a dropdown. A
// list that does not was built around the shared descriptor rather than through it,
// which is how the hand-rolled cyclers this sweep replaced looked; the case keeps a
// new one from slipping back in on any tab.
TEST_CASE("settings dropdown: no tab has a 3+ value list without names") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_unnamed\\");
    host.showSettings(true);
    const auto tabs = host.settingsAllTabNames();
    REQUIRE(tabs.size() > 20);
    for (const std::string& tab : tabs) {
        host.setActiveTab(tab.c_str());
        host.draw();
        INFO("tab: " << tab);
        CHECK(host.unnamedLists() == 0);
    }
}

TEST_CASE("settings dropdown: opens, picks an entry, and closes on a click outside") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_dropdown\\");
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsDropdownSpan("map.colorize", &x0, &y, &w));
    // Strings in the box's column below it: what the list will cover.
    auto below = [&](const char* text) {
        int n = 0;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.y > y && r.x >= x0 - 0.001 && r.x < x0 + w && r.text.rfind(text, 0) == 0) ++n;
        }
        return n;
    };
    REQUIRE(below("100%") == 1);      // Marker scale's value, the row under it
    CHECK(below("Brand") == 0);

    host.clickAt(x0 + w * 0.5f, y);   // open
    host.draw();
    CHECK(below("Brand") == 1);       // the list...
    CHECK(below("100%") == 0);        // ...hides the row it covers

    // Pick "Brand", the list's second entry, one row under the first.
    float bx = 0.0f, by = 0.0f;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.y > y && r.text == "Brand") { bx = static_cast<float>(r.x); by = static_cast<float>(r.y); }
    }
    REQUIRE(by > 0.0f);
    host.clickAt(bx + 0.005f, by + 0.005f);
    host.draw();
    CHECK(below("Brand") == 0);       // closed
    CHECK(below("100%") == 1);
    // The box now reads Brand (padded to its field): on its own row, top above its centre.
    bool picked = false;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.text.rfind("Brand", 0) == 0 && r.y <= y && y - r.y < (by - y) * 0.5 &&
            r.x >= x0 - 0.001 && r.x < x0 + w) picked = true;
    }
    CHECK(picked);

    // Open again and HOVER an entry that is not the current one: the entry
    // itself lights up. The entries' regions once went in front of the rest, so
    // the hover index named a sidebar row instead and lit that.
    host.clickAt(x0 + w * 0.5f, y);
    host.draw();
    REQUIRE(below("Uniform") == 1);
    float ux = 0.0f, uy = 0.0f;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.y > y && r.text == "Uniform") { ux = static_cast<float>(r.x); uy = static_cast<float>(r.y); }
    }
    REQUIRE(uy > 0.0f);
    auto entryLit = [&]() {   // a quad spanning the entry's line, starting left of its text
        for (const auto& q : host.hudQuadRects("settings_hud")) {
            if (q.l <= ux && q.l > ux - 0.01 && std::fabs(q.t - uy) < 0.002 && q.r > ux + 0.03 &&
                q.b - q.t < (by - y)) return true;
        }
        return false;
    };
    CHECK_FALSE(entryLit());
    host.injectMouse(true, ux + 0.005f, uy + 0.005f, 0);
    host.draw();
    host.draw();
    CHECK(entryLit());

    // Click outside: closed, and nothing under the click fired.
    const std::string tab = host.activeTab();
    host.clickAt(0.01f, 0.99f);
    host.draw();
    CHECK(below("Uniform") == 0);
    CHECK(host.activeTab() == tab);
    host.shutdown();
}

// An icon list (CycleControl::spriteOf - the map's Marker icon, a couple of
// hundred icons) opens as a grid of the icons themselves, with a caption row
// naming the hovered one; a click on a cell picks it. Names alone would wrap
// into more columns than the panel is wide.
TEST_CASE("settings dropdown: an icon list opens as a grid and picks by cell") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    REQUIRE(host.hasQuadRects());

    // The harness discovery tree has no icons, so stage the SHIPPED set through
    // the plugin's user-asset sync (the twitch_chat_test path), and take every
    // copy back out afterwards: the discovery tree outlives this test, and later
    // tests count what the menu draws without icons.
    static const char* const kSave = "Z:\\tmp\\mxbmrp3-tests\\settings_layout_icon_grid\\";
    const std::string save = kSave;
    // From the defaults: a save left by an earlier run has cell 20 picked already.
    std::filesystem::remove_all(kSave);
    CreateDirectoryA(save.c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3").c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3\\icons").c_str(), nullptr);
    struct Staged {
        std::vector<std::string> files;
        ~Staged() { for (const std::string& f : files) DeleteFileA(f.c_str()); }
    } staged;
    WIN32_FIND_DATAA fd;
    HANDLE find = FindFirstFileA(MXB_REPO_DATA_DIR "/icons/*.tga", &fd);
    REQUIRE(find != INVALID_HANDLE_VALUE);
    do {
        const std::string name = fd.cFileName;
        const std::string dst = save + "mxbmrp3\\icons\\" + name;
        if (CopyFileA((std::string(MXB_REPO_DATA_DIR "/icons/") + name).c_str(), dst.c_str(), FALSE)) {
            staged.files.push_back(dst);
            staged.files.push_back("plugins\\mxbmrp3_data\\icons\\" + name);
        }
    } while (FindNextFileA(find, &fd));
    FindClose(find);
    REQUIRE(staged.files.size() > 100);
    host.startup(kSave);
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsDropdownSpan("map.rider_shape", &x0, &y, &w));
    // Icon cells: square on screen (16:9 aspect) and small.
    auto icons = [&]() {
        std::vector<PluginHost::QuadRect> out;
        for (const auto& q : host.hudQuadRects("settings_hud")) {
            const double qw = q.r - q.l, qh = q.b - q.t;
            if (qh > 0.0 && qh < 0.05 && std::fabs(qh - qw * 16.0 / 9.0) < qh * 0.03) out.push_back(q);
        }
        return out;
    };
    const auto closed = icons();
    const size_t closedIcons = closed.size();
    host.clickAt(x0 + w * 0.5f, y);
    host.draw();
    // The grid's cells: the icons that were not there with the list closed.
    std::vector<PluginHost::QuadRect> grid;
    for (const auto& q : icons()) {
        bool before = false;
        for (const auto& c : closed) {
            if (std::fabs(c.l - q.l) < 1e-5 && std::fabs(c.t - q.t) < 1e-5) before = true;
        }
        if (!before) grid.push_back(q);
    }
    REQUIRE(grid.size() > 50);

    // The caption: the string just under the lowest cell (blanked strings keep
    // their place with no text, so skip those).
    double gridBottom = 0.0, gridLeft = 1.0;
    for (const auto& q : grid) { gridBottom = std::max(gridBottom, q.b); gridLeft = std::min(gridLeft, q.l); }
    auto caption = [&]() {
        std::string best;
        double bestY = 1.0;
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (!r.text.empty() && r.y >= gridBottom && r.y < bestY && r.x >= gridLeft - 0.02) {
                best = r.text;
                bestY = r.y;
            }
        }
        return best;
    };
    const std::string current = caption();
    REQUIRE_FALSE(current.empty());

    // Hover the 20th cell: the caption names it, then a click picks it.
    const auto& cell = grid[20];
    const float cx = static_cast<float>((cell.l + cell.r) * 0.5), cy = static_cast<float>((cell.t + cell.b) * 0.5);
    host.injectMouse(true, cx, cy, 0);
    host.draw();
    host.draw();
    const std::string hovered = caption();
    REQUIRE_FALSE(hovered.empty());
    CHECK(hovered != current);

    host.clickAt(cx, cy);
    host.draw();
    CHECK(icons().size() == closedIcons);   // closed
    bool picked = false;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.x >= x0 - 0.001 && r.x < x0 + w && std::fabs(r.y - y) < 0.02 &&
            r.text.rfind(hovered.substr(0, 6), 0) == 0) picked = true;
    }
    INFO("hovered " << hovered);
    CHECK(picked);
    host.shutdown();
}

// A colour slot's list is ColorConfig's own ring: Default, then the palette. A
// palette entry PINS the slot (setColor), and Default -- a real entry, not just
// where the arrows wrap to -- UN-pins it, so the slot follows the theme again.
// Picking Default by setting the theme's colour would leave it pinned.
TEST_CASE("settings dropdown: a colour list pins a palette entry and Default un-pins") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_colour_list\\");
    host.showSettings(true);
    host.setActiveTab("Appearance");
    host.draw();
    REQUIRE(host.colorOverridden(0) == 0);   // PRIMARY, untouched

    float x0 = 0.0f, y = 0.0f, w = 0.0f;
    REQUIRE(host.settingsDropdownSpan("appearance.color_primary", &x0, &y, &w));
    // An entry of the open list: off the box's own row.
    auto pick = [&](const char* name) {
        host.clickAt(x0 + w * 0.5f, y);   // open
        host.draw();
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.text == name && std::fabs(r.y - y) > 0.01) {
                host.clickAt(static_cast<float>(r.x) + 0.005f, static_cast<float>(r.y) + 0.005f);
                host.draw();
                return true;
            }
        }
        return false;
    };
    REQUIRE(pick("Crimson"));
    CHECK(host.colorOverridden(0) == 1);
    REQUIRE(pick("Default"));
    CHECK(host.colorOverridden(0) == 0);
    host.shutdown();
}

// A tracked rider's cell carries two swatch dropdowns ahead of its name: its
// colour, then its icon, each opening its own list. Picking a colour recolours
// the rider's swatch.
TEST_CASE("settings dropdown: a tracked rider's colour and icon dropdowns") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasInjectedMouse());
    REQUIRE(host.hasQuadRects());
    REQUIRE(host.hasInkHooks());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_rider_lists\\");
    REQUIRE(host.trackRider("Zed Rider"));
    host.showSettings(true);
    host.setActiveTab("Riders");
    host.draw();

    float cx0 = 0.0f, cy = 0.0f, cw = 0.0f, ix0 = 0.0f, iy = 0.0f, iw = 0.0f;
    REQUIRE(host.settingsDropdownSpan("riders.color", &cx0, &cy, &cw));
    REQUIRE(host.settingsDropdownSpan("riders.icon", &ix0, &iy, &iw));
    CHECK(cy == doctest::Approx(iy));
    CHECK(cx0 + cw < ix0);   // colour first, then icon
    float nx = 0.0f;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.text.rfind("Zed Rider", 0) == 0) nx = static_cast<float>(r.x);
    }
    CHECK(ix0 + iw < nx);    // both ahead of the name

    // The colour swatch: the last quad inside the colour box on its line.
    auto swatchColor = [&]() -> unsigned long {
        const auto quads = host.hudQuadRects("settings_hud");
        unsigned long c = 0;
        for (size_t i = 0; i < quads.size(); ++i) {
            const auto& q = quads[i];
            if (q.l >= cx0 - 0.001 && q.r <= cx0 + cw * 0.6 && q.t <= cy && q.b >= cy) {
                c = host.quadColor("settings_hud", static_cast<int>(i));
            }
        }
        return c;
    };
    const unsigned long before = swatchColor();
    REQUIRE(before != 0);
    auto listShows = [&](const char* name) {
        for (const auto& r : host.hudStringRows("settings_hud")) {
            if (r.text == name) return true;
        }
        return false;
    };

    host.clickAt(cx0 + cw * 0.5f, cy);   // the colour list
    host.draw();
    REQUIRE(listShows("Crimson"));
    float px = 0.0f, py = 0.0f;
    for (const auto& r : host.hudStringRows("settings_hud")) {
        if (r.text == "Crimson") { px = static_cast<float>(r.x); py = static_cast<float>(r.y); }
    }
    host.clickAt(px + 0.005f, py + 0.005f);
    host.draw();
    CHECK_FALSE(listShows("Crimson"));
    const unsigned long after = swatchColor();
    CHECK(after != 0);
    CHECK(after != before);

    host.clickAt(ix0 + iw * 0.5f, iy);   // the icon list, not the colours
    host.draw();
    CHECK_FALSE(listShows("Crimson"));
    host.shutdown();
}

// Every HUD's toggle has a row on the Hotkeys tab -- they used to be INI-only
// past the first nine for want of height -- Delta Trace's new one included.
TEST_CASE("settings Hotkeys: every HUD toggle has a row") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_hotkey_rows\\");
    host.showSettings(true);
    host.setActiveTab("Hotkeys");
    host.draw();
    // In the sidebar's order (the Session tabs, then the global ones),
    // which is also the README's: read down the left column, then the right.
    static const char* const kRows[] = {
        "hotkeys.settings", "hotkeys.map", "hotkeys.notices", "hotkeys.standings",
        "hotkeys.timing", "hotkeys.lap_log", "hotkeys.gap_bar", "hotkeys.records",
        "hotkeys.pitboard", "hotkeys.radar", "hotkeys.ideal_lap", "hotkeys.session",
        "hotkeys.performance", "hotkeys.stats", "hotkeys.telemetry", "hotkeys.delta_trace",
        "hotkeys.event_log",
        "hotkeys.session_charts", "hotkeys.rumble", "hotkeys.helmet", "hotkeys.stream_chat",
    };
    float prevX = -1.0f, prevY = -1.0f;
    for (const char* id : kRows) {
        float x = 0.0f, y = 0.0f;
        CHECK_MESSAGE(host.settingsRegionCenter(id, &x, &y), id << " has no row");
        const bool after = x > prevX + 0.01f || (std::fabs(x - prevX) <= 0.01f && y > prevY);
        CHECK_MESSAGE(after, id << " is out of the sidebar's order");
        prevX = x; prevY = y;
    }
    CHECK(host.settingsOverflowRows() <= 0.0);
    host.shutdown();
}

// beginColumns is told how many cells follow; a row added without bumping it
// lands its last cell on top of another. That shipped once on the Appearance
// Display grid (Glow added, Messages drawn over UI scale): every cell must get
// a place of its own.
TEST_CASE("settings Appearance: every Display cell has its own place in the grid") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_display_grid\\");
    host.showSettings(true);
    host.setActiveTab("Appearance");
    host.draw();
    static const char* const kCells[] = {
        "appearance.speed_unit", "appearance.fuel_unit", "appearance.temp_unit",
        "appearance.clock_format", "appearance.compact_times", "appearance.drop_shadow",
        "appearance.motion", "appearance.glow",
        "appearance.messages", "appearance.ui_scale" };
    std::vector<std::pair<float, float>> centres;
    for (const char* id : kCells) {
        float x = 0.0f, y = 0.0f;
        REQUIRE_MESSAGE(host.settingsRegionCenter(id, &x, &y), id);
        for (const auto& c : centres)
            CHECK_FALSE_MESSAGE((std::abs(c.first - x) < 1e-4f && std::abs(c.second - y) < 1e-4f), id);
        centres.push_back({ x, y });
    }
    host.shutdown();
}

// The same slip on any tab, swept rather than listed. It shipped twice: the
// Display grid above (Glow), then Event Log (Achievements joined under a game
// gate, Director drawn over Pit activity). endColumns counts each run's rows
// against its beginColumns, so a new tab or row is covered without a list here.
// Each tab is read on its own build: the tallest-tab measure has already run, so
// a draw after a tab switch lays out that tab alone.
TEST_CASE("settings columns: every run on every tab emits the rows it declared") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_column_counts\\");
    REQUIRE_MESSAGE(host.settingsColumnMiscounts() >= 0,
                    "MXBMRP3_Test_SettingsColumnMiscounts not exported (test build?)");
    host.showSettings(true);
    host.draw();
    CHECK_MESSAGE(host.settingsColumnMiscounts() == 0,
                  "the tallest-tab measure, which lays out every tab, met a miscounted run");
    const std::vector<std::string> tabs = host.settingsAllTabNames();
    REQUIRE(tabs.size() > 5u);
    for (const std::string& tab : tabs) {
        host.setActiveTab(tab.c_str());
        host.draw();
        CHECK_MESSAGE(host.settingsColumnMiscounts() == 0,
                      tab << ": a beginColumns count does not match the rows that follow it");
    }
    host.shutdown();
}

// Map > Layout reads from a dial down to the switches that ride it. Mode greys
// Range, Tilt and three of the switches, so it leads the section; before, the
// switches came first and at Overview the greyed boxes sat above the Mode that
// greyed them. Each column is one family: Range over Adaptive range on the
// left, Tilt over Relief over Shaded sides on the right.
TEST_CASE("settings: the Map's Layout puts each dial above the switches it greys") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\settings_layout_map_order\\");
    host.showSettings(true);
    host.setActiveTab("Map");
    host.draw();

    auto at = [&](const char* id, float* x, float* y) {
        const bool found = host.settingsRegionCenter(id, x, y);
        CHECK_MESSAGE(found, id);
        return found;
    };
    float modeX = 0, modeY = 0, rangeX = 0, rangeY = 0, tiltX = 0, tiltY = 0;
    float adaptiveX = 0, adaptiveY = 0, rotateX = 0, rotateY = 0;
    float reliefX = 0, reliefY = 0, sidesX = 0, sidesY = 0;
    REQUIRE(at("map.mode", &modeX, &modeY));
    REQUIRE(at("map.range", &rangeX, &rangeY));
    REQUIRE(at("map.tilt", &tiltX, &tiltY));
    REQUIRE(at("map.range_adaptive", &adaptiveX, &adaptiveY));
    REQUIRE(at("map.rotation", &rotateX, &rotateY));
    REQUIRE(at("map.relief", &reliefX, &reliefY));
    REQUIRE(at("map.relief_sides", &sidesX, &sidesY));

    // Mode opens the section: nothing it greys is above it.
    CHECK(modeY < rangeY);
    CHECK(modeY <= tiltY);
    CHECK(modeY < adaptiveY);
    CHECK(modeY < reliefY);
    CHECK(modeY < sidesY);
    // Left column: Range, then the switch that stretches it.
    CHECK(rangeY < adaptiveY);
    CHECK(adaptiveX < tiltX);
    // Right column: Tilt, then Relief, then Relief's walls.
    CHECK(tiltY < reliefY);
    CHECK(reliefY < sidesY);
    CHECK(reliefX > rangeX);
    CHECK(sidesX > rangeX);
    CHECK(rotateX < tiltX);

    host.showSettings(false);
}

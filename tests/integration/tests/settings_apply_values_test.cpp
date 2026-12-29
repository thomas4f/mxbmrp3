// ============================================================================
// tests/integration/tests/settings_apply_values_test.cpp
// Apply-path coverage for NON-DEFAULT enum / float / int values.
//
// The idempotency test round-trips DEFAULT values only, so an app_* branch that
// ignored a loaded value but left the (identical) live default would still pass
// it. This test closes that blind spot: it loads profile-OVERRIDE values that
// differ from the base defaults and asserts they survive a load -> save round
// trip. That round trip only preserves an override if applyProfile() actually
// applied the loaded value to the live HUD (the active profile's overrides are
// re-captured FROM the live HUD on save — a sparse diff vs base). If app_<Hud>
// mis-parsed the enum, clamped/dropped the float/int, or ignored the key, the
// live HUD keeps the base default, capture writes no override, and the section
// vanishes here.
//
// Uses the same proven mechanism as reset_profile_test (base at factory + a
// [Hud:Practice] override that differs), but with enum/float/int anchors instead
// of booleans — the value types the registry's app_* parse paths (stringToX /
// validateX / std::stoi) that no other test exercises with non-default data.
// Practice (index 0) is the default active profile. Self-contained doctest.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <cstdio>   // std::remove
#include <filesystem>
#include <string>
#include <vector>

namespace {
struct Anchor { const char* section; const char* key; const char* alt; };

// Non-default, in-range alternates. Enums must be valid stringToX outputs; the
// numerics sit inside their validateX clamp ranges; floats use the exact
// std::to_string formatting the capture side re-emits, so they compare equal.
const std::vector<Anchor> kAnchors = {
    { "StandingsHud", "gapMode",          "PLAYER"    },  // enum, base ALL
    { "StandingsHud", "gapReferenceMode", "LEADER"    },  // enum, base PLAYER
    { "StandingsHud", "coloredMoves",     "1"         },  // bool, base 0
    { "StandingsHud", "displayRowCount",  "12"        },  // int,  base 10   (range 1..100)
    { "MapHud",       "riderColorMode",   "UNIFORM"   },  // enum, base RELATIVE_POS
    { "MapHud",       "labelMode",        "NONE"      },  // enum, base RACE_NUM
    { "GapBarHud",    "labelMode",        "RACE_NUM"  },  // enum, base NONE -- see below
    { "MapHud",       "trackWidthScale",  "2.000000"  },  // float,base 1.5  (range 0.5..3.0)
    { "LapLogHud",    "maxDisplayLaps",   "8"         },  // int,  base 5    (range 1..30)
    { "LapLogHud",    "reference",        "1"         },  // enum, base 0 SESSION_PB (ALLTIME_PB)
    { "LapLogHud",    "freezeDuration",   "7000"      },  // int,  base 5000 (range 0..10000)
};
} // namespace

TEST_CASE("settings apply: non-default enum/float/int values round-trip via applyProfile") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\settings_apply_values\\";
    const std::string iniPath =
        "Z:\\tmp\\mxbmrp3-tests\\settings_apply_values\\mxbmrp3\\mxbmrp3_settings.ini";

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    host.save();  // default INI: base sections at factory, activeProfile=0 (Practice)

    const std::string defText = ini::readFile(iniPath);
    REQUIRE_MESSAGE(!defText.empty(), "no settings.ini written at " << iniPath);
    const ini::Map D = ini::parse(defText);

    // Guard against a vacuous test: every anchor must exist in the base and its
    // alternate must actually differ from the base default.
    for (const Anchor& a : kAnchors) {
        const ini::Key base{ a.section, a.key };
        REQUIRE_MESSAGE(D.count(base), "base key missing: [" << a.section << "] " << a.key);
        REQUIRE_MESSAGE(D.at(base) != a.alt,
                        "alt equals base (vacuous) for [" << a.section << "] " << a.key
                        << " = " << a.alt);
    }

    // Append [Section:Practice] overrides carrying the alternates (grouped per
    // section so each header appears once), then load -> save -> re-read.
    std::string text = defText + "\n";
    std::string curSection;
    for (const Anchor& a : kAnchors) {
        if (a.section != curSection) {
            text += "[" + std::string(a.section) + ":Practice]\n";
            curSection = a.section;
        }
        text += std::string(a.key) + "=" + a.alt + "\n";
    }
    ini::writeFile(iniPath, text);
    host.loadSettings(saveWin);   // applyProfile(Practice) applies the overrides live
    host.save();                  // captures live Practice -> writes the sparse diff

    const ini::Map R = ini::parse(ini::readFile(iniPath));
    for (const Anchor& a : kAnchors) {
        const ini::Key ovr{ std::string(a.section) + ":Practice", a.key };
        const ini::Key base{ a.section, a.key };
        // Precompute the identity as a std::string so it prints correctly in the
        // failure message (streaming a bare const char* here mis-renders).
        const std::string id = "[" + std::string(a.section) + ":Practice] " + a.key;
        // Survived => app_<Hud> parsed the loaded value, applied it to the live HUD,
        // and capture read it back as a diff-vs-base override. Use CHECK (not REQUIRE)
        // so a failure still reaches host.shutdown() and the process exits cleanly
        // instead of hanging on the still-running HTTP-server thread; guard R.at()
        // on the missing-key path so it can't throw past the assertion.
        CHECK_MESSAGE(R.count(ovr) == 1,
                      "override lost for " << id << " — applyProfile did not apply the "
                      "loaded value (app_" << std::string(a.section) << " mis-parsed/ignored it)");
        if (R.count(ovr)) CHECK_MESSAGE(R.at(ovr) == a.alt, "wrong value for " << id);
        CHECK(R.at(base) == D.at(base));   // base default untouched
    }

    host.shutdown();
}

// ---------------------------------------------------------------------------
// The gap bar's labelMode used to be written as a BARE INT (`labelMode=2`) while
// Map and Radar wrote the name for the same enum, the same key and the same
// setting. Unifying the spelling is only safe if the int still LOADS: every INI
// in the wild carries one, and an unparseable value is indistinguishable from an
// absent one at the apply layer -- so reading names only would have reset every
// existing gap-bar label choice to NONE on upgrade, with nothing on screen or in
// the log to say it had happened.
//
// So this is the upgrade itself: seed the old spelling, load, and require that
// the choice survived AND that the next save rewrote it in the new spelling.
// The second half matters as much as the first -- a compat path that reads the
// old value but keeps re-emitting it leaves the two sections disagreeing forever,
// which is the thing being fixed.
// ---------------------------------------------------------------------------
TEST_CASE("settings apply: the gap bar's legacy integer labelMode loads and is rewritten as a name") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\settings_apply_values\\";
    const std::string iniPath =
        "Z:\\tmp\\mxbmrp3-tests\\settings_apply_values\\mxbmrp3\\mxbmrp3_settings.ini";

    // START FROM FACTORY, by deleting the INI the case above left behind. That case
    // now carries a GapBarHud labelMode anchor, so it writes [GapBarHud:Practice]
    // labelMode=RACE_NUM -- and inheriting that made THIS case pass with the legacy
    // compat path deleted, because the value it asserts was already in the file
    // before the seeded one was appended. The mutation check caught it; the guard
    // below is what makes it stay caught.
    std::remove(iniPath.c_str());

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    host.save();

    const std::string defText = ini::readFile(iniPath);
    REQUIRE_MESSAGE(!defText.empty(), "no settings.ini written at " << iniPath);
    const ini::Key base{ "GapBarHud", "labelMode" };
    const ini::Map D = ini::parse(defText);
    REQUIRE(D.count(base));
    // The premise: the base is NOT the value we are about to seed, so a load that
    // silently dropped the override could not pass by coincidence.
    REQUIRE(D.at(base) == "NONE");
    // ...and no override exists YET, so the one asserted below can only have come
    // from the seeded legacy value.
    REQUIRE_MESSAGE(defText.find("[GapBarHud:Practice]") == std::string::npos,
                    "a GapBarHud profile override already exists -- this case would "
                    "assert a value it did not seed");

    // 2 == RACE_NUM, in the ordinal spelling the gap bar shipped with.
    ini::writeFile(iniPath, defText + "\n[GapBarHud:Practice]\nlabelMode=2\n");
    host.loadSettings(saveWin);
    host.save();

    const ini::Map R = ini::parse(ini::readFile(iniPath));
    const ini::Key ovr{ "GapBarHud:Practice", "labelMode" };
    CHECK_MESSAGE(R.count(ovr) == 1,
                  "the legacy integer labelMode did not survive the load -- every "
                  "existing gap-bar label choice would reset to NONE on upgrade");
    if (R.count(ovr)) {
        CHECK_MESSAGE(R.at(ovr) == "RACE_NUM",
                      "loaded, but re-emitted as '" << R.at(ovr) << "' rather than the "
                      "name Map and Radar write -- the two spellings never converge");
    }

    host.shutdown();
}

// APPEARANCE > OPACITY (UiConfig::getDefaultOpacity). A HUD shipped at 33%
// follows it, saved as backgroundOpacity=default; one the player set keeps its
// own; one shipped at another value (the Map at 0%, the Toggles strip at 100%)
// never follows.
// A file from before (v13) spells "follows" as 0.33, in a base section written
// in full, so the migration must read 0.33 as Default -- else no upgrader's HUD
// would ever follow the new row.
TEST_CASE("settings apply: HUDs at 33% follow Appearance > Opacity, and an older file's 0.33 does too") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\settings_apply_opacity\\";
    const std::string iniPath =
        "Z:\\tmp\\mxbmrp3-tests\\settings_apply_opacity\\mxbmrp3\\mxbmrp3_settings.ini";

    std::filesystem::create_directories("/tmp/mxbmrp3-tests/settings_apply_opacity/mxbmrp3");
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    host.save();
    const ini::Map D = ini::parse(ini::readFile(iniPath));
    CHECK(D.at({"Display", "opacity"}) == "0.33");
    CHECK(D.at({"StandingsHud", "backgroundOpacity"}) == "default");
    CHECK(D.at({"TimingHud", "backgroundOpacity"}) == "default");
    CHECK(std::stof(D.at({"MapHud", "backgroundOpacity"})) == doctest::Approx(0.0f));   // ships at 0%
    CHECK(D.at({"ToggleStripWidget", "backgroundOpacity"}) == "1.000000");   // ships at 100%: its own

    // The row moves every follower and nothing else; Map has its own value.
    host.writeSettingsFile(saveWin, "[Settings]\nversion=14\n\n[Display]\nopacity=0.6\n\n"
                                    "[MapHud]\nbackgroundOpacity=0.5\n");
    host.loadSettings(saveWin);
    CHECK(host.hudOpacity("standings_hud") == doctest::Approx(0.6f));
    CHECK(host.hudOpacity("map_hud") == doctest::Approx(0.5f));
    CHECK(host.hudOpacity("toggle_strip_widget") == doctest::Approx(1.0f));
    host.save();
    const ini::Map A = ini::parse(ini::readFile(iniPath));
    CHECK(A.at({"StandingsHud", "backgroundOpacity"}) == "default");
    CHECK(std::stof(A.at({"MapHud", "backgroundOpacity"})) == doctest::Approx(0.5f));

    // The HUD's own slider: off the shared value it has its own (in the active
    // profile's section); dragged back onto it, it follows again, so the
    // profile no longer differs from the base's default.
    CHECK(host.hudOpacity("timing_hud", 0.45f) == doctest::Approx(0.45f));
    host.save();
    CHECK(std::stof(ini::parse(ini::readFile(iniPath)).at({"TimingHud:Practice", "backgroundOpacity"})) ==
          doctest::Approx(0.45f));
    CHECK(host.hudOpacity("timing_hud", 0.6f) == doctest::Approx(0.6f));
    host.save();
    CHECK(ini::parse(ini::readFile(iniPath)).count({"TimingHud:Practice", "backgroundOpacity"}) == 0u);

    // An upgrader's file: every base section carries the number. 33% follows,
    // the player's 50% stays, the card's 66% stays its own.
    host.writeSettingsFile(saveWin, "[Settings]\nversion=13\n\n[Display]\nopacity=0.8\n\n"
                                    "[StandingsHud]\nbackgroundOpacity=0.330000\n\n"
                                    "[MapHud]\nbackgroundOpacity=0.500000\n\n"
                                    "[TimingHud]\nbackgroundOpacity=0.400000\n\n"
                                    "[StandingsHud:Race]\nbackgroundOpacity=0.330000\n\n"
                                    "[MapHud:Race]\nbackgroundOpacity=0.330000\n");
    host.loadSettings(saveWin);
    CHECK(host.hudOpacity("standings_hud") == doctest::Approx(0.8f));
    CHECK(host.hudOpacity("map_hud") == doctest::Approx(0.5f));
    host.save();
    const ini::Map U = ini::parse(ini::readFile(iniPath));
    CHECK(U.at({"StandingsHud", "backgroundOpacity"}) == "default");
    CHECK(std::stof(U.at({"MapHud", "backgroundOpacity"})) == doctest::Approx(0.5f));
    // A HUD that could follow, at a value the player set: kept.
    CHECK(std::stof(U.at({"TimingHud", "backgroundOpacity"})) == doctest::Approx(0.4f));
    // A profile's 0.33 follows too, so it matches the base and is not written;
    // the Map's 0.33 is a value the player set.
    CHECK(U.count({"StandingsHud:Race", "backgroundOpacity"}) == 0u);
    CHECK(std::stof(U.at({"MapHud:Race", "backgroundOpacity"})) == doctest::Approx(0.33f));
    host.shutdown();
}

// ============================================================================
// tests/integration/tests/achievements_test.cpp
// Achievements end to end: the real callbacks feed StatsManager, StatsManager
// feeds AchievementManager, and the result lands in mxbmrp3_stats.json beside
// the numbers it was computed from. Pins the four rules the feature is built on:
//
//   1. A race finish awards its tiers at the record point (not on save), one
//      toast per tier, and the tiers persist through the leave-track flush and
//      come back on the next startup WITHOUT re-toasting.
//   2. UPGRADE: a stats file from before achievements existed (no block) has
//      everything its numbers already satisfy granted silently on load, with
//      ONE summary toast rather than one per tier.
//   3. The toast master gates DISPLAY only: with [Achievements] visible=0 a tier is still
//      earned and stored, and nothing is queued.
//   4. The RELOAD_CONFIG feed (Tinkerer) works from a fresh install, and the
//      widget actually puts the toast on screen on the next draw.
//   5. FMX: a landed backflip whose chain completes reaches the lifetime totals
//      (trick, backflip, airtime, kind) and the "fmx" block of the stats file;
//      the flip toast fires at the chain's completion, not at the landing. A
//      wheelie after it feeds the balance rows (longest hold, back-wheel
//      distance), the best chain, and the second trick kind.
//   6. The race-side extras a finish reads: the weather (Mudder), the grid size
//      (Crowd Surfer), the longest single session (Marathon, a max not a last),
//      and the distinct tracks and bikes (Globetrotter, Collector).
//   7. The lifetime totals behind the rows stay exact whether they were bumped in
//      the clean cache (a gear shift, a crash, the odometer) or recomputed after
//      a lap dirtied it.
//   8. A toast is not consumed while the hide-all-HUDs hotkey keeps the widget
//      off screen: it waits, and shows when the HUDs come back.
//   9. The Stats HUD persists in ONE global [StatsHud] section through the same
//      base-key serializer as every HUD (companion decoupling included), and a
//      file from when it was per-profile loads its base section unchanged.
//  10. Clean Sheet reads the BEST penalty-free run: a penalty ends the run, the
//      best stays; Leap Forward counts a PB beaten by a full second, not any PB;
//      Iron Butt reads the longest session from the file (the session clock is
//      the real one, so its record point is pinned only through persistence).
//  11. The toast's default place: right edge on Speed's, a cell above the Speed
//      and Gear row, never over them -- and a longer toast grows LEFT from that
//      edge (the card is right-anchored, like the centre stack is centre-
//      anchored), so a fixed-left default could not have hugged the corner.
//  12. A fresh install earns neither Keymaster nor Interior Decorator from the
//      shipped setup: the settings key ships bound and Radar/Gamepad ship with
//      a "none" theme override, and both used to count, so every new player
//      got the two rows at the first settings save (1.32, MX Bikes). A key the
//      player binds and a theme they pick still earn them.
//  13. A live earn is an Event Log row (and so in /api/state) worded as its
//      toast's title, one per tier, in the toast's tier metal; a
//      halfway card and a load-time grant are not.
//
// Player = first active RaceAddEntry after EventInit. Self-contained doctest;
// see run_tests.sh.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"             // readFile / writeFile
#include "nlohmann/json.hpp"

#include <cstdio>   // std::remove, snprintf
#include <cstdlib>  // std::abs
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>

static constexpr int RACE1 = 6;

// ONE save directory for every case: run_tests.sh pre-creates
// Z:\tmp\mxbmrp3-tests\<test>\ and nothing creates a sibling, so each case
// starts by deleting the two files the previous one left.
static const char* kSaveWin = "Z:\\tmp\\mxbmrp3-tests\\achievements\\";
static const std::string kStatsPath =
    "Z:\\tmp\\mxbmrp3-tests\\achievements\\mxbmrp3\\mxbmrp3_stats.json";
static const std::string kIniPath =
    "Z:\\tmp\\mxbmrp3-tests\\achievements\\mxbmrp3\\mxbmrp3_settings.ini";

static void cleanSaveDir() {
    std::remove(kStatsPath.c_str());
    std::remove(kIniPath.c_str());
    // A styled overlay left by another test's sync would earn Stylist at startup.
    std::remove("plugins\\mxbmrp3_data\\web\\custom.css");
}

namespace {

nlohmann::json readStats(const std::string& path) {
    const std::string txt = ini::readFile(path);
    if (txt.empty()) return nlohmann::json();
    return nlohmann::json::parse(txt, nullptr, /*allow_exceptions=*/false);
}

// Drive a race the player (#10) wins from the front, then leave the track (the
// record + flush point). No `best` flag on the laps, so Hot Lapper stays out of
// the picture and the toast count is exact. The track name doubles as the track
// ID: StatsManager keys its records "trackId|bikeName", and the harness's
// default ID is empty, which would fold every track into one.
struct RaceSpec {
    const char* track = "TestTrack";
    const char* bike = "Test 450";
    int riders = 2;          // the player plus riders-1 others
    int laps = 3;
    int conditions = 0;      // 2 = rainy
    int penaltySeconds = 0;  // > 0: the player is handed a penalty before the finish
};

void winRace(PluginHost& host, const RaceSpec& spec) {
    host.eventInit(spec.track, "Alice", 1600.0f, 2, spec.bike, "MX1", /*trackId=*/spec.track);
    host.raceEvent(spec.track);
    host.session(RACE1, spec.laps, /*lengthMs=*/0, /*state=*/16, spec.conditions);
    host.addEntry(10, "Alice", spec.bike);
    std::vector<ClassRow> rows;
    rows.push_back({ .num = 10, .best = 90000, .laps = spec.laps, .gap = 0 });
    for (int i = 1; i < spec.riders; ++i) {
        const int num = 20 + i;
        char name[16];
        snprintf(name, sizeof(name), "Rider %d", num);
        host.addEntry(num, name, spec.bike);
        rows.push_back({ .num = num, .best = 91000, .laps = spec.laps, .gap = 1500 * i });
    }
    host.runInit(RACE1, spec.conditions);
    // RunStart is what marks the player as out there; without it the record at
    // the flag is gated off (a replay delivers the same classifications with no
    // RunStart) and every race here would land at the RunDeinit backstop instead.
    host.runStart();
    for (int lap = 1; lap <= spec.laps; ++lap) {
        host.raceLap(RACE1, 10, lap, 90000 + lap * 1000);
    }
    // A penalty is a live race event (cutting, a jump start), so it lands while
    // the race is RUNNING, before the flag. It needs a standing to attach to,
    // so a mid-race classification comes first - one nobody has finished on,
    // else the race is recorded there and the penalty belongs to no race. That
    // is the real ordering: the finish is recorded the moment the field settles.
    if (spec.penaltySeconds > 0) {
        std::vector<ClassRow> midRace = rows;
        for (ClassRow& row : midRace) row.laps = 0;
        host.classify(RACE1, 1000, midRace);
        host.communication(10, 0, /*communication=*/2, spec.penaltySeconds);
    }
    // A classification with the player over the lap count: PluginData marks the
    // rider finished and, with the whole field in, the race is recorded here.
    host.classify(RACE1, 300000, rows);
    host.runDeinit();
    // Leave the track, as the game does between events: without it the next
    // race of the same session type is a continuation of this one (its laps
    // add to this session, and its finish is the one already recorded).
    host.eventDeinit();
}

void winARace(PluginHost& host) { winRace(host, RaceSpec{}); }

}  // namespace

TEST_CASE("achievements: a race win awards tiers, toasts each, persists, and does not re-toast") {
    cleanSaveDir();
    const char* saveWin = kSaveWin;
    const std::string& statsPath = kStatsPath;

    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(saveWin);
        REQUIRE_MESSAGE(host.hasAchievements(), "MXBMRP3_Test_Achievement* not exported (test build?)");

        // Fresh file: nothing earned, nothing granted on load, nothing queued.
        CHECK(host.achievementTier("races") == 0);
        CHECK(host.achievementTier("wins") == 0);
        CHECK(host.achievementTier("nope") == -1);
        CHECK(host.achievementToastsQueued() == 0u);

        winARace(host);

        // Bronze in Racer, Winner, Podium Regular and (no crash all session)
        // Rubber Side Down: four tiers, four toasts, in catalogue order.
        CHECK(host.achievementTier("races") == 1);
        CHECK(host.achievementTier("wins") == 1);
        CHECK(host.achievementTier("podiums") == 1);
        CHECK(host.achievementTier("clean_races") == 1);
        CHECK(host.achievementTier("fastest_laps") == 0);
        CHECK(host.achievementValue("laps") == doctest::Approx(3.0));
        CHECK(host.achievementToastsQueued() == 4u);
        CHECK(host.achievementLastToast() == "Rubber Side Down - Bronze|Finish a race without crashing");

        // On disk, keyed by id, beside the numbers it came from.
        auto j = readStats(statsPath);
        REQUIRE(j.is_object());
        REQUIRE(j.contains("achievements"));
        CHECK(j["achievements"]["unlocked"]["races"].value("tier", 0) == 1);
        CHECK(j["achievements"]["unlocked"]["wins"].value("tier", 0) == 1);
        CHECK_FALSE(j["achievements"]["unlocked"]["races"].contains("unlockedAt"));   // no date is collected
        CHECK_FALSE(j["achievements"]["unlocked"].contains("laps"));   // tier 0 rows are not written
        CHECK(j["global"].value("cleanRaceCount", 0) == 1);
        // The same finish, per track and bike: one entry raced once, and won.
        int races = 0, wins = 0, podiums = 0;
        for (const auto& [key, tb] : j["trackBike"].items()) {
            races += tb.value("races", 0);
            wins += tb.value("wins", 0);
            podiums += tb.value("podiums", 0);
        }
        CHECK(races == 1);
        CHECK(wins == 1);
        CHECK(podiums == 1);
        host.shutdown();
    }

    // Next startup: the tiers are back, and nothing was granted on load (the file
    // already carried them), so no summary toast.
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(saveWin);
        CHECK(host.achievementTier("races") == 1);
        CHECK(host.achievementTier("clean_races") == 1);
        CHECK(host.achievementToastsQueued() == 0u);
        host.shutdown();
    }
}

TEST_CASE("achievements: a pre-achievements stats file is granted silently with one summary toast") {
    cleanSaveDir();
    const char* saveWin = kSaveWin;
    const std::string& statsPath = kStatsPath;

    // A veteran's file as an older build wrote it: numbers, no achievements
    // block, and a personal best from before pbCount existed (so no counter for
    // it). 10 races take Racer to Silver -- two tiers, ONE achievement -- 3 wins
    // are Winner and Podium Regular, and the stored PB is a floor for the count:
    // four achievements, five tiers. The card counts achievements.
    {
        PluginHost seed(dllPath());   // creates <save>\mxbmrp3\ on a clean tree
        REQUIRE(seed.loaded());
        seed.startup(saveWin);
        seed.shutdown();
    }
    ini::writeFile(statsPath,
        "{ \"version\": 1, \"global\": { \"raceCount\": 10, \"firstPositions\": 3 },\n"
        "  \"trackBike\": { \"TestTrack|Test 450\": { \"personalBest\": { \"lapTime\": 90000 } } } }\n");

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    CHECK(host.achievementTier("races") == 2);
    CHECK(host.achievementTier("wins") == 1);
    CHECK(host.achievementTier("podiums") == 1);
    CHECK(host.achievementTier("personal_bests") == 1);
    CHECK(host.achievementValue("personal_bests") == doctest::Approx(1.0));
    CHECK(host.achievementToastsQueued() == 1u);
    CHECK(host.achievementLastToast() == "4 achievements unlocked|See Settings > Achievements");

    // The grant is persisted on the next save like any other tier.
    host.statsSave();
    auto j = readStats(statsPath);
    REQUIRE(j.is_object());
    CHECK(j["achievements"]["unlocked"]["races"].value("tier", 0) == 2);
    CHECK(j["global"].value("pbCount", 0) == 1);   // the backfilled floor is written back
    host.shutdown();
}

TEST_CASE("achievements: Tinkerer fires on a config reload and the widget shows it") {
    cleanSaveDir();
    const char* saveWin = kSaveWin;
    const std::string& statsPath = kStatsPath;

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    CHECK(host.achievementTier("config_reloads") == 0);
    CHECK_FALSE(host.achievementToastShowing());

    host.configReloaded();
    CHECK(host.achievementTier("config_reloads") == 1);
    CHECK(host.achievementValue("config_reloads") == doctest::Approx(1.0));
    CHECK(host.achievementToastsQueued() == 1u);
    CHECK(host.achievementLastToast() == "Tinkerer|Reload the config");   // a one-shot toasts with no metal

    // The widget takes the toast on the next draw and keeps it up (5 s default).
    host.eventInit("TestTrack", "Alice");
    host.session(1, 0, 0);
    host.runInit(1);
    host.draw();
    CHECK(host.achievementToastShowing());

    // A second reload is a count, not a tier: no new toast.
    host.configReloaded();
    CHECK(host.achievementTier("config_reloads") == 1);
    CHECK(host.achievementToastsQueued() == 1u);

    // The counter survives a save/load: two reloads on disk.
    host.runDeinit();
    auto j = readStats(statsPath);
    REQUIRE(j.is_object());
    CHECK(j["achievements"]["counters"].value("configReloads", 0) == 2);
    CHECK(j["achievements"]["unlocked"]["config_reloads"].value("tier", 0) == 1);
    host.shutdown();
}

TEST_CASE("achievements: [Achievements] visible=0 still earns and stores, but queues nothing") {
    cleanSaveDir();
    const char* saveWin = kSaveWin;
    const std::string& iniPath = kIniPath;

    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(saveWin);
        seed.save();
        seed.shutdown();
    }
    // Turn the master off in the file the next startup loads.
    std::string ini = ini::readFile(iniPath);
    REQUIRE(ini.find("[Achievements]") != std::string::npos);
    const size_t section = ini.find("[Achievements]");
    REQUIRE(section != std::string::npos);
    const size_t key = ini.find("visible=1", section);
    REQUIRE(key != std::string::npos);
    ini.replace(key, 9, "visible=0");
    ini::writeFile(iniPath, ini);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    host.configReloaded();
    CHECK(host.achievementTier("config_reloads") >= 1);   // earned regardless
    CHECK(host.achievementToastsQueued() == 0u);          // shown never
    host.session(1, 0, 0);
    host.runInit(1);
    host.draw();
    CHECK_FALSE(host.achievementToastShowing());
    host.shutdown();
}

TEST_CASE("achievements: [Achievements] devScale multiplies every number for a test session, and only lingers while on") {
    cleanSaveDir();
    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(kSaveWin);
        seed.save();
        seed.shutdown();
    }
    // The dev knob, typed in by hand under [Achievements].
    std::string ini = ini::readFile(kIniPath);
    const size_t section = ini.find("[Achievements]\n");
    REQUIRE(section != std::string::npos);
    ini.insert(section + std::string("[Achievements]\n").size(), "devScale=10\n");
    ini::writeFile(kIniPath, ini);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    // Each switch counts as ten, so ten of them earn Profile Hopper (a one-shot
    // at a hundred) and the row reads a hundred. The stored counter is still
    // ten. Tinkerer cannot show this - it is a one-shot at ONE, and a scale has
    // nothing to reach past a bar already cleared by the first event.
    REQUIRE(host.hasExplorationSet());
    host.explorationSet("profileSwitches", 10.0);
    CHECK(host.achievementValue("profile_hopper") == doctest::Approx(100.0));
    CHECK(host.achievementTier("profile_hopper") == 1);
    // Written back while it is on, so an auto-save does not drop it mid-test.
    host.save();
    CHECK(ini::readFile(kIniPath).find("devScale=10") != std::string::npos);
    host.runDeinit();
    auto j = readStats(kStatsPath);
    REQUIRE(j.is_object());
    // The file holds the truth: ten switches, not a hundred. devScale
    // multiplies what the ROW reads, never what is stored.
    CHECK(j["exploration"].value("profileSwitches", 0.0) == doctest::Approx(10.0));
    host.shutdown();
}

// A backflip driven through the real detector, the way fmx_test.cpp does it:
// 100 Hz telemetry on the injectable Fmx clock, 1.5 s airborne at -300 deg/s,
// then a landing held through the grace and the chain window.
TEST_CASE("achievements: a landed backflip feeds the FMX lifetime totals and toasts on chain completion") {
    cleanSaveDir();
    const char* saveWin = kSaveWin;
    const std::string& statsPath = kStatsPath;

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.hasFmx());
    // MX Bikes (the test DLL) has FMX; a game without it would hide these rows,
    // which the tier query reports as an unknown id.
    REQUIRE(host.achievementTier("fmx_backflips") == 0);

    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(1, 0, 480000);
    host.addEntry(10, "Alice");
    host.runInit(1);
    host.runStart();

    long long t = 1'000'000;
    float x = 0.0f;
    auto tick = [&](TelemetryRow r) {
        t += 10'000;
        x += r.speed * 0.01f;
        r.posX = x;
        r.time = t / 1.0e6f;
        host.fmxSetNowUs(t);
        host.telemetryFrame(r);
    };
    auto groundTicks = [&](int n) { for (int i = 0; i < n; ++i) tick(TelemetryRow{}); };
    auto airTicks = [&](int n, float pitchVel) {
        for (int i = 0; i < n; ++i) {
            TelemetryRow r;
            r.frontMaterial = 0; r.rearMaterial = 0;
            r.pitchVel = pitchVel;
            tick(r);
        }
    };

    groundTicks(20);
    airTicks(150, -300.0f);          // the backflip, 1.5 s in the air
    groundTicks(80);                 // land, hold through the grace: banked into the chain
    // Landed but not yet COMPLETE: nothing lifetime, and no TRICK toast. The
    // jump itself is now measured as a flight (height, distance, airtime)
    // whether or not a trick comes off it, so the queue may already hold a card
    // for that - anchor the counts below to it instead of to zero, or every
    // future row that a jump can move breaks this test rather than the thing it
    // guards.
    CHECK(host.achievementValue("fmx_tricks") == doctest::Approx(0.0));
    const unsigned flightCards = host.achievementToastsQueued();

    groundTicks(210);                // the chain window expires: the chain completes
    CHECK(host.achievementValue("fmx_tricks") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_backflips") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_kinds") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_airtime") > 1.0);     // the 1.5 s jump
    CHECK(host.achievementValue("fmx_airtime") < 2.0);     // ...under Hang Time's first tier
    CHECK(host.achievementValue("fmx_points") > 0.0);
    CHECK(host.achievementTier("fmx_backflips") == 1);      // Flipper Bronze
    CHECK(host.achievementTier("fmx_airtime") == 0);
    CHECK(host.achievementToastsQueued() == flightCards + 1);
    CHECK(host.achievementLastToast() == "Flipper - Bronze|Land a backflip (@Lynds)");
    const double flipChain = host.achievementValue("fmx_chain");
    CHECK(flipChain > 0.0);
    CHECK(host.achievementValue("fmx_points") == doctest::Approx(flipChain));

    // A six-second wheelie at 10 m/s: front wheel up, nose 20 degrees past the
    // 15-degree entry threshold, then the front wheel down ends it and the chain
    // runs out. The balance rows read the trick's own duration and distance.
    auto wheelieTicks = [&](int n) {
        for (int i = 0; i < n; ++i) {
            TelemetryRow r;
            r.frontMaterial = 0;
            r.pitch = -20.0f;
            tick(r);
        }
    };
    wheelieTicks(600);
    groundTicks(80);
    groundTicks(210);
    CHECK(host.achievementValue("fmx_tricks") == doctest::Approx(2.0));
    CHECK(host.achievementValue("fmx_kinds") == doctest::Approx(2.0));
    // ~5.5 s of the 6: the detector's own start debounce comes off the front,
    // and the row reads what the detector banked, not the raw hold.
    CHECK(host.achievementValue("fmx_wheelie") > 5.0);
    CHECK(host.achievementValue("fmx_wheelie") < 6.0);
    CHECK(host.achievementValue("fmx_wheelie_km") == doctest::Approx(0.055).epsilon(0.1));
    CHECK(host.achievementTier("fmx_wheelie") == 1);        // Wheelie King Bronze, 5 s
    CHECK(host.achievementValue("fmx_backflips") == doctest::Approx(1.0));
    // The best chain is whichever scored higher; the points are both together.
    const double bestChain = host.achievementValue("fmx_chain");
    CHECK(bestChain >= flipChain);
    CHECK(host.achievementValue("fmx_points") > flipChain);
    CHECK(host.achievementValue("fmx_points") >= bestChain);
    CHECK(host.achievementToastsQueued() == flightCards + 2);
    CHECK(host.achievementLastToast() == "Wheelie King - Bronze|Land a 5.0s wheelie");

    // A frontflip: the same jump the other way round. Its own row, and a third
    // kind for the collector.
    airTicks(150, 300.0f);
    groundTicks(80);
    groundTicks(210);
    CHECK(host.achievementValue("fmx_frontflips") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_backflips") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_tricks") == doctest::Approx(3.0));
    CHECK(host.achievementValue("fmx_kinds") == doctest::Approx(3.0));
    CHECK(host.achievementTier("fmx_frontflips") == 1);   // Somersault Bronze
    // TWO toasts here, not one: this flip takes the best chain past 250 as well
    // (Chain Reaction Bronze). An air trick's duration and distance are the
    // FLIGHT's now rather than the part after it classified, so the air bonus
    // sees the whole jump and a chain scores a little higher than it used to.
    CHECK(host.achievementTier("fmx_chain") == 1);
    CHECK(host.achievementToastsQueued() == flightCards + 4);
    // "- Bronze" in the title, which a one-shot's toast does not carry: the row
    // is a ladder now (1 / 3 / 13 / 25, a quarter of Flipper's), so its first
    // flip earns a metal rather than simply Earned.
    CHECK(host.achievementLastToast() == "Somersault - Bronze|Land a frontflip");

    // The leave-track flush writes the block, by name.
    host.runStop();
    host.runDeinit();
    auto j = readStats(statsPath);
    REQUIRE(j.is_object());
    REQUIRE(j.contains("fmx"));
    CHECK(j["fmx"].value("tricksLanded", 0) == 3);
    CHECK(j["fmx"].value("backflips", 0) == 1);
    CHECK(j["fmx"].value("frontflips", 0) == 1);
    CHECK(j["fmx"]["kinds"].size() == 3u);   // sorted by name
    CHECK(j["fmx"]["kinds"][0].get<std::string>() == "Backflip");
    CHECK(j["fmx"]["kinds"][1].get<std::string>() == "Frontflip");
    CHECK(j["fmx"]["kinds"][2].get<std::string>() == "Wheelie");
    CHECK(j["fmx"].value("longestWheelieSec", 0.0) > 5.0);
    CHECK(j["fmx"].value("bestChainScore", 0) == static_cast<int>(host.achievementValue("fmx_chain")));
    CHECK(j["achievements"]["unlocked"]["fmx_backflips"].value("tier", 0) == 1);
    CHECK(j["achievements"]["unlocked"]["fmx_wheelie"].value("tier", 0) == 1);
    host.shutdown();
}

// The named air tricks each keep a lifetime count of their own: a yaw in the
// air with the nose level is a whip, a roll is a scrub. Both persist by name
// beside the flips. (An oppo or a turn down needs the nose past 55 degrees in world
// space on top of the yaw, which this flat telemetry cannot pose; its count
// rides the same sample field and is pinned by the persistence read below.)
TEST_CASE("achievements: whips and scrubs count by kind, and Somersault is a hidden row") {
    cleanSaveDir();
    // Each host in its own block: two loaded in one scope unload in the wrong
    // order at exit and the process never returns.
    {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    REQUIRE(host.hasFmx());
    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(1, 0, 480000);
    host.addEntry(10, "Alice");
    host.runInit(1);
    host.runStart();

    long long t = 1'000'000;
    float x = 0.0f;
    auto tick = [&](TelemetryRow r) {
        t += 10'000;
        x += r.speed * 0.01f;
        r.posX = x;
        r.time = t / 1.0e6f;
        host.fmxSetNowUs(t);
        host.telemetryFrame(r);
    };
    auto groundTicks = [&](int n) { for (int i = 0; i < n; ++i) tick(TelemetryRow{}); };
    auto airTicks = [&](int n, float yawVel, float rollVel) {
        for (int i = 0; i < n; ++i) {
            TelemetryRow r;
            r.frontMaterial = 0; r.rearMaterial = 0;
            r.yawVel = yawVel; r.rollVel = rollVel;
            tick(r);
        }
    };
    groundTicks(20);
    airTicks(150, 60.0f, 0.0f);      // 90 degrees of yaw, nose level: a whip
    groundTicks(80);
    groundTicks(210);                // the chain completes
    CHECK(host.achievementValue("fmx_whips") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_scrubs") == doctest::Approx(0.0));
    airTicks(150, 0.0f, 60.0f);      // 90 degrees of roll: a scrub
    groundTicks(80);
    groundTicks(210);
    CHECK(host.achievementValue("fmx_scrubs") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_whips") == doctest::Approx(1.0));
    CHECK(host.achievementValue("fmx_tricks") == doctest::Approx(2.0));
    CHECK(host.achievementValue("fmx_kinds") == doctest::Approx(2.0));
    // Bronze asks ten of either; the rows moved, not the tier. No TRICK card is
    // queued - any card here is the flight the jump was (see the backflip case).
    CHECK(host.achievementTier("fmx_whips") == 0);
    CHECK(host.achievementTier("fmx_scrubs") == 0);

    host.runStop();
    host.runDeinit();
    auto j = readStats(kStatsPath);
    REQUIRE(j.is_object());
    REQUIRE(j.contains("fmx"));
    CHECK(j["fmx"].value("whips", 0) == 1);
    CHECK(j["fmx"].value("scrubs", 0) == 1);
    CHECK(j["fmx"].value("oppos", -1) == 0);
    CHECK(j["fmx"].value("turnDowns", -1) == 0);
    host.shutdown();
    }

    // A file carrying the counts loads them back, and Somersault (hidden now)
    // is granted from it without being listed.
    ini::writeFile(kStatsPath,
        "{ \"version\": 1, \"fmx\": { \"tricksLanded\": 3, \"whips\": 12, \"scrubs\": 2, "
        "\"oppos\": 1, \"turnDowns\": 1, \"frontflips\": 1 } }\n");
    {
    PluginHost again(dllPath());
    REQUIRE(again.loaded());
    again.startup(kSaveWin);
    CHECK(again.achievementValue("fmx_whips") == doctest::Approx(12.0));
    CHECK(again.achievementTier("fmx_whips") == 1);      // twelve: Bronze at ten
    CHECK(again.achievementTier("fmx_oppos") == 1);
    CHECK(again.achievementTier("fmx_turn_downs") == 1);
    CHECK(again.achievementTier("fmx_frontflips") == 1);
    again.shutdown();
    }
}

TEST_CASE("achievements: a bike counts once it has been round, not once it is loaded") {
    // SELECTING a bike used to be enough: the per-track-and-bike record is
    // created the moment a context is set, and these rows counted the records.
    // So every bike ever loaded counted as ridden, and every track ever opened
    // counted as visited - which is how a streamer arrived at "apparently I've
    // ridden 328 different tracks". One valid lap is the smallest thing that
    // means you actually rode it, and it is what all three rows want now.
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);

    // Load a bike, ride nothing: no row moves.
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "TestTrack");
    CHECK(host.achievementValue("bikes") == doctest::Approx(0.0));
    CHECK(host.achievementValue("tracks") == doctest::Approx(0.0));
    CHECK(host.achievementValue("bike_classes") == doctest::Approx(0.0));

    // One lap on it, and all three count it.
    auto lapOn = [&](const char* bike, const char* cls) {
        host.eventInit("TestTrack", "Alice", 1600.0f, 2, bike, cls, "TestTrack");
        host.raceEvent("TestTrack");
        host.session(RACE1, 1, 0);
        host.addEntry(10, "Alice", bike);
        host.runInit(RACE1);
        host.raceLap(RACE1, 10, 1, 90000);
        host.runDeinit();
        host.eventDeinit();
    };
    lapOn("Test 450", "MX1");
    CHECK(host.achievementValue("bikes") == doctest::Approx(1.0));
    CHECK(host.achievementValue("tracks") == doctest::Approx(1.0));
    CHECK(host.achievementValue("bike_classes") == doctest::Approx(1.0));

    // A second class, ridden: Class Act's Bronze.
    lapOn("Test 250", "MX2");
    CHECK(host.achievementValue("bike_classes") == doctest::Approx(2.0));
    CHECK(host.achievementTier("bike_classes") == 1);
    CHECK(host.achievementLastToast() == "Class Act - Bronze|Ride bikes from 2 classes (@Aiden)");

    // A third bike in a class already ridden is a bike, not a class.
    lapOn("Test 125", "MX2");
    CHECK(host.achievementValue("bikes") == doctest::Approx(3.0));
    CHECK(host.achievementValue("bike_classes") == doctest::Approx(2.0));
    // ...and all three were on one track, which is still one track.
    CHECK(host.achievementValue("tracks") == doctest::Approx(1.0));
    host.shutdown();
}

TEST_CASE("achievements: rain, a big grid, and distinct tracks and bikes") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);

    // A wet twenty-rider race, three laps, on the first track and bike.
    winRace(host, { .track = "Track A", .bike = "Bike A", .riders = 20, .laps = 3, .conditions = 2 });
    CHECK(host.achievementTier("rain_races") == 1);      // Mudder Bronze
    CHECK(host.achievementTier("big_grids") == 1);       // Crowd Surfer Bronze
    CHECK(host.achievementValue("tracks") == doctest::Approx(1.0));
    CHECK(host.achievementValue("bikes") == doctest::Approx(1.0));

    // A dry two-rider race, two laps, on a second track and bike: the rain and
    // grid counts hold and the distinct counts grow.
    winRace(host, { .track = "Track B", .bike = "Bike B", .riders = 2, .laps = 2 });
    CHECK(host.achievementValue("rain_races") == doctest::Approx(1.0));
    CHECK(host.achievementValue("big_grids") == doctest::Approx(1.0));
    CHECK(host.achievementValue("tracks") == doctest::Approx(2.0));
    CHECK(host.achievementValue("bikes") == doctest::Approx(2.0));
    CHECK(host.achievementValue("races") == doctest::Approx(2.0));

    // The first track on the first bike again: nothing new to count.
    winRace(host, { .track = "Track A", .bike = "Bike A", .riders = 2, .laps = 1 });
    CHECK(host.achievementValue("tracks") == doctest::Approx(2.0));
    CHECK(host.achievementValue("bikes") == doctest::Approx(2.0));

    auto j = readStats(kStatsPath);
    REQUIRE(j.is_object());
    CHECK(j["global"].value("rainRaceCount", 0) == 1);
    CHECK(j["global"].value("bigGridRaceCount", 0) == 1);
    host.shutdown();
}

// The totals behind Shift Happens, Skill Issue and Long Hauler are a cache
// that a gear shift, a crash edge and the odometer bump IN PLACE while it is
// clean (so a shift never walks every record), and a lap dirties for a full
// recompute. Both roads must give the same numbers.
TEST_CASE("achievements: Local Hero is the most laps at one track over its bikes, Loyal one bike's own odometer, Marathon one session's") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);

    // Three laps at A on one bike, two at B, then two more at A on another
    // bike: A's laps add up across its bikes (five), and B's do not join them.
    winRace(host, { .track = "Track A", .bike = "Bike A", .laps = 3 });
    CHECK(host.achievementValue("track_laps") == doctest::Approx(3.0));
    winRace(host, { .track = "Track B", .bike = "Bike B", .laps = 2 });
    CHECK(host.achievementValue("track_laps") == doctest::Approx(3.0));
    winRace(host, { .track = "Track A", .bike = "Bike B", .laps = 2 });
    CHECK(host.achievementValue("track_laps") == doctest::Approx(5.0));
    CHECK(host.achievementValue("laps") == doctest::Approx(7.0));

    // 120 m on each of two bikes (the odometer pattern of the totals case
    // above: 24 frames a quarter second apart at 20 m/s, past the 100 m mark
    // that evaluates the continuous metrics): the longest single odometer is
    // one bike's 120 m, while the distance row has both.
    long long t = 1'000'000;
    for (const char* bike : { "Bike A", "Bike B" }) {
        host.eventInit("Track A", "Alice", 1600.0f, 2, bike, "MX1", "Track A");
        host.raceEvent("Track A");
        host.session(1, 0, 480000);
        host.addEntry(10, "Alice", bike);
        host.runInit(1);
        host.runStart();
        host.statsSetNowUs(t);
        for (int i = 0; i < 24; ++i) {
            t += 250'000;
            host.statsSetNowUs(t);
            host.telemetry(20.0f, 3, t / 1.0e6f);
        }
        host.runDeinit();
        host.eventDeinit();
        t += 10'000'000;
    }
    CHECK(host.achievementValue("bike_km") == doctest::Approx(0.12).epsilon(0.05));
    CHECK(host.achievementValue("distance") == doctest::Approx(0.24).epsilon(0.05));
    // Marathon is the longest SESSION, a max rather than a sum: each event was
    // its own session of 120 m, so it reads one of them, in km, and the stats
    // file keeps it in metres.
    CHECK(host.achievementValue("session_laps") == doctest::Approx(0.12).epsilon(0.05));
    host.statsSave();
    auto j = readStats(kStatsPath);
    REQUIRE(j.is_object());
    CHECK(j["global"].value("maxSessionDistanceM", 0.0) == doctest::Approx(120.0).epsilon(0.05));
    CHECK_FALSE(j["global"].contains("maxSessionLaps"));
    host.shutdown();
}

// The LOAD half of Marathon's distance. The case above only writes the file,
// so a misspelt key on the load side would pass it; this restarts and reads
// it back, then hands the plugin a file from before the switch.
TEST_CASE("achievements: Marathon's distance survives a restart, and a laps-era tier is kept") {
    cleanSaveDir();
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        long long t = 1'000'000;
        host.eventInit("Track A", "Alice", 1600.0f, 2, "Bike A", "MX1", "Track A");
        host.raceEvent("Track A");
        host.session(1, 0, 480000);
        host.addEntry(10, "Alice", "Bike A");
        host.runInit(1);
        host.runStart();
        host.statsSetNowUs(t);
        for (int i = 0; i < 24; ++i) {   // 120 m: the odometer pattern above
            t += 250'000;
            host.statsSetNowUs(t);
            host.telemetry(20.0f, 3, t / 1.0e6f);
        }
        host.runDeinit();
        host.eventDeinit();
        CHECK(host.achievementValue("session_laps") == doctest::Approx(0.12).epsilon(0.05));
        host.statsSave();
        host.shutdown();
    }
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        CHECK(host.achievementValue("session_laps") == doctest::Approx(0.12).epsilon(0.05));
        host.shutdown();
    }

    // A file from before the switch: only the old lap count, and Silver
    // already earned under it. The id is unchanged, so the tier is kept even
    // though 120 m is nowhere near a half marathon.
    auto j = readStats(kStatsPath);
    REQUIRE(j.is_object());
    j["global"].erase("maxSessionDistanceM");
    j["global"]["maxSessionLaps"] = 40;
    j["achievements"]["unlocked"]["session_laps"]["tier"] = 2;
    {
        std::ofstream out(kStatsPath, std::ios::binary | std::ios::trunc);
        out << j.dump(2);
    }
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        CHECK(host.achievementTier("session_laps") == 2);
        CHECK(host.achievementValue("session_laps") == doctest::Approx(0.0));
        host.shutdown();
    }
}

TEST_CASE("achievements: lifetime totals stay exact through clean-cache bumps and a recompute") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "TestTrack");
    host.raceEvent("TestTrack");
    host.session(1, 0, 480000);
    host.addEntry(10, "Alice");
    host.runInit(1);
    host.runStart();

    // 24 frames a quarter second apart at 20 m/s: 120 m, past the 100 m mark,
    // and a gear change on every frame after the first: 23 shifts.
    long long t = 1'000'000;
    host.statsSetNowUs(t);
    for (int i = 0; i < 24; ++i) {
        t += 250'000;
        host.statsSetNowUs(t);
        host.telemetry(20.0f, (i % 2) ? 4 : 3, t / 1.0e6f);
    }
    CHECK(host.achievementValue("gear_shifts") == doctest::Approx(23.0));
    CHECK(host.achievementValue("distance") == doctest::Approx(0.12).epsilon(0.05));
    // One crash edge: the crash flag the stats read is the player's track
    // position (RaceTrackPosition), and a crash held over two frames counts
    // once. Gear stays where the loop left it, so no shift rides along.
    host.raceTrackPosition({ { .num = 10, .trackPos = 0.1f, .crashed = 1 } });
    host.telemetry(20.0f, 4, t / 1.0e6f);
    host.telemetry(20.0f, 4, t / 1.0e6f);
    host.raceTrackPosition({ { .num = 10, .trackPos = 0.1f, .crashed = 0 } });
    host.telemetry(20.0f, 4, t / 1.0e6f);
    CHECK(host.achievementValue("crashes") == doctest::Approx(1.0));

    // A lap dirties the cache; the recompute must land on the same numbers.
    host.raceLap(1, 10, 1, 90000);
    CHECK(host.achievementValue("laps") == doctest::Approx(1.0));
    CHECK(host.achievementValue("gear_shifts") == doctest::Approx(23.0));
    CHECK(host.achievementValue("crashes") == doctest::Approx(1.0));
    CHECK(host.achievementValue("distance") == doctest::Approx(0.12).epsilon(0.05));

    // Clean again: four more shifts (from 4th gear: 3, 4, 3, 4) bump in place.
    for (int i = 0; i < 4; ++i) {
        t += 250'000;
        host.statsSetNowUs(t);
        host.telemetry(20.0f, (i % 2) ? 4 : 3, t / 1.0e6f);
    }
    CHECK(host.achievementValue("gear_shifts") == doctest::Approx(27.0));
    host.runStop();
    host.runDeinit();
    host.shutdown();
}

TEST_CASE("achievements: a toast waits while the hide-all-HUDs hotkey keeps the widget off screen") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    host.eventInit("TestTrack", "Alice");
    host.session(1, 0, 0);
    host.runInit(1);

    host.setHudsEnabled(false);
    host.configReloaded();                         // Tinkerer Bronze, queued
    CHECK(host.achievementToastsQueued() == 1u);
    host.draw();
    CHECK_FALSE(host.achievementToastShowing());   // not taken: its clock has not started

    host.setHudsEnabled(true);
    host.draw();
    CHECK(host.achievementToastShowing());         // shown now, for its full duration
    host.shutdown();
}

// While the player races, a toast waits until the bike stands still
// (hud/toast_hold.h): an achievement card over the track mid-race is the
// failure. It must still come once stopped, and a hotkey's own card must not
// wait at all, since it answers the press.
TEST_CASE("achievements: a toast waits while racing and shows once the bike stands still") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasMotion());
    host.startup(kSaveWin);
    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(RACE1, 5, /*lengthMs=*/0, /*state=*/16);
    host.addEntry(10, "Alice");
    host.runInit(RACE1);
    host.runStart();

    long long t = 1'000'000;
    auto frame = [&](float speedMs) {
        host.setMotionNowUs(t);
        host.telemetry(speedMs, 3, static_cast<float>(t) / 1.0e6f);
        host.drawWithState(0);                     // on track: draw() is the spectate view
        t += 100'000;
    };
    frame(20.0f);
    host.configReloaded();                         // Tinkerer Bronze, queued
    REQUIRE(host.achievementToastsQueued() == 1u);
    for (int i = 0; i < 30; ++i) frame(20.0f);     // 3 s at speed
    CHECK_FALSE(host.achievementToastShowing());

    // A hotkey's card answers the press, so it shows mid-race.
    // (Standings ships off: on posts no card, off again posts "Standings hidden".)
    REQUIRE(host.injectHotkey("standings"));
    frame(20.0f);
    REQUIRE(host.injectHotkey("standings"));
    frame(20.0f);
    CHECK(host.messageShowing() == "Standings hidden");
    CHECK(host.achievementToastsQueued() == 1u);   // the achievement still waits behind it
    for (int i = 0; i < 80; ++i) frame(20.0f);    // the hotkey card runs out
    CHECK(host.messageShowing().empty());
    CHECK_FALSE(host.achievementToastShowing());

    // Stopped, but not yet two seconds: still waiting.
    for (int i = 0; i < 15; ++i) frame(0.0f);
    CHECK_FALSE(host.achievementToastShowing());
    for (int i = 0; i < 10; ++i) frame(0.0f);
    CHECK(host.achievementToastShowing());
    host.runStop();
    host.runDeinit();
    host.shutdown();
}

// Show when stopped holds in every session, practice too (and unticked, the
// next case, a toast shows at once while riding).
TEST_CASE("achievements: practice holds a toast too") {
    cleanSaveDir();
    std::filesystem::create_directories("/tmp/mxbmrp3-tests/achievements/mxbmrp3");
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasMotion());
    host.startup(kSaveWin);
    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    constexpr int PRACTICE = 1;
    host.session(PRACTICE, 0, /*lengthMs=*/480000, /*state=*/16);
    host.addEntry(10, "Alice");
    host.runInit(PRACTICE);
    host.runStart();

    long long t = 1'000'000;
    auto frame = [&](float speedMs) {
        host.setMotionNowUs(t);
        host.telemetry(speedMs, 3, static_cast<float>(t) / 1.0e6f);
        host.drawWithState(0);
        t += 100'000;
    };
    frame(20.0f);
    host.configReloaded();                         // Tinkerer Bronze, queued
    for (int i = 0; i < 30; ++i) frame(20.0f);
    CHECK_FALSE(host.achievementToastShowing());   // riding practice: held
    for (int i = 0; i < 25; ++i) frame(0.0f);
    CHECK(host.achievementToastShowing());         // stopped: shown
    host.runStop();
    host.runDeinit();
    host.shutdown();
}

TEST_CASE("achievements: with Show when stopped off, a toast shows at once while riding") {
    constexpr int PRACTICE = 1;
    long long t = 1'000'000;
    cleanSaveDir();
    std::filesystem::create_directories("/tmp/mxbmrp3-tests/achievements/mxbmrp3");
    ini::writeFile("/tmp/mxbmrp3-tests/achievements/mxbmrp3/mxbmrp3_settings.ini",
                   "[Settings]\nversion=13\n\n[Achievements]\nvisible=1\nshowWhenStopped=0\n");
    PluginHost off(dllPath());
    REQUIRE(off.loaded());
    off.startup(kSaveWin);
    off.eventInit("TestTrack", "Alice");
    off.raceEvent("TestTrack");
    off.session(PRACTICE, 0, /*lengthMs=*/480000, /*state=*/16);
    off.addEntry(10, "Alice");
    off.runInit(PRACTICE);
    off.runStart();
    auto offFrame = [&](float speedMs) {
        off.setMotionNowUs(t);
        off.telemetry(speedMs, 3, static_cast<float>(t) / 1.0e6f);
        off.drawWithState(0);
        t += 100'000;
    };
    offFrame(20.0f);
    off.configReloaded();
    for (int i = 0; i < 3; ++i) offFrame(20.0f);
    CHECK(off.achievementToastShowing());          // box off: shown while riding
    off.runStop();
    off.runDeinit();
    off.shutdown();
}

// The hold ends with the player's race: taking the flag shows a held toast at
// once, still at speed on the cool-down lap. Watching someone else (the
// spectate view) never holds: the player is not riding.
TEST_CASE("achievements: taking the flag shows a held toast, and spectating never holds") {
    for (const bool spectate : {false, true}) {
        CAPTURE(spectate);
        cleanSaveDir();
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        REQUIRE(host.hasMotion());
        host.startup(kSaveWin);
        host.eventInit("TestTrack", "Alice");
        host.raceEvent("TestTrack");
        host.session(RACE1, 2, /*lengthMs=*/0, /*state=*/16);
        host.addEntry(10, "Alice");
        host.runInit(RACE1);
        host.runStart();

        long long t = 1'000'000;
        auto frame = [&](float speedMs) {
            host.setMotionNowUs(t);
            host.telemetry(speedMs, 3, static_cast<float>(t) / 1.0e6f);
            if (spectate) host.draw(); else host.drawWithState(0);
            t += 100'000;
        };
        frame(20.0f);
        host.configReloaded();                     // Tinkerer Bronze, queued
        for (int i = 0; i < 30; ++i) frame(20.0f);
        CHECK(host.achievementToastShowing() == spectate);   // held only while riding
        if (!spectate) {
            host.classify(RACE1, 120000, {ClassRow{10, 0, /*laps=*/2}}, 16, /*flush=*/false);   // the flag
            for (int i = 0; i < 3; ++i) frame(20.0f);
            CHECK(host.achievementToastShowing());             // shown at speed
        }
        host.runStop();
        host.runDeinit();
        host.shutdown();
    }
}

// The session ending ends the hold too: a race over or cancelled while the
// player is still on track and unflagged shows the held toast at speed.
TEST_CASE("achievements: a race over or cancelled shows a held toast") {
    for (const int ended : {512, 2048}) {
        CAPTURE(ended);
        cleanSaveDir();
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        REQUIRE(host.hasMotion());
        host.startup(kSaveWin);
        host.eventInit("TestTrack", "Alice");
        host.raceEvent("TestTrack");
        host.session(RACE1, 5, /*lengthMs=*/0, /*state=*/16);
        host.addEntry(10, "Alice");
        host.runInit(RACE1);
        host.runStart();

        long long t = 1'000'000;
        auto frame = [&](float speedMs) {
            host.setMotionNowUs(t);
            host.telemetry(speedMs, 3, static_cast<float>(t) / 1.0e6f);
            host.drawWithState(0);
            t += 100'000;
        };
        frame(20.0f);
        host.configReloaded();                     // Tinkerer Bronze, queued
        for (int i = 0; i < 30; ++i) frame(20.0f);
        CHECK_FALSE(host.achievementToastShowing());
        host.session(RACE1, 5, /*lengthMs=*/0, ended);
        for (int i = 0; i < 3; ++i) frame(20.0f);
        CHECK(host.achievementToastShowing());     // shown at speed
        host.runStop();
        host.runDeinit();
        host.shutdown();
    }
}

// At the gate (PRE_START) a stand never releases: a toast let out there would
// still be up when the gate drops. It waits for the first stop after the drop.
TEST_CASE("achievements: a toast posted at the gate waits through the start") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasMotion());
    host.startup(kSaveWin);
    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(RACE1, 5, /*lengthMs=*/0, /*state=*/256);   // pre-start: at the gate
    host.addEntry(10, "Alice");
    host.runInit(RACE1);
    host.runStart();

    long long t = 1'000'000;
    auto frame = [&](float speedMs) {
        host.setMotionNowUs(t);
        host.telemetry(speedMs, 3, static_cast<float>(t) / 1.0e6f);
        host.drawWithState(0);
        t += 100'000;
    };
    frame(0.0f);
    host.configReloaded();                         // Tinkerer Bronze, queued
    REQUIRE(host.achievementToastsQueued() == 1u);
    for (int i = 0; i < 50; ++i) frame(0.0f);      // 5 s standing at the gate
    CHECK_FALSE(host.achievementToastShowing());

    host.session(RACE1, 5, /*lengthMs=*/0, /*state=*/16);    // the gate drops
    for (int i = 0; i < 30; ++i) frame(20.0f);
    CHECK_FALSE(host.achievementToastShowing());
    for (int i = 0; i < 25; ++i) frame(0.0f);      // first stop
    CHECK(host.achievementToastShowing());
    host.runStop();
    host.runDeinit();
    host.shutdown();
}

TEST_CASE("achievements: Clean Sheet is the best penalty-free run, Leap Forward a PB beaten by a second") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);

    // Three clean finishes: a run of three, and the row reads it.
    winRace(host, RaceSpec{});
    winRace(host, RaceSpec{});
    winRace(host, RaceSpec{});
    CHECK(host.achievementValue("penalty_free") == doctest::Approx(3.0));
    // A finish with a penalty ends the run; the best stays at three and the
    // penalty itself feeds Rule Bender.
    winRace(host, { .penaltySeconds = 5 });
    CHECK(host.achievementValue("penalty_free") == doctest::Approx(3.0));
    CHECK(host.achievementValue("penalties") == doctest::Approx(1.0));
    // A clean finish starts a new run of one; the best is still three.
    winRace(host, RaceSpec{});
    CHECK(host.achievementValue("penalty_free") == doctest::Approx(3.0));
    {
        auto j = readStats(kStatsPath);
        REQUIRE(j.is_object());
        CHECK(j["global"].value("penaltyFreeStreak", 0) == 1);
        CHECK(j["global"].value("bestPenaltyFreeStreak", 0) == 3);
    }

    // PBs: the game flags a lap as a personal best (best=1) and the plugin
    // stores it. The first lap sets one (Personal Best), a lap 0.4 s quicker
    // beats it but is no leap, a lap 1.2 s quicker than THAT is one.
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "TestTrack");
    host.raceEvent("TestTrack");
    host.session(1, 0, 480000);
    host.addEntry(10, "Alice");
    host.runInit(1);
    host.raceLap(1, 10, 1, 95000, /*best=*/1);
    host.raceLap(1, 10, 2, 94600, /*best=*/1);
    CHECK(host.achievementValue("personal_bests") == doctest::Approx(2.0));   // both laps were PBs
    CHECK(host.achievementValue("pb_leaps") == doctest::Approx(0.0));
    host.raceLap(1, 10, 3, 93400, /*best=*/1);
    CHECK(host.achievementValue("pb_leaps") == doctest::Approx(1.0));
    CHECK(host.achievementTier("pb_leaps") == 1);
    host.runDeinit();
    {
        auto j = readStats(kStatsPath);
        REQUIRE(j.is_object());
        CHECK(j["global"].value("pbLeaps", 0) == 1);
    }
    host.shutdown();
}

TEST_CASE("achievements: Iron Butt reads the longest DAY from the file and keeps it") {
    cleanSaveDir();
    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(kSaveWin);
        seed.shutdown();
    }
    // Ninety minutes in a day, as a previous run recorded it. The row moved off
    // the per-SESSION figure precisely because a session ends at a crash, a pit
    // visit or a track exit - so the marathon it means to reward was the thing
    // most likely to reset it.
    ini::writeFile(kStatsPath,
        "{ \"version\": 1, \"exploration\": { \"dayRideHours\": 1.5 } }\n");

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    CHECK(host.achievementValue("session_time") == doctest::Approx(1.5));
    CHECK(host.achievementTier("session_time") == 1);   // Iron Butt Bronze, one hour
    // A short ride now does not lower the record: the row is a high-water mark.
    host.eventInit("TestTrack", "Alice");
    host.session(1, 0, 480000);
    host.runInit(1);
    for (int s = 0; s < 30; ++s) {
        host.explorationTick(/*spectating=*/false, /*rumbleLive=*/false, /*onTrack=*/true, 60, 0);
    }
    CHECK(host.achievementValue("session_time") == doctest::Approx(1.5));
    host.runDeinit();
    auto j = readStats(kStatsPath);
    REQUIRE(j.is_object());
    CHECK(j["exploration"].value("dayRideHours", 0.0) == doctest::Approx(1.5));
    host.shutdown();
}

TEST_CASE("achievements: halfway to Gold and Platinum gets one milestone toast, once, not on load") {
    cleanSaveDir();
    // Regular: 7, 30, 100, 365. Silver at thirty; halfway to Gold at
    // sixty-five. Driven by setting the signal outright, because the machinery
    // under test is what the manager does with a value once it moves - the feed
    // itself is exploration_test's business, and no cheap event hook drives a
    // four-tier row.
    //
    // This was Profile Hopper until the mxbmrp3 page went all-one-shot: a row
    // on that page cannot demonstrate a halfway card any more, because it has
    // no Gold to be halfway to. Regular is a four-tier Exploration row that
    // survives that change, which is the only property this case needs.
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        REQUIRE(host.hasExplorationSet());
        host.explorationSet("daysUsed", 7.0);                 // Bronze
        host.explorationSet("daysUsed", 30.0);                // Silver
        host.explorationSet("daysUsed", 64.0);                // just under the midpoint
        CHECK(host.achievementTier("regular") == 2);
        const unsigned before = host.achievementToastsQueued();   // Bronze, Silver
        CHECK(before == 2u);
        host.explorationSet("daysUsed", 65.0);                // the midpoint
        CHECK(host.achievementToastsQueued() == before + 1);
        CHECK(host.achievementLastToast() == "Regular - halfway to Gold|65 / 100");
        host.explorationSet("daysUsed", 66.0);                // no repeat
        CHECK(host.achievementToastsQueued() == before + 1);
        host.statsSave();
        auto j = readStats(kStatsPath);
        REQUIRE(j.is_object());
        CHECK(j["achievements"]["unlocked"]["regular"].value("halfway", 0) == 3);
        host.shutdown();
    }
    // The next startup finds a rider past the midpoint and says nothing; the
    // next move does not repeat it either.
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        CHECK(host.achievementToastsQueued() == 0u);
        host.explorationSet("daysUsed", 70.0);
        CHECK(host.achievementToastsQueued() == 0u);
        host.shutdown();
    }
    // No halfway card on the way to Bronze or Silver: twenty from a fresh file
    // is past half of thirty, and only Bronze is toasted.
    cleanSaveDir();
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        REQUIRE(host.hasExplorationSet());
        host.explorationSet("daysUsed", 20.0);
        CHECK(host.achievementToastsQueued() == 1u);
        CHECK(host.achievementLastToast() == "Regular - Bronze|Show up on 7 different days");
        host.shutdown();
    }
}

TEST_CASE("achievements: a stored tier above a row's own count is clamped to the row") {
    // A row cut down to a one-shot (Rage Quit was, mid-development) leaves a
    // stored 4 behind; evaluate() only raises, so the load is the one place to
    // pull it back, else the row's tag reads Platinum on a row whose only tier
    // is Earned.
    //
    // The earned-units check below used to corroborate that by reading 1
    // instead of 4. Rage Quit is a MISFORTUNE row now, so it counts toward no
    // summary at all and that figure reads 0 whatever the clamp did - which
    // makes it a check on the exclusion rather than on the clamp. Both are
    // worth having, so both are here, each saying which it is.
    cleanSaveDir();
    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(kSaveWin);
        seed.shutdown();
    }
    ini::writeFile(kStatsPath,
        "{ \"version\": 1, \"achievements\": { \"unlocked\": { \"rage_quit\": { \"tier\": 4, \"halfway\": 4 } } } }\n");
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    CHECK(host.achievementTier("rage_quit") == 1);   // the clamp
    CHECK(host.achievementUnits().first == 0);       // and a misfortune is not progress
    host.shutdown();
}

// ONE SET BEHIND BOTH FIGURES. The tab counts achievements over the counted
// rows; the analytics ach_pct counts TIERS, and used to count them over every
// non-hidden row - so the plugin's own pages and the Tinkering rows sat in a
// completion figure the tab said they were outside of, and the two numbers told
// different stories about the same install. The resolution differs on purpose,
// the set may not.
TEST_CASE("achievements: the tier figure counts the same rows the tab does") {
    cleanSaveDir();
    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(kSaveWin);
        seed.shutdown();
    }
    // A row from each page that is listed but does not count: the plugin's own
    // and the Tinkering one. Both are ordinary rows a player can see.
    ini::writeFile(kStatsPath,
        "{ \"version\": 1, \"achievements\": { \"unlocked\": {"
        " \"grand_tour\": { \"tier\": 1, \"halfway\": 0 },"
        " \"decorator\": { \"tier\": 1, \"halfway\": 0 } } } }\n");
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    REQUIRE(host.achievementTier("grand_tour") == 1);
    REQUIRE(host.achievementTier("decorator") == 1);
    // Earned by the tab (rows) and by the analytics (tiers): both say none.
    CHECK(host.achievementRows().first == 0);
    CHECK(host.achievementUnits().first == 0);
    // They are not lost, they are the "(+n)" beside the percentage.
    CHECK(host.achievementBonus() == 2);
    host.shutdown();
}

TEST_CASE("achievements: a click on a toast opens the menu on the Achievements tab and ends the card") {
    cleanSaveDir();
    {
        PluginHost seed(dllPath());   // creates <save>\mxbmrp3\ on a clean tree
        REQUIRE(seed.loaded());
        seed.startup(kSaveWin);
        seed.shutdown();
    }
    // A pre-achievements file: the one row it grants (Racer, ten races) is
    // queued on load as its own card, and the widget takes it on the first draw.
    ini::writeFile(kStatsPath, "{ \"version\": 1, \"global\": { \"raceCount\": 10 } }\n");
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    REQUIRE_MESSAGE((host.hasInjectedMouse() && host.hasScreenEdges()), "build without the hooks");
    host.draw();
    REQUIRE(host.achievementToastShowing());
    REQUIRE_FALSE(host.settingsVisible());
    const PluginHost::ScreenEdges e = host.hudScreenEdges("achievement_widget");
    REQUIRE(e.r > e.l);
    host.clickAt(static_cast<float>(e.l + e.r) * 0.5e-6f, static_cast<float>(e.t + e.b) * 0.5e-6f);
    CHECK(host.settingsVisible());
    CHECK(host.activeTab() == "Achievements");
    CHECK_FALSE(host.achievementToastShowing());
    CHECK(host.achievementLastToast() == "Racer - Silver|Finish 10 races");
    // The list comes to rest on the card's row, read by the GROUP at the
    // list's top rather than by an offset: pinning an absolute position here
    // makes every future row addition a failure in this test instead of in
    // the thing it guards.
    const PluginHost::ScrollView card = host.settingsScroll(2);
    REQUIRE(card.laidOut);
    CHECK(card.topGroup == "Racing");

    // A row's toast scrolls to that row wherever the list was left: move on
    // past it first, then earn Tinkerer (the Tinkering group).
    host.stepScroll(2, 4);
    CHECK(host.settingsScroll(2).target > card.target);
    host.showSettings(false);
    host.injectMouse(false);
    // The menu's clicks counted the default setup as they happened (Tyre
    // Kicker's first tier, say), and those cards come first: click each away
    // so the next card up is Tinkerer's.
    for (int guard = 0; guard < 8; ++guard) {
        host.draw();
        if (!host.achievementToastShowing()) break;
        const PluginHost::ScreenEdges c = host.hudScreenEdges("achievement_widget");
        host.clickAt(static_cast<float>(c.l + c.r) * 0.5e-6f, static_cast<float>(c.t + c.b) * 0.5e-6f);
        host.injectMouse(false);
        host.showSettings(false);
    }
    host.configReloaded();
    host.draw();
    REQUIRE(host.achievementToastShowing());
    const PluginHost::ScreenEdges t = host.hudScreenEdges("achievement_widget");
    host.clickAt(static_cast<float>(t.l + t.r) * 0.5e-6f, static_cast<float>(t.t + t.b) * 0.5e-6f);
    CHECK(host.settingsVisible());
    host.draw();                                          // the menu lays its list out
    const PluginHost::ScrollView tinker = host.settingsScroll(2);
    CHECK(tinker.target > card.target);
    // Tinkering sits near the list's foot, and the list fills to the footer:
    // it rests at the top unless the list has run out of rows to bring it
    // there, in which case the list rests at its end with it in view.
    const bool atEnd = tinker.target >= tinker.maxRest - 1e-3f;
    CHECK((tinker.topGroup == "Tinkering" || atEnd));
    host.injectMouse(false);
    host.shutdown();
}

TEST_CASE("achievements: the toast defaults to the right corner above Speed and Gear, and grows leftward") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    REQUIRE_MESSAGE(host.hasScreenEdges(), "build without the hook");
    host.eventInit("TestTrack", "Alice");
    host.session(1, 0, 0);
    host.runInit(1);

    // One grid cell, in the hook's 1e6 fixed point; the widgets are laid out on
    // whole cells, so this is the unit their gaps are measured in.
    const int cellW = 5500, cellH = 11000;   // 0.02 * 0.275, 0.02 * 1.1 / 2
    const PluginHost::ScreenEdges speed = host.hudScreenEdges("speed_widget");
    const PluginHost::ScreenEdges gear  = host.hudScreenEdges("gear_widget");
    REQUIRE(speed.r > speed.l);
    REQUIRE(gear.r > gear.l);

    host.configReloaded();   // Tinkerer - Bronze | Reload the config
    host.draw();
    REQUIRE(host.achievementToastShowing());
    const PluginHost::ScreenEdges a = host.hudScreenEdges("achievement_widget");
    REQUIRE(a.r > a.l);
    // Right edge on Speed's, on screen; the bottom one cell above the widget row,
    // never over either of them.
    CHECK(std::abs(a.r - speed.r) <= 2);
    CHECK(a.r <= 1000000);
    CHECK(a.b <= speed.t - cellH + 2);
    CHECK(a.b <= gear.t - cellH + 2);
    CHECK(a.b > speed.t - 2 * cellH);   // and not floating: within a cell of the gap

    // A wider toast keeps the right edge and grows LEFT: Profile Hopper's
    // line ("Switch profiles 100 times") is longer than Tinkerer's
    // ("Reload the config"). The card up is ended by its click (which opens the
    // menu), so the next queued one is taken.
    if (host.hasInjectedMouse() && host.hasExplorationSet()) {
        host.clickAt(static_cast<float>(a.l + a.r) * 0.5e-6f, static_cast<float>(a.t + a.b) * 0.5e-6f);
        host.injectMouse(false);
        REQUIRE_FALSE(host.achievementToastShowing());
        host.explorationSet("profileSwitches", 100.0);
        CHECK(host.achievementTier("profile_hopper") == 1);
        host.draw();
        REQUIRE(host.achievementToastShowing());
        const PluginHost::ScreenEdges b = host.hudScreenEdges("achievement_widget");
        CHECK(std::abs(b.r - a.r) <= 2);
        CHECK(b.l < a.l - cellW);
        CHECK(b.t == a.t);
        CHECK(b.b == a.b);
    }
    host.shutdown();
}

TEST_CASE("achievements: a hidden row is the (+n), not a total it is not in") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    const auto fresh = host.achievementUnits();
    const auto freshRows = host.achievementRows();
    CHECK(fresh.first == 0);
    CHECK(fresh.second > 0);
    CHECK(host.achievementBonus() == 0);
    // Night Owl is hidden: a session at three in the morning earns it, and
    // NEITHER figure moves - it is reported as the bonus instead. This used to
    // count in the earned half of a total it was not in, so the tab read past
    // 100% ("50 / 45"); the overshoot was meant as the reward for finding a
    // secret and read as a counting fault instead.
    host.setLocalTime(2026, 6, 16, 3);
    host.eventInit("TestTrack", "Alice");
    host.session(1, 0, 480000);
    host.runInit(1);
    CHECK(host.achievementTier("night_owl") == 1);
    const auto after = host.achievementUnits();
    CHECK(after.first == fresh.first);              // tiers: unmoved
    CHECK(after.second == fresh.second);
    const auto rows = host.achievementRows();
    CHECK(rows.first == freshRows.first);           // achievements: unmoved
    CHECK(rows.second == freshRows.second);
    CHECK(rows.second < after.second);              // achievements, not tiers
    // ...and it is here instead, which is what the tab draws as "(+1)".
    CHECK(host.achievementBonus() == 1);
    host.runDeinit();
    host.shutdown();
}

TEST_CASE("achievements: a misfortune moves neither half of the summary") {
    // THE OTHER UNLISTED GROUP, and the one place it parts company with Hidden.
    // Both are out of the TOTAL. A hidden row's earned tier still counts, on
    // top, so finding a secret pushes the figure past 100% - the case above
    // pins that. A Misfortune row counts nowhere: crashing ninety-nine times
    // is not progress, and a figure it could move would let a bad session
    // flatter the same number a good one moves.
    //
    // Driven through Rule Bender, which needs no crash state, so this reads the
    // same on every game that runs the suite. Its bar is a hundred penalties,
    // and a communication each is the cheapest way to the row -- five seconds
    // apiece leaves Time Served (ten minutes) short, so the "(+n)" below is
    // this row alone.
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    const auto fresh = host.achievementUnits();
    const auto freshRows = host.achievementRows();

    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(RACE1, 2, 0, 16, 0);
    host.addEntry(10, "Alice");
    host.runInit(RACE1);
    std::vector<ClassRow> mid;
    mid.push_back({ .num = 10, .best = 90000, .laps = 0, .gap = 0 });
    host.classify(RACE1, 1000, mid);
    for (int i = 0; i < 100; ++i) host.communication(10, 0, /*communication=*/2, /*seconds=*/5);

    // Earned, shown, toasted - and invisible to every summary figure.
    CHECK(host.achievementValue("penalties") == doctest::Approx(100.0));
    CHECK(host.achievementTier("penalties") == 1);
    const auto after = host.achievementUnits();
    const auto afterRows = host.achievementRows();
    CHECK(after.first == fresh.first);
    CHECK(after.second == fresh.second);
    CHECK(afterRows.first == freshRows.first);
    CHECK(afterRows.second == freshRows.second);
    // It is in the "(+n)" though - out of the percentage, not out of sight.
    CHECK(host.achievementBonus() == 1);

    host.runDeinit();
    host.shutdown();
}

// A SWEEP'S NUMBER IS THE OTHER ROWS' TIERS, so every row it counts has to have
// been evaluated before it. evaluate() walked the catalogue once in order, and
// four counted rows sit AFTER the Completion block - so finishing the ladder on
// one of those four left the Sweep, and with it the Prestige button, waiting for
// whatever moved a number next. `steady_hands` is one of the four.
TEST_CASE("achievements: a Sweep sees the row that finishes the ladder, in the same pass") {
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    REQUIRE(host.hasAchForceTiers());
    REQUIRE(host.hasExplorationSet());

    // A ladder one row short of finished. Forced straight into the states, which
    // is the only part of this a test may fake: the row left out has to arrive
    // through the real evaluation or there is nothing here to test.
    host.achievementForceTiers(4, "steady_hands");
    REQUIRE(host.achievementTier("steady_hands") == 0);
    REQUIRE(host.achievementTier("all_platinum") == 0);

    // ...and it arrives. ONE evaluation: half an hour without crashing is all
    // that row has, and every Sweep has to see it before it is asked.
    host.explorationSet("steadyHands", 1800.0);
    CHECK(host.achievementTier("steady_hands") == 1);
    CHECK(host.achievementTier("all_bronze") == 1);
    CHECK(host.achievementTier("all_silver") == 1);
    CHECK(host.achievementTier("all_gold") == 1);
    CHECK(host.achievementTier("all_platinum") == 1);

    host.shutdown();
}

TEST_CASE("achievements: a race whose field never settles is recorded at the game's Race Over, at the flag") {
    // A player in the video finished, won, and saw nothing until the server went
    // back to practice. The classification-time record waits for every rider
    // still marked Racing to get a finish time, and a rider who quit without ever
    // being dropped from the classification never gets one - so the race landed
    // only at RunDeinit, in the menus, where no Draw can show a toast. The game's
    // RACE_OVER session state says nobody else is going to finish; that is when
    // the record must land, with the player still on track to see it.
    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    REQUIRE(host.hasAchievements());

    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/3, /*lengthMs=*/0);
    host.addEntry(10, "Alice");
    host.addEntry(21, "Rider 21");
    host.addEntry(22, "Ghost 22");                // will still read Racing at the end, never finishing
    host.runInit(RACE1);
    host.runStart();                              // out on track, as the flag path requires
    for (int lap = 1; lap <= 3; ++lap) host.raceLap(RACE1, 10, lap, 90000 + lap * 1000);

    // The flag for Alice and Rider 21; Ghost 22 is a lap down and still Racing.
    host.classify(RACE1, 300000, {
        { .num = 10, .best = 90000, .laps = 3, .gap = 0 },
        { .num = 21, .best = 91000, .laps = 3, .gap = 1500 },
        { .num = 22, .best = 95000, .laps = 2, .gap = 30000 },
    });
    CHECK(host.achievementTier("races") == 0);    // the field has not settled: not recorded yet
    CHECK(host.achievementTier("wins") == 0);

    // The game calls it: Race Over. Ghost 22 is never going to cross.
    host.raceSessionState(RACE1, 512 /* RACE_OVER */);
    CHECK(host.achievementTier("races") == 1);
    CHECK(host.achievementTier("wins") == 1);
    CHECK(host.achievementToastsQueued() >= 2u);

    // Leaving the track afterwards records nothing twice.
    host.runDeinit();
    host.eventDeinit();
    CHECK(host.achievementValue("races") == doctest::Approx(1.0));
    CHECK(host.achievementValue("wins") == doctest::Approx(1.0));
    host.shutdown();
}

TEST_CASE("achievements: Seat Time crosses a tier mid-session, on track, within the minute") {
    // The hours row reads the RUNNING session into its total, but an evaluation
    // only ran when some other stat moved (a lap, a kilometre, a crash) or at the
    // session's end - so a lifetime milestone crossed while free riding could
    // wait for the next track load to toast. The once-a-second tick now forces a
    // re-evaluation every minute on track. Seeded 1.5 s short of ten hours, a
    // session of a couple of seconds carries the row over, and the sixtieth tick
    // is what surfaces it.
    cleanSaveDir();
    const char* saveWin = kSaveWin;
    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(saveWin);
        seed.shutdown();
    }
    ini::writeFile(kStatsPath,
        "{ \"version\": 1,\n"
        "  \"trackBike\": { \"TestTrack|Test 450\": { \"totalTimeOnTrackMs\": 35998500 } } }\n");

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE(host.hasAchievements());
    CHECK(host.achievementTier("ride_time") == 0);                      // 9:59:58.5 on file
    CHECK(host.achievementValue("ride_time") == doctest::Approx(9.9996).epsilon(0.001));

    constexpr int PRACTICE = 1;
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "TestTrack");   // the stats key is trackId|bike
    host.raceEvent("TestTrack");
    host.session(PRACTICE, 0, 480000);
    host.addEntry(10, "Alice");
    host.runInit(PRACTICE);
    host.runStart();
    Sleep(2000);                                                        // the session runs past the hour mark
    CHECK(host.achievementTier("ride_time") == 0);                      // nothing has asked yet

    // Parked ticks (not moving, no frames, nothing spectated): none of the
    // signals move, so nothing but the minute itself can trigger an evaluation.
    // A riding tick would move Steady Hands and evaluate every second anyway.
    for (int s = 0; s < 59; ++s) {
        host.explorationTick(false, false, /*onTrack=*/true, /*frames=*/0, 0, /*moving=*/false);
    }
    CHECK(host.achievementTier("ride_time") == 0);                      // not until the minute is up
    host.explorationTick(false, false, true, 0, 0, false);
    CHECK(host.achievementTier("ride_time") == 1);                      // Seat Time Bronze, on track
    CHECK(host.achievementValue("ride_time") >= 10.0);

    // Leaving the track books the same session into the file: no second count.
    host.runStop();
    host.runDeinit();
    auto j = readStats(kStatsPath);
    REQUIRE(j.is_object());
    const auto total = j["trackBike"]["TestTrack|Test 450"].value("totalTimeOnTrackMs", 0LL);
    CHECK(total >= 36000000LL);
    CHECK(total < 36000000LL + 60000LL);
    CHECK(j["achievements"]["unlocked"]["ride_time"].value("tier", 0) == 1);
    host.shutdown();
}

// The tab's Texture row (a theme, when the widget has no texture variants) was
// never written to [Achievements], so the choice was lost on restart and the
// tab's Reset (which replays that section) could not restore it.
TEST_CASE("achievements: the toast widget's theme survives a save and reload") {
    cleanSaveDir();
    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(kSaveWin);
        seed.save();
        seed.shutdown();
    }
    std::string ini = ini::readFile(kIniPath);
    const size_t section = ini.find("[Achievements]\n");
    REQUIRE(section != std::string::npos);
    const size_t key = ini.find("hudTheme=", section);
    REQUIRE_MESSAGE(key != std::string::npos, "[Achievements] does not write hudTheme");
    ini.replace(key, std::string("hudTheme=").size(), "hudTheme=none");
    ini::writeFile(kIniPath, ini);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    host.save();
    const std::string saved = ini::readFile(kIniPath);
    const size_t s2 = saved.find("[Achievements]\n");
    REQUIRE(s2 != std::string::npos);
    CHECK(saved.find("hudTheme=none", s2) < saved.find("\n[", s2 + 1));
    host.shutdown();
}

TEST_CASE("achievements: the shipped setup earns neither Keymaster nor Interior Decorator") {
    cleanSaveDir();
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        REQUIRE(host.save());   // a settings save observes the setup
        CHECK(host.achievementTier("keymaster") == 0);
        CHECK(host.achievementTier("decorator") == 0);
        host.shutdown();
    }
    cleanSaveDir();
    REQUIRE(ini::writeFile(kIniPath, "[Hotkeys]\nmap_key=77\n[StandingsHud]\ntheme=none\n"));
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        REQUIRE(host.save());
        CHECK(host.achievementTier("keymaster") == 1);
        CHECK(host.achievementTier("decorator") == 1);
        host.shutdown();
    }
}

namespace {

// EventLogType::Achievement (append-only enum, core/event_log_types.h); the
// HTTP snapshot emits the raw integer.
constexpr int ACHIEVEMENT_EVENT_TYPE = 21;

std::vector<std::string> achievementEvents(PluginHost& host) {
    std::vector<std::string> out;
    const nlohmann::json d = host.snapshot();
    for (const auto& e : d.value("events", nlohmann::json::array()))
        if (e.value("type", -1) == ACHIEVEMENT_EVENT_TYPE) out.push_back(e.value("message", std::string()));
    return out;
}

}  // namespace

TEST_CASE("achievements: a live earn is logged in the Event Log as its toast's title, nothing else is") {
    // Load-time grant: four achievements from an older file, one summary
    // toast, and no log row -- the log is what happened on track, not a backlog.
    cleanSaveDir();
    {
        PluginHost seed(dllPath());
        REQUIRE(seed.loaded());
        seed.startup(kSaveWin);
        seed.shutdown();
    }
    ini::writeFile(kStatsPath, "{ \"version\": 1, \"global\": { \"raceCount\": 10, \"firstPositions\": 3 } }\n");
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(kSaveWin);
        CHECK(host.achievementToastsQueued() == 1u);
        CHECK(host.achievementTier("races") == 2);
        // Read the log itself, not /api/state: no event has happened yet to
        // rebuild the snapshot, so its events list would be empty either way.
        int shape = 0, tier = -1;
        CHECK_FALSE(host.eventLogAchievementIcon("Racer - Silver", shape, tier));
        CHECK_FALSE(host.eventLogAchievementIcon("Racer - Bronze", shape, tier));
        CHECK_FALSE(host.eventLogAchievementIcon("Winner - Bronze", shape, tier));
        host.shutdown();
    }

    cleanSaveDir();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSaveWin);
    REQUIRE(host.hasExplorationSet());
    host.eventInit("TestTrack", "Alice");
    host.session(1, 0, 0);

    // A one-shot: the title alone, as its toast reads. Its repeat is a count.
    host.configReloaded();
    CHECK(achievementEvents(host) == std::vector<std::string>{ "Tinkerer" });
    host.configReloaded();
    CHECK(achievementEvents(host).size() == 1u);

    // A tier: "Title - Tier", one row per tier earned live. The halfway card
    // on the way to Gold is a toast, not a log row.
    host.explorationSet("daysUsed", 7.0);
    host.explorationSet("daysUsed", 30.0);
    const unsigned toasts = host.achievementToastsQueued();
    host.explorationSet("daysUsed", 65.0);
    CHECK(host.achievementToastsQueued() == toasts + 1);   // the halfway card
    CHECK(achievementEvents(host) ==
          std::vector<std::string>{ "Tinkerer", "Regular - Bronze", "Regular - Silver" });

    // Each row wears its toast's colours: the tier whose metal its icon is
    // drawn in, none for a one-shot (the toast's plain colour). The icon SHAPE
    // is not asserted: the harness stages no icons/ set, so every name resolves
    // to 0 here; companion_demo.sh shows the real glyphs.
    int shape = 0, tier = -1;
    REQUIRE(host.eventLogAchievementIcon("Tinkerer", shape, tier));
    CHECK(tier == 0);
    REQUIRE(host.eventLogAchievementIcon("Regular - Silver", shape, tier));
    CHECK(tier == 2);
    host.shutdown();
}

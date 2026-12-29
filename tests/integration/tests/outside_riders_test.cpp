// ============================================================================
// tests/integration/tests/outside_riders_test.cpp
// ANOTHER PLUGIN'S RIDERS JOIN THE GAME'S FIELD THROUGH THE FORMAT WE OWN
// (sdk/mxbmrp3_outside_riders.h), WHILE THE GAME'S FIELD IS THE PLAYER ALONE,
// AND NEVER COUNT FOR THE PLAYER'S RECORDS.
//
// MXBMRP3_Test_OutsideRiders stands a block (harness/outside_block.h) in for
// the shared memory, so these cases drive the reader
// (core/outside_riders_reader.h) and the merge through the real DLL. Pins:
//   - a solo race with a block: the Standings shows one field - the writer's
//     order, the player once on the place the writer gives, the writer's gap;
//     drawn like the game's riders; the overlay snapshot marks them "outside"; none of
//     them can be spectated;
//   - a real second rider in the game's field takes them out again, and so
//     does a heartbeat standing 1.5 s while the player rides (paused, the
//     field holds);
//   - the event ring: an outside rider's lap lands in its lap log, a lap
//     record for the PLAYER's number is ignored (the game owns those);
//   - a block caught mid-write (fieldSeq odd) is not read;
//   - the real OS path: a block under the process's name is read;
//   - their track positions go to the Map with the game's, and leave with
//     them; a crashed one is not a hazard;
//   - THE SINK GATE: the same race with and without a block counts the same
//     laps, and with one it counts no race, win or podium; a writer with no
//     race on (classification count 0) changes nothing.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"
#include "nlohmann/json.hpp"
#include "outside_block.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr int RACE1 = 6;
constexpr int PLAYER = 23;

const char* kSave = "Z:\\tmp\\mxbmrp3-tests\\outside_riders\\";
const std::string kStatsPath = "Z:\\tmp\\mxbmrp3-tests\\outside_riders\\mxbmrp3\\mxbmrp3_stats.json";

// Four riders of the writer's own and the player 3rd, gaps to the leader
OutsideBlock race() {
    OutsideBlock b;
    b.addEntry(7, "Virt A");
    b.addEntry(12, "Virt B");
    b.addEntry(31, "Virt C");
    b.addEntry(44, "Virt D");
    b.addRow(7, 2, 0);
    b.addRow(12, 2, 1200);
    b.addRow(PLAYER, 2, 2500);
    b.addRow(31, 2, 4100);
    b.addRow(44, 1, 0, 0);
    return b;
}

bool has(const std::vector<PluginHost::StringRow>& rows, const char* text) {
    for (const auto& r : rows) if (r.text == text) return true;
    return false;
}
int count(const std::vector<PluginHost::StringRow>& rows, const char* text) {
    int n = 0;
    for (const auto& r : rows) n += r.text == text ? 1 : 0;
    return n;
}
int indexOf(const std::vector<PluginHost::StringRow>& rows, const char* text) {
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].text == text) return static_cast<int>(i);
    return -1;
}
std::string joined(const std::vector<PluginHost::StringRow>& rows) {
    std::string s;
    for (const auto& r : rows) { s += r.text; s += " | "; }
    return s;
}

// The game's own classification of its field of one (or two, with `rival`)
void classifyGame(PluginHost& host, bool rival = false, int laps = 2) {
    std::vector<ClassRow> rows = { { .num = PLAYER, .best = 61000, .laps = laps, .gap = 0 } };
    if (rival) rows.push_back({ .num = 77, .best = 62000, .laps = laps, .gap = 900 });
    host.classify(RACE1, 90000, rows);
}

// The reader looks every 100 ms; the field reaches the Standings with the
// game's next classification, as in game (it sends one every few frames)
void frames(PluginHost& host, bool rival = false) {
    host.drawWithState(0);
    Sleep(110);
    host.drawWithState(0);
    classifyGame(host, rival);
    host.drawWithState(0);
}

void feed(PluginHost& host, const OutsideBlock& b) { host.outsideRiders(b.data(), b.size()); }

void setUp(PluginHost& host) {
    REQUIRE(host.loaded());
    REQUIRE(host.hasStringRows());
    REQUIRE_MESSAGE(host.hasOutsideRiders(), "MXBMRP3_Test_OutsideRiders not exported (test build?)");
    std::remove(kStatsPath.c_str());
    host.writeSettingsFile(kSave, "[Settings]\nversion=11\n[StandingsHud]\nvisible=1\ndisplayRowCount=10\nnameMode=2\n");
    host.startup(kSave);
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "testtrack");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/8, /*lengthMs=*/0);
    host.addEntry(PLAYER, "Alice");
    host.runInit(RACE1);
    host.runStart();
    classifyGame(host);
    host.drawWithState(0);
}

}  // namespace

TEST_CASE("outside riders: a solo race shows the writer's field, the player on its place") {
    PluginHost host(dllPath());
    setUp(host);
    auto rows = host.hudStringRows("standings_hud");
    CHECK_FALSE_MESSAGE(has(rows, "Virt A"), "no block, no outside riders: " << joined(rows));

    OutsideBlock b = race();
    feed(host, b);
    frames(host);
    rows = host.hudStringRows("standings_hud");
    for (const char* name : {"Virt A", "Virt B", "Virt C", "Virt D"})
        CHECK_MESSAGE(has(rows, name), name << ": " << joined(rows));
    CHECK_MESSAGE(count(rows, "Alice") == 1, "the player once: " << joined(rows));
    // Third, as the writer has it: two rows above, two below
    const int a = indexOf(rows, "Virt A"), me = indexOf(rows, "Alice"), c = indexOf(rows, "Virt C");
    REQUIRE((a >= 0 && me >= 0 && c >= 0));
    CHECK(rows[static_cast<size_t>(a)].y < rows[static_cast<size_t>(me)].y);
    CHECK(rows[static_cast<size_t>(me)].y < rows[static_cast<size_t>(c)].y);
    // Gaps to the player (the Standings default), from the writer's gaps to
    // the leader: the player's own row carries the writer's 2.5 s
    CHECK_MESSAGE(has(rows, "-2.500"), "the leader, 2.5 s ahead: " << joined(rows));
    CHECK_MESSAGE(has(rows, "+1.600"), "Virt C, 1.6 s behind: " << joined(rows));


    // Drawn like the game's riders: an outside name in the player's own name
    // colour (the row highlight, not the name, marks the player)
    CHECK(host.stringColor("standings_hud", indexOf(rows, "Virt B")) ==
          host.stringColor("standings_hud", me));

    // The game can't spectate a rider it does not have; the player still can be
    CHECK_FALSE(host.isRiderSpectatable(7));
    CHECK(host.isRiderSpectatable(PLAYER));

    // The overlay gets them, marked
    const std::string state = host.snapshot().dump();
    CHECK(state.find("Virt A") != std::string::npos);
    CHECK(state.find("\"outside\":true") != std::string::npos);

    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: a real rider joining, or a writer that stops, gives the game's field back") {
    PluginHost host(dllPath());
    setUp(host);
    OutsideBlock b = race();
    feed(host, b);
    frames(host);
    REQUIRE(has(host.hudStringRows("standings_hud"), "Virt A"));

    // Paused (RunStop): the writer stands too, the field holds past 1.5 s
    host.runStop();
    Sleep(1600);
    frames(host);
    CHECK_MESSAGE(has(host.hudStringRows("standings_hud"), "Virt A"), "paused, the field holds");
    host.runStart();

    // Riding, the heartbeat standing 1.5 s: the writer stopped
    Sleep(1600);
    frames(host);
    auto rows = host.hudStringRows("standings_hud");
    CHECK_FALSE_MESSAGE(has(rows, "Virt A"), "stale: " << joined(rows));
    CHECK(has(rows, "Alice"));

    // It beats again: back
    b.beat();
    feed(host, b);
    frames(host);
    REQUIRE(has(host.hudStringRows("standings_hud"), "Virt A"));

    // A real second rider: only the game's field
    host.addEntry(77, "Bob");
    b.beat();
    feed(host, b);
    frames(host, /*rival=*/true);
    rows = host.hudStringRows("standings_hud");
    CHECK_FALSE_MESSAGE(has(rows, "Virt A"), "a real rider joined: " << joined(rows));
    CHECK(has(rows, "Bob"));
    CHECK(has(rows, "Alice"));
    // ...and they leave the field itself, not just the rows
    CHECK(host.snapshot().dump().find("Virt A") == std::string::npos);
    CHECK(host.raceEntryKind(7) == 0);
    CHECK(host.raceEntryKind(77) == 2);

    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: never in a replay") {
    PluginHost host(dllPath());
    setUp(host);
    OutsideBlock b = race();
    feed(host, b);
    frames(host);
    REQUIRE(has(host.hudStringRows("standings_hud"), "Virt A"));
    // The replay viewer (draw state REPLAY): the writer's live field is not it
    for (int i = 0; i < 2; ++i) {
        b.beat();
        feed(host, b);
        host.drawWithState(2);
        Sleep(110);
        host.drawWithState(2);
        classifyGame(host);
        host.drawWithState(2);
    }
    CHECK_FALSE(has(host.hudStringRows("standings_hud"), "Virt A"));
    CHECK(host.snapshot().dump().find("Virt A") == std::string::npos);
    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: the writer's table is followed, and an unchanged one changes nothing") {
    PluginHost host(dllPath());
    setUp(host);
    OutsideBlock b = race();
    feed(host, b);
    frames(host);
    REQUIRE(host.snapshot().dump().find("Virt D") != std::string::npos);

    // Unchanged entries, beat after beat: none of them is sent to the field
    // again (each RaceAddEntry logs a banner; the log flushes every line)
    auto adds = [] {
        const std::string log = ini::readFile(std::string(kSave) + "mxbmrp3\\mxbmrp3_log.txt");
        int n = 0;
        for (size_t at = log.rfind("\n==== Session "); (at = log.find("=== Race Add Entry ===", at + 1)) != std::string::npos;) ++n;
        return n;
    };
    const int before = adds();
    REQUIRE(before >= 5);   // the player and the four
    for (int i = 0; i < 5; ++i) { b.beat(); feed(host, b); frames(host); }
    CHECK_MESSAGE(adds() == before, "an unchanged table re-sent its entries");

    // The writer drops Virt D: it leaves the field
    OutsideBlock less;
    less.header().heartbeat = b.header().heartbeat + 1;
    less.addEntry(7, "Virt A");
    less.addEntry(12, "Virt B");
    less.addEntry(31, "Virt C");
    less.addRow(7, 2, 0);
    less.addRow(12, 2, 1200);
    less.addRow(PLAYER, 2, 2500);
    less.addRow(31, 2, 4100);
    feed(host, less);
    frames(host);
    std::string dump = host.snapshot().dump();
    CHECK(dump.find("Virt D") == std::string::npos);
    CHECK(host.raceEntryKind(44) == 0);
    CHECK(host.raceEntryKind(7) == 1);
    CHECK(dump.find("Virt A") != std::string::npos);

    // A new generation (the writer restarted): its riders start over, so
    // Virt A's lap from before is gone with them
    less.pushLap(7, 1, 61500);
    less.beat();
    feed(host, less);
    frames(host);
    REQUIRE(host.snapshot().dump().find("61500") != std::string::npos);
    less.header().generation = 2;
    less.beat();
    feed(host, less);
    frames(host);
    dump = host.snapshot().dump();
    CHECK(dump.find("61500") == std::string::npos);
    CHECK(dump.find("Virt A") != std::string::npos);
    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: the spotter does not speak of them") {
    // The race leader at half distance is a cue; an outside leader is not
    auto halfway = [](bool outside) {
        PluginHost host(dllPath());
        setUp(host);
        host.spotterInstallPack("[Cues]\nhalfway_point = Halfway.\n");
        host.spotterEnable(true);
        host.spotterCategoryMask(0x1F);
        if (outside) {
            OutsideBlock b = race();
            feed(host, b);
            frames(host);
            for (int lap = 1; lap <= 4; ++lap) b.pushLap(7, lap, 61000);
            b.beat();
            feed(host, b);
            frames(host);
        } else {
            host.addEntry(77, "Bob");
            frames(host, /*rival=*/true);
            host.classify(RACE1, 90000, { { .num = 77, .best = 61000, .laps = 2 },
                                          { .num = PLAYER, .best = 62000, .laps = 2, .gap = 900 } });
            for (int lap = 1; lap <= 4; ++lap) host.raceLap(RACE1, 77, lap, 61000);
        }
        const bool said = host.spotterCueLog().find("Halfway.") != std::string::npos;
        host.outsideRiders(nullptr, 0);
        host.shutdown();
        return said;
    };
    CHECK(halfway(false));   // the game's own leader: the cue is reached
    CHECK_FALSE(halfway(true));

    // A rider going down is a cue; an outside rider going down is not
    auto crash = [](bool outside) {
        PluginHost host(dllPath());
        setUp(host);
        host.spotterInstallPack("[Cues]\ncrashed_other = Down.\n");
        host.spotterEnable(true);
        host.spotterCategoryMask(0x1F);
        const int rider = outside ? 12 : 77;
        OutsideBlock b = race();
        for (int down = 0; down <= 1; ++down) {
            std::vector<TrackRow> batch = { { .num = PLAYER, .trackPos = 0.40f } };
            if (outside) {
                b.clearPositions();
                b.addPosition(rider, 0.60f, 0.0f, 0.0f, down);
                b.beat();
                feed(host, b);
                frames(host);
            } else {
                if (down == 0) host.addEntry(rider, "Bob");
                frames(host, /*rival=*/true);
                batch.push_back({ .num = rider, .trackPos = 0.60f, .crashed = down });
            }
            host.raceTrackPosition(batch);
            host.drawWithState(0);
        }
        const bool said = host.spotterCueLog().find("Down.") != std::string::npos;
        host.outsideRiders(nullptr, 0);
        host.shutdown();
        return said;
    };
    CHECK(crash(false));
    CHECK_FALSE(crash(true));

    // A rider's penalty is a cue through the Event Log; an outside rider's,
    // which reaches the Event Log the same way, is not
    auto penalty = [](bool outside) {
        PluginHost host(dllPath());
        setUp(host);
        host.spotterInstallPack("[Cues]\npenalty_other = Penalty.\n");
        host.spotterEnable(true);
        host.spotterCategoryMask(0x1F);
        if (outside) {
            OutsideBlock b = race();
            feed(host, b);
            frames(host);
            SPluginsRaceCommunication_t c{};
            c.m_iSession = RACE1; c.m_iRaceNum = 7;
            c.m_iCommunication = 2; c.m_iOffence = 2; c.m_iTime = 3;
            b.push(MRP3_RECORD_COMMUNICATION, c);
            b.beat();
            feed(host, b);
            frames(host);
            REQUIRE_MESSAGE(host.snapshot().dump().find("#7 penalty") != std::string::npos,
                            "the penalty reached the Event Log");
        } else {
            host.addEntry(77, "Bob");
            frames(host, /*rival=*/true);
            host.communication(77, 0, /*communication=*/2, /*penaltySeconds=*/3);
        }
        const bool said = host.spotterCueLog().find("Penalty.") != std::string::npos;
        host.outsideRiders(nullptr, 0);
        host.shutdown();
        return said;
    };
    CHECK(penalty(false));
    CHECK_FALSE(penalty(true));
}

TEST_CASE("outside riders: laps come through the event ring, never for the player") {
    PluginHost host(dllPath());
    setUp(host);
    OutsideBlock b = race();
    feed(host, b);
    frames(host);
    b.pushLap(7, 1, 61500);
    b.pushLap(PLAYER, 1, 40000);   // the game owns the player's laps
    b.beat();
    feed(host, b);
    frames(host);
    const nlohmann::json state = host.snapshot();
    std::string dump = state.dump();
    CHECK_MESSAGE(dump.find("61500") != std::string::npos, "Virt A's lap: " << dump.substr(0, 400));
    CHECK_MESSAGE(dump.find("40000") == std::string::npos, "a lap for the player's number was taken");

    // A ring the writer lapped: read on from now, nothing replayed twice
    for (int i = 0; i < 40; ++i) b.pushLap(12, i + 2, 70000 + i);
    b.beat();
    feed(host, b);
    frames(host);
    dump = host.snapshot().dump();
    CHECK(dump.find("70000") == std::string::npos);
    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: a block caught mid-write is not read") {
    PluginHost host(dllPath());
    setUp(host);
    OutsideBlock b = race();
    b.header().fieldSeq = 3;   // odd: the writer is writing
    feed(host, b);
    frames(host);
    CHECK_FALSE(has(host.hudStringRows("standings_hud"), "Virt A"));
    b.header().fieldSeq = 4;
    feed(host, b);
    frames(host);
    CHECK(has(host.hudStringRows("standings_hud"), "Virt A"));

    // A writer that dies mid-write leaves its counter odd for good: the copy is
    // never taken again, but the heartbeat standing still takes its riders out
    b.header().fieldSeq = 5;
    b.beat();
    feed(host, b);
    frames(host);
    Sleep(1600);
    frames(host);
    const auto rows = host.hudStringRows("standings_hud");
    CHECK_FALSE_MESSAGE(has(rows, "Virt A"), "a writer stuck mid-write goes stale: " << joined(rows));
    CHECK(has(rows, "Alice"));
    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: read from the real shared memory under the process's name") {
    char name[64];
    std::snprintf(name, sizeof(name), MRP3_OUTSIDE_NAME_FMT, static_cast<unsigned long>(GetCurrentProcessId()));
    OutsideBlock b = race();
    HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                        static_cast<DWORD>(b.size()), name);
    REQUIRE(mapping != nullptr);
    void* view = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, 0);
    REQUIRE(view != nullptr);
    std::memcpy(view, b.data(), b.bytes.size());
    {
        PluginHost host(dllPath());
        setUp(host);
        host.outsideRiders(nullptr, 0);   // the OS path, not a stand-in
        frames(host);
        const auto rows = host.hudStringRows("standings_hud");
        CHECK_MESSAGE(has(rows, "Virt A"), "the block read through OpenFileMapping: " << joined(rows));
        host.shutdown();
    }
    UnmapViewOfFile(view);
    CloseHandle(mapping);
}

namespace {

// How a race reaches the stats. Each of the three finish paths is the ONLY one
// a ride takes, so a gate missing from any one of them shows up on its own:
//   Flag      - the field settles (everyone in), no RACE_OVER, no RunDeinit;
//   RaceOver  - the game's RACE_OVER with a field that never settles;
//   RunDeinit - the player leaves before either.
// The player always finishes; on the two late paths the other rider does not.
// Without a block that rider is a real one (Bob), so the game's own race
// shows each path counting at all.
enum class Finish { Flag, RaceOver, RunDeinit };

struct Rode { nlohmann::json stats; double holeshots = -1.0; };

// The drop, the opening split, three laps and one way home. With a block, its
// rider is in the field from the grid: two starters, so a holeshot would arm.
// `idle`: the writer is there but has no race on (classification count 0).
void race3(PluginHost& host, bool withBlock, Finish how, bool idle, Rode& out) {
    OutsideBlock b;
    const bool bob = !withBlock && how != Finish::Flag;
    if (bob) host.addEntry(77, "Bob");
    auto game = [&](int laps, int otherLaps) {
        std::vector<ClassRow> rows = { { .num = PLAYER, .best = 61100, .laps = laps } };
        if (bob) rows.push_back({ .num = 77, .best = 62000, .laps = otherLaps, .gap = 900 });
        return rows;
    };
    if (withBlock) {
        b.addEntry(7, "Virt A");
        if (!idle) {
            b.addRow(PLAYER, 0, 0);
            b.addRow(7, 0, 300);
        }
        feed(host, b);
        frames(host);
        REQUIRE(has(host.hudStringRows("standings_hud"), "Virt A") != idle);
    }
    // The gate drops (0x20 -> IN_PROGRESS), the player first to the opening split
    host.raceSessionState(RACE1, 256);
    host.raceSessionState(RACE1, 16);
    host.classify(RACE1, -5000, game(0, 0), 0x20);
    host.classify(RACE1, 1000, game(0, 0), 16);
    host.raceSplit(RACE1, PLAYER, 1, 0, 21000);
    out.holeshots = host.achievementValue("holeshots");
    for (int lap = 1; lap <= 3; ++lap) host.raceLap(RACE1, PLAYER, lap, 61000 + lap * 100);
    // The player in (9 laps of 8); the other rider too only on the Flag path
    const int other = how == Finish::Flag ? 9 : 5;
    if (withBlock && !idle) {
        b.clearRows();
        b.addRow(PLAYER, 9, 0);
        b.addRow(7, other, 1500);
        b.beat();
        feed(host, b);
        frames(host);
    }
    host.classify(RACE1, 200000, game(9, other));
    host.drawWithState(0);
    if (how == Finish::RaceOver) host.raceSessionState(RACE1, 512);
    if (how == Finish::RunDeinit) host.runDeinit();
}

Rode ride(bool withBlock, Finish how, bool idle = false) {
    Rode out;
    PluginHost host(dllPath());
    setUp(host);
    race3(host, withBlock, how, idle, out);
    host.eventDeinit();
    host.outsideRiders(nullptr, 0);
    host.shutdown();
    out.stats = nlohmann::json::parse(ini::readFile(kStatsPath), nullptr, false);
    return out;
}

long long tbSum(const nlohmann::json& j, const char* key) {
    long long n = 0;
    if (j.contains("trackBike")) for (const auto& [k, tb] : j["trackBike"].items()) n += tb.value(key, 0LL);
    return n;
}
int raceCount(const nlohmann::json& j) { return j.is_object() ? j["global"].value("raceCount", 0) : -1; }

}  // namespace

TEST_CASE("outside riders: never counted - no race, win, podium or holeshot on any finish path") {
    for (Finish how : { Finish::Flag, Finish::RaceOver, Finish::RunDeinit }) {
        CAPTURE(static_cast<int>(how));
        const Rode alone = ride(false, how);
        const Rode outside = ride(true, how);
        REQUIRE(alone.stats.is_object());
        REQUIRE(outside.stats.is_object());
        // Alone, the game's race of one counts on this path as it always has
        CHECK(raceCount(alone.stats) == 1);
        // With outside riders it does not, nor its win
        CHECK(raceCount(outside.stats) == 0);
        CHECK(outside.stats["global"].value("firstPositions", 0) == 0);
        CHECK(tbSum(outside.stats, "races") == 0);
        const bool won = outside.stats.contains("achievements") &&
                         outside.stats["achievements"]["unlocked"].contains("wins");
        CHECK_FALSE(won);
        // (with Bob, the game's two on the grid do arm it: the drop is reached)
        if (how != Finish::Flag) CHECK(alone.holeshots == doctest::Approx(1.0));
        // Two on the grid would arm the holeshot; the drop is not a real race's
        CHECK(outside.holeshots == doctest::Approx(0.0));
        // The laps are the player's own and count the same
        CHECK(tbSum(alone.stats, "validLaps") == 3);
        CHECK(tbSum(outside.stats, "validLaps") == tbSum(alone.stats, "validLaps"));
        CHECK(tbSum(outside.stats, "totalLapTimeMs") == tbSum(alone.stats, "totalLapTimeMs"));
    }
    // A writer with no race on (an empty classification) changes nothing
    CHECK(raceCount(ride(true, Finish::Flag, /*idle=*/true).stats) == 1);
}

TEST_CASE("outside riders: the next event starts clean - a real race after them counts") {
    PluginHost host(dllPath());
    setUp(host);
    Rode first;
    race3(host, true, Finish::Flag, false, first);
    host.outsideRiders(nullptr, 0);   // the writer is gone
    host.eventDeinit();
    // A new event, the player alone
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "testtrack");
    host.raceEvent("TestTrack");
    host.session(RACE1, 8, 0);
    host.addEntry(PLAYER, "Alice");
    host.runInit(RACE1);
    host.runStart();
    classifyGame(host);
    Rode second;
    race3(host, false, Finish::Flag, false, second);
    host.eventDeinit();
    host.shutdown();
    CHECK(raceCount(nlohmann::json::parse(ini::readFile(kStatsPath), nullptr, false)) == 1);
}

TEST_CASE("outside riders: their track positions reach the Map with the game's, and are never a hazard") {
    PluginHost host(dllPath());
    setUp(host);
    auto mapVisible = host.sym<void (*)(int)>("MXBMRP3_Test_MapSetVisible");
    REQUIRE(mapVisible);
    // A round track, so the Map has something to draw them on
    const float radius = 1600.0f / (2.0f * 3.14159265f);
    TrackSegmentRow circle;
    circle.type = 1;
    circle.length = 1600.0f;
    circle.radius = -radius;
    circle.startX = radius;
    host.trackCenterline({ circle });
    mapVisible(1);
    host.mapFlatOverview();
    const std::vector<TrackRow> player = { { .num = PLAYER, .trackPos = 0.40f, .posX = 0.0f, .posZ = radius } };
    host.raceTrackPosition(player);
    host.drawWithState(0);
    const size_t alone = host.hudQuadRects("map_hud").size();

    OutsideBlock b = race();
    b.addPosition(7, 0.10f, radius, 0.0f);
    b.addPosition(12, 0.42f, -radius, 0.0f, /*crashed=*/1);   // just ahead of the player
    b.addPosition(31, 0.80f, 0.0f, -radius);
    feed(host, b);
    frames(host);
    host.raceTrackPosition(player);   // the game's batch, ours with it
    host.raceTrackPosition(player);   // a second: the hazard rules need one before
    host.drawWithState(0);
    CHECK(host.hasActiveTrackPos(7) == 1);
    CHECK(host.hasActiveTrackPos(12) == 1);
    CHECK(host.hasActiveTrackPos(44) == 0);   // sent no position
    CHECK(host.hasActiveTrackPos(PLAYER) == 1);
    const size_t withThem = host.hudQuadRects("map_hud").size();
    CHECK_MESSAGE(withThem > alone, "the Map draws their markers: " << alone << " -> " << withThem);
    // Virt B lies crashed: drawn, but not a hazard (the spotter never calls them)
    CHECK(host.hazardRaceNumCount() == 0);

    // The writer's race is over: their markers go with them
    b.clearRows();
    feed(host, b);
    frames(host);
    host.raceTrackPosition(player);
    host.drawWithState(0);
    CHECK(host.hudQuadRects("map_hud").size() == alone);
    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: positions read between ticks are checked, and a half-written one waits") {
    // Positions are read with every game batch, while the block's header is
    // checked whole only on the 100 ms tick: the batch read checks the
    // positions section itself, or a writer that moved it in between would
    // have us copy from outside the mapping onto the game thread.
    PluginHost host(dllPath());
    setUp(host);
    auto mapVisible = host.sym<void (*)(int)>("MXBMRP3_Test_MapSetVisible");
    auto write = host.sym<void (*)(const void*, int)>("MXBMRP3_Test_OutsideRidersWrite");
    auto drawn = host.sym<int (*)(int, float*, float*)>("MXBMRP3_Test_MapReliefRider");
    REQUIRE((mapVisible && write && drawn));
    const float radius = 1600.0f / (2.0f * 3.14159265f);
    TrackSegmentRow circle;
    circle.type = 1;
    circle.length = 1600.0f;
    circle.radius = -radius;
    circle.startX = radius;
    host.trackCenterline({ circle });
    mapVisible(1);
    host.mapFlatOverview();
    const std::vector<TrackRow> player = { { .num = PLAYER, .trackPos = 0.40f, .posX = 0.0f, .posZ = radius } };

    OutsideBlock b = race();
    b.addPosition(7, 0.10f, radius, 0.0f);
    feed(host, b);
    frames(host);
    auto batch = [&] {
        host.raceTrackPosition(player);
        host.drawWithState(0);
        float y = -1.0f;
        return drawn(7, &y, nullptr) ? y : -1.0f;
    };
    const float at = batch();
    REQUIRE(at >= 0.0f);

    // Between ticks the writer moves Virt A: the next batch shows it
    SPluginsRaceTrackPosition_t& p = b.array<SPluginsRaceTrackPosition_t>(MRP3_SECTION_TRACK_POSITIONS)[0];
    p.m_fPosZ = -radius;
    p.m_fPosX = 0.0f;
    write(b.data(), static_cast<int>(b.size()));
    const float moved = batch();
    CHECK_MESSAGE(std::fabs(moved - at) > 0.01f, "moved between ticks: " << at << " -> " << moved);

    // Mid-write (motionSeq odd): the last positions stand
    b.header().motionSeq = 1;
    p.m_fPosX = -radius;
    p.m_fPosZ = 0.0f;
    write(b.data(), static_cast<int>(b.size()));
    CHECK(batch() == doctest::Approx(moved));
    b.header().motionSeq = 2;

    // The positions section moved out of the block, or claims more rows than
    // it holds: not read, and the last positions stand
    MRP3_OutsideSection& ps = b.header().sections[MRP3_SECTION_TRACK_POSITIONS];
    const MRP3_OutsideSection good = ps;
    ps.offset = 0x7ff00000u;
    write(b.data(), static_cast<int>(b.size()));
    CHECK(batch() == doctest::Approx(moved));
    ps = good;
    ps.count = ps.capacity + 40;
    write(b.data(), static_cast<int>(b.size()));
    CHECK(batch() == doctest::Approx(moved));
    ps = good;

    // A new generation is the tick's to take: until then, the old field's
    b.header().generation += 1;
    p.m_fPosX = -radius;
    p.m_fPosZ = 0.0f;
    write(b.data(), static_cast<int>(b.size()));
    CHECK(batch() == doctest::Approx(moved));

    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: one beside the player is drawn on the Radar") {
    // Thomas saw the Radar light the zone but never draw the rider: the
    // sample's world positions and trackPos disagreed (outside_example pins
    // that). This pins MXBMRP3's half: an outside rider beside the player,
    // world and trackPos alike, gets its marker and its label.
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasStringRows());
    host.writeSettingsFile(kSave, "[Settings]\nversion=11\n[RadarHud]\nvisible=1\n");
    host.startup(kSave);
    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Test 450", "MX1", "testtrack");
    host.raceEvent("TestTrack");
    host.session(RACE1, 8, 0);
    host.addEntry(PLAYER, "Alice");
    host.runInit(RACE1);
    host.runStart();
    classifyGame(host);
    const std::vector<TrackRow> player = { { .num = PLAYER, .trackPos = 0.40f, .posX = 100.0f, .posZ = 100.0f } };
    host.raceTrackPosition(player);
    host.drawWithState(0);
    const auto alone = host.hudStringRows("radar_hud");

    OutsideBlock b = race();
    b.addPosition(7, 0.401f, 103.0f, 100.0f);   // 3 m to the side, 1.6 m on along the track
    feed(host, b);
    frames(host);
    host.raceTrackPosition(player);
    host.drawWithState(0);
    const auto beside = host.hudStringRows("radar_hud");
    CHECK_MESSAGE(beside.size() > alone.size(), "a label for Virt A on the Radar: " << joined(alone) << " -> " << joined(beside));

    // The same rider 300 m on along the track (a parallel straight): no marker
    b.clearPositions();
    b.addPosition(7, 0.40f + 300.0f / 1600.0f, 103.0f, 100.0f);
    b.beat();
    feed(host, b);
    frames(host);
    host.raceTrackPosition(player);
    host.drawWithState(0);
    CHECK(host.hudStringRows("radar_hud").size() == alone.size());
    host.outsideRiders(nullptr, 0);
    host.shutdown();
}

TEST_CASE("outside riders: riding close to them earns no Roost") {
    // Roost counts seconds ridden right behind someone. Eight metres behind a
    // rider for 1.1 s: a game's rider counts it, an outside rider does not.
    auto roost = [](bool outside) {
        PluginHost host(dllPath());
        setUp(host);
        const float lap = 1600.0f;
        const int rider = outside ? 7 : 77;
        if (outside) {
            OutsideBlock b = race();
            b.addPosition(rider, 0.5f + 8.0f / lap, 0.0f, 8.0f);
            feed(host, b);
            frames(host);
        } else {
            host.addEntry(rider, "Bob");
            frames(host, /*rival=*/true);
        }
        long long t = 1'000'000;
        for (int i = 0; i < 12; ++i) {
            t += 100'000;
            host.statsSetNowUs(t);
            TelemetryRow r;
            r.speed = 20.0f;
            host.telemetryFrame(r);
            std::vector<TrackRow> batch = { { .num = PLAYER, .trackPos = 0.5f, .posX = 0.0f, .posZ = 0.0f } };
            if (!outside) batch.push_back({ .num = rider, .trackPos = 0.5f + 8.0f / lap, .posX = 0.0f, .posZ = 8.0f });
            host.raceTrackPosition(batch);
        }
        const double seconds = host.achievementValue("roost");
        host.outsideRiders(nullptr, 0);
        host.shutdown();
        return seconds;
    };
    CHECK(roost(false) > 0.5);   // the control: the wiring counts a game's rider
    CHECK(roost(true) == doctest::Approx(0.0));
}

// ============================================================================
// tests/integration/tests/outside_example_test.cpp
// THE SAMPLE WRITER (sdk/example/outside_riders_example.cpp) IS A WORKING
// PLUGIN: LOADED BESIDE MXBMRP3 IN ONE PROCESS, ITS RIDERS RACE IN OUR FIELD.
//
// The sample is what other plugin authors copy, so it must stay correct as
// the format moves. run_tests.sh builds it to mxbmrp3_outside_example.dlo next
// to the test DLL; this case loads both, drives the same callbacks into each
// (a solo race on a round track), and reads the real named shared memory - no
// test hook stands in for the block. Pins:
//   - the sample's six riders reach the Standings with the player once, in
//     the order their lap times give (the player's 61.0 s laps put them 3rd);
//   - the ring works end to end: a sample lap time reaches the overlay
//     snapshot, and its riders are marked "outside";
//   - every section of the block is filled: entries, the whole field's
//     classification (the player too), track positions on the centerline,
//     vehicle data, laps + splits + a penalty in the ring, heartbeat moving;
//   - the rest of a race reaches our Event Log through the game's own paths:
//     Dan's pit stop (classification), Fay's penalty and retirement (ring),
//     and Fay drops to last; their positions reach us with the game's batch;
//     Eve's crash is in the block (positions, which
//     MXBMRP3 draws but never makes a hazard);
//   - the sample keeps the rules a writer must: it never takes the player's
//     race number, a new event is a new generation, and a real rider in the
//     game's field makes it publish "no race on".
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <windows.h>

#include "../../../sdk/mxbmrp3_outside_riders.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr int RACE1 = 6;
constexpr int PLAYER = 23;
// The sample rides 15 m/s less 2% a rider, 1.5 s apart: on 900 m Ann laps in
// 60.0 s, Ben 61.2 s, Cal 62.5 s, then 63.8, 65.2, 66.5
constexpr float TRACK = 900.0f;
constexpr float PLAYER_LAP = 62.2f;   // between Ben and Cal
// The start/finish line is not where the centerline starts, as on real tracks
constexpr float START_FINISH = 300.0f;
float sampleLap(int i) { return TRACK / (15.0f * (1.0f - 0.02f * static_cast<float>(i))); }
const char* kSample = "mxbmrp3_outside_example.dlo";
const char* kSave = "Z:\\tmp\\mxbmrp3-tests\\outside_example\\";

bool has(const std::vector<PluginHost::StringRow>& rows, const char* text) {
    for (const auto& r : rows) if (r.text == text) return true;
    return false;
}
int indexOf(const std::vector<PluginHost::StringRow>& rows, const char* text) {
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].text == text) return static_cast<int>(i);
    return -1;
}
int count(const std::vector<PluginHost::StringRow>& rows, const char* text) {
    int n = 0;
    for (const auto& r : rows) n += r.text == text ? 1 : 0;
    return n;
}
std::string joined(const std::vector<PluginHost::StringRow>& rows) {
    std::string s;
    for (const auto& r : rows) { s += r.text; s += " | "; }
    return s;
}

// The block as the sample left it, copied out of the real mapping
struct Seen {
    MRP3_OutsideHeader header{};
    bool opened = false;
    float maxPosDistance = 0.0f;   // furthest rider from the centre: on a circle, the radius
    int activeVehicles = 0;
    int laps = 0, splits = 0, communications = 0;
    int crashed = 0;
    struct Row { int num, gap, gapLaps, laps; };
    struct Pos { int num; float x, z, trackPos; };
    std::vector<Pos> positions;
    std::vector<Row> classification;   // the sample's order, the player included
};
Seen look() {
    Seen s;
    char name[64];
    std::snprintf(name, sizeof(name), MRP3_OUTSIDE_NAME_FMT, static_cast<unsigned long>(GetCurrentProcessId()));
    HANDLE m = OpenFileMappingA(FILE_MAP_READ, FALSE, name);
    if (!m) return s;
    const unsigned char* base = static_cast<const unsigned char*>(MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0));
    if (base) {
        s.opened = true;
        std::memcpy(&s.header, base, sizeof(s.header));
        const MRP3_OutsideHeader& h = s.header;
        const MRP3_OutsideSection& pos = h.sections[MRP3_SECTION_TRACK_POSITIONS];
        for (uint32_t i = 0; i < pos.count; ++i) {
            SPluginsRaceTrackPosition_t p;
            std::memcpy(&p, base + pos.offset + i * pos.elemSize, sizeof(p));
            const float d = std::sqrt(p.m_fPosX * p.m_fPosX + p.m_fPosZ * p.m_fPosZ);
            if (d > s.maxPosDistance) s.maxPosDistance = d;
            s.crashed += p.m_iCrashed;
            s.positions.push_back({ p.m_iRaceNum, p.m_fPosX, p.m_fPosZ, p.m_fTrackPos });
        }
        const MRP3_OutsideSection& cls = h.sections[MRP3_SECTION_CLASSIFICATION];
        for (uint32_t i = 0; i < cls.count; ++i) {
            SPluginsRaceClassificationEntry_t c;
            std::memcpy(&c, base + cls.offset + i * cls.elemSize, sizeof(c));
            s.classification.push_back({ c.m_iRaceNum, c.m_iGap, c.m_iGapLaps, c.m_iNumLaps });
        }
        const MRP3_OutsideSection& veh = h.sections[MRP3_SECTION_VEHICLE_DATA];
        for (uint32_t i = 0; i < veh.count; ++i) {
            SPluginsRaceVehicleData_t v;
            std::memcpy(&v, base + veh.offset + i * veh.elemSize, sizeof(v));
            s.activeVehicles += v.m_iActive == 1 && v.m_iRPM > 0 ? 1 : 0;
        }
        const uint64_t first = h.ringWritten > h.ringCapacity ? h.ringWritten - h.ringCapacity : 0;
        for (uint64_t n = first; n < h.ringWritten; ++n) {
            MRP3_OutsideRecord r;
            std::memcpy(&r, base + h.ringOffset + (n % h.ringCapacity) * sizeof(r), sizeof(r));
            s.laps += r.type == MRP3_RECORD_LAP;
            s.splits += r.type == MRP3_RECORD_SPLIT;
            s.communications += r.type == MRP3_RECORD_COMMUNICATION;
        }
        UnmapViewOfFile(base);
    }
    CloseHandle(m);
    return s;
}

// Both plugins through the start of a race; the player has `player`'s number
// `eventType` and `session` as the game sends them: a race weekend's Race 1 by
// default, Testing (1, session 1 = in progress) for a practice-shaped field
void begin(PluginHost* const (&both)[2], int player, const char* save, float radius,
           int eventType = 2, int session = RACE1) {
    TrackSegmentRow circle;
    circle.type = 1;
    circle.length = TRACK;
    circle.radius = -radius;
    circle.startX = radius;
    // The sample first, through its first telemetry, so the block is there
    // when MXBMRP3 first looks (it looks again only after 2 s)
    for (auto* h : { both[1], both[0] }) {
        h->startup(save);
        h->eventInit("Round", "Alice", TRACK, eventType, "Test 450", "MX1", "round");
        h->raceEvent("Round");
        h->session(session, /*numLaps=*/eventType == 2 ? 8 : 0, /*lengthMs=*/0);
        h->addEntry(player, "Alice");
        h->trackCenterline({ circle }, { START_FINISH, TRACK * 0.5f, TRACK * 0.8f });
        h->runInit(RACE1);
        h->runStart();
        if (h == both[1]) h->telemetry(0.0f, 1, 0.0f, 0.0f);
    }
}

// `frames` half-second steps of riding, both plugins fed alike
void ride(PluginHost* const (&both)[2], int player, float& t, int frames) {
    for (int frame = 0; frame < frames; ++frame) {
        t += 0.5f;
        const float progress = t / PLAYER_LAP;
        const int laps = static_cast<int>(progress);
        const float pos = progress - static_cast<float>(laps);
        for (auto* h : both) {
            h->telemetry(26.0f, 3, t, pos);
            h->classify(RACE1, static_cast<int>(t * 1000.0f),
                        { { .num = player, .best = laps > 0 ? static_cast<int>(PLAYER_LAP * 1000.0f) : 0, .laps = laps, .gap = 0 } });
            h->raceTrackPosition({ { .num = player, .trackPos = pos } });
        }
        both[0]->drawWithState(0);
        Sleep(12);
    }
    both[0]->drawWithState(0);
}

}  // namespace

TEST_CASE("outside example: the SDK's sample writer races in our field, every section filled") {
    PluginHost ours(dllPath());
    PluginHost sample(kSample);
    REQUIRE(ours.loaded());
    REQUIRE_MESSAGE(sample.loaded(), kSample << " missing: run_tests.sh builds it from sdk/example/");
    REQUIRE(ours.hasStringRows());

    ours.writeSettingsFile(kSave, "[Settings]\nversion=11\n[StandingsHud]\nvisible=1\ndisplayRowCount=16\nnameMode=2\n");
    // A round track: one left-hand circle, so every centerline point sits on its radius
    const float radius = TRACK / (2.0f * 3.14159265f);
    PluginHost* const both[] = { &ours, &sample };
    begin(both, PLAYER, kSave, radius);

    // ~141 s of race in about 3 s of wall clock: the sample writes on every
    // telemetry call, its clock follows the telemetry's session time
    float t = 0.0f;
    ride(both, PLAYER, t, 282);

    // The Standings: the sample's riders and the player once, 3rd
    const auto rows = ours.hudStringRows("standings_hud");
    for (const char* name : { "Sample Ann", "Sample Ben", "Sample Cal", "Sample Dan", "Sample Eve", "Sample Fay" })
        CHECK_MESSAGE(has(rows, name), name << ": " << joined(rows));
    CHECK_MESSAGE(count(rows, "Alice") == 1, joined(rows));
    const int ben = indexOf(rows, "Sample Ben"), me = indexOf(rows, "Alice"), cal = indexOf(rows, "Sample Cal");
    REQUIRE((ben >= 0 && me >= 0 && cal >= 0));
    CHECK(rows[static_cast<size_t>(ben)].y < rows[static_cast<size_t>(me)].y);
    CHECK(rows[static_cast<size_t>(me)].y < rows[static_cast<size_t>(cal)].y);
    CHECK(ours.raceEntryKind(901) == 1);
    CHECK(ours.raceEntryKind(PLAYER) == 2);
    // Their positions came with the game's batch (Map, Radar, gap bar)
    CHECK(ours.hasActiveTrackPos(901) == 1);
    CHECK(ours.hasActiveTrackPos(905) == 1);

    // The ring reached us: Ann's 60.000 lap, and the riders marked for the overlay
    const std::string state = ours.snapshot().dump();
    CHECK_MESSAGE(state.find("60000") != std::string::npos, state.substr(0, 600));
    CHECK(state.find("\"outside\":true") != std::string::npos);
    for (const char* event : { "#904 entered pits", "#904 left pits", "#906 penalty", "#906 retired" })
        CHECK_MESSAGE(state.find(event) != std::string::npos, std::string(event) << " in the Event Log: "
                      << state.substr(state.find("\"events\""), 900));
    // The lap numbering is the game's: a lap record counts laps done, so after
    // Ann's laps her lap in progress is the next one (0-based, as splits say)
    const auto ann = ours.currentLapSplits(901);
    CHECK_MESSAGE(ann.lapNum == static_cast<int>(t / 60.0f), "Ann's lap in progress " << ann.lapNum << " at " << t << " s");
    // Fay retired: last in the Standings, below the player
    CHECK(rows[static_cast<size_t>(indexOf(rows, "Sample Fay"))].y > rows[static_cast<size_t>(me)].y);

    // Live gaps (Live updates on) are MXBMRP3's own, from track positions: the
    // sample's riders get them as the game's do. Ben's real time behind Ann
    // on track is when he got where he is minus when she got there.
    {
        const float benLaps = (t - 1.5f) / sampleLap(1);
        const int truth = static_cast<int>((t - benLaps * sampleLap(0)) * 1000.0f);
        int live = 0;
        REQUIRE(ours.liveGapBetween(901, 902, &live));
        CHECK_MESSAGE(std::abs(live - truth) <= 300, "Ben's live gap " << live << " ms, on track " << truth);
    }

    // Every section of the real block is filled
    const Seen a = look();
    REQUIRE_MESSAGE(a.opened, "no block under this process's name");
    const MRP3_OutsideHeader& h = a.header;
    CHECK(h.magic == MRP3_OUTSIDE_MAGIC);
    CHECK(std::strcmp(h.writerName, "MXBMRP3 sample writer") == 0);
    CHECK(h.sections[MRP3_SECTION_ENTRIES].count == 6);
    CHECK(h.sections[MRP3_SECTION_CLASSIFICATION].count == 7);   // the player too
    CHECK(h.sections[MRP3_SECTION_TRACK_POSITIONS].count == 5);   // Fay is off the track
    CHECK(h.sections[MRP3_SECTION_VEHICLE_DATA].count == 5);
    CHECK(a.activeVehicles == 5);
    CHECK(h.fieldSeq % 2 == 0);
    CHECK(h.motionSeq % 2 == 0);
    CHECK_MESSAGE(std::fabs(a.maxPosDistance - radius) < 1.0f, "positions on the centerline: " << a.maxPosDistance);
    // ...where their trackPos says, counted from the start/finish line: a world
    // position walked from the centerline's start puts them 300 m off what
    // their trackPos says, and the Radar (which needs both to agree) only
    // lights the zone, never drawing them (Thomas, 28 Dec)
    REQUIRE(a.positions.size() >= 3);
    int agree[2] = { 0, 0 };
    for (int dir = 0; dir < 2; ++dir) {
        for (const auto& q : a.positions) {
            float swept = std::atan2(q.z, q.x) * (dir == 0 ? 1.0f : -1.0f);
            if (swept < 0.0f) swept += 2.0f * 3.14159265f;
            float tp = (swept * radius - START_FINISH) / TRACK;
            tp -= std::floor(tp);
            float d = std::fabs(tp - q.trackPos);
            d = std::fmin(d, 1.0f - d);
            agree[dir] += d * TRACK < 2.0f ? 1 : 0;
        }
    }
    CHECK_MESSAGE(std::max(agree[0], agree[1]) == static_cast<int>(a.positions.size()),
                  "world position and trackPos agree for " << agree[0] << " / " << agree[1] << " of " << a.positions.size());
    CHECK(a.laps >= 6);    // each rider past two laps: 12 laps, 24 splits (some lapped out of the ring)
    CHECK(a.splits >= 6);
    CHECK(a.communications == 2);   // Fay's penalty, then her retirement
    CHECK(a.crashed == 1);     // Eve, down just past the line (t = 141 s, her lap 2.07)
    const uint32_t beat = h.heartbeat;
    for (auto* x : both) x->telemetry(26.0f, 3, t + 0.5f, 0.0f);
    Sleep(120);
    for (auto* x : both) x->telemetry(26.0f, 3, t + 1.0f, 0.0f);
    CHECK(look().header.heartbeat > beat);

    // Ann over the line into her 4th lap at 180 s, Ben and Cal a few seconds
    // behind on their 3rd: they are seconds down, not a lap (Thomas, 28 Dec:
    // the sample counted laps done, so a leader just over the line made "-1L")
    ride(both, PLAYER, t, 82);
    const Seen over = look();
    REQUIRE(over.classification.size() >= 3);
    for (const int num : { 902, 903 }) {
        for (const auto& r : over.classification) {
            if (r.num != num) continue;
            CHECK_MESSAGE(r.gapLaps == 0, num << " at " << t << " s: " << r.gap << " ms, " << r.gapLaps << " laps");
            CHECK_MESSAGE((r.gap > 1000 && r.gap < 15000), num << " at " << t << " s: " << r.gap << " ms");
        }
    }

    for (auto* x : both) x->shutdown();
}

// One rider's classification row, or none
const Seen::Row* rowOf(const Seen& s, int num) {
    for (const auto& r : s.classification) if (r.num == num) return &r;
    return nullptr;
}

TEST_CASE("outside example: the sample races as the game does: from the gate, gaps set at timing points, penalties in") {
    // Compared with Thomas's 5 Nov race tape (28 Dec, after two bugs he found
    // in game): the game's riders leave at the gate drop and start over each
    // session; a rider's gap and place are set as they cross a timing point
    // (two splits and the line), against the leader's time at that point, and
    // hold until the next; time penalties go into both.
    PluginHost ours(dllPath());
    PluginHost sample(kSample);
    REQUIRE(ours.loaded());
    REQUIRE(sample.loaded());
    ours.writeSettingsFile(kSave, "[Settings]\nversion=11\n[StandingsHud]\nvisible=1\ndisplayRowCount=16\n");
    const float radius = TRACK / (2.0f * 3.14159265f);
    PluginHost* const both[] = { &ours, &sample };
    begin(both, PLAYER, kSave, radius);

    // On the grid nobody leaves, however long the player sits there
    for (auto* x : both) x->raceSessionState(RACE1, 256);
    float t = 0.0f;
    ride(both, PLAYER, t, 20);
    const Seen grid = look();
    REQUIRE(!grid.positions.empty());
    for (const auto& q : grid.positions) CHECK_MESSAGE(q.trackPos < 0.001f, q.num << " left before the gate: " << q.trackPos);
    for (const auto& r : grid.classification) CHECK(r.gap == 0);

    // The gate drops. 25 s on, Ann and Ben are past the first split (each
    // third of the lap). The player, who rode on the grid, leads; gaps to
    // the leader at the same point differ by the riders' own split times:
    // Ben off the line 1.5 s after Ann and 2% slower
    for (auto* x : both) x->raceSessionState(RACE1, 16);
    ride(both, PLAYER, t, 50);
    const auto gapOf = [](const Seen& s, int num) { const Seen::Row* r = rowOf(s, num); return r ? r->gap : -1; };
    const int benAtSplit = static_cast<int>((1.5f + sampleLap(1) / 3.0f - sampleLap(0) / 3.0f) * 1000.0f);
    const Seen split1 = look();
    const int benBehindAnn = gapOf(split1, 902) - gapOf(split1, 901);
    CHECK_MESSAGE(std::abs(benBehindAnn - benAtSplit) <= 2, benBehindAnn << " ms, the split says " << benAtSplit);
    // ...and his gap holds until he crosses the next one
    ride(both, PLAYER, t, 4);
    CHECK(gapOf(look(), 902) == gapOf(split1, 902));

    // Fay's 3 s penalty (at 30 s) is in her gap: at 42 s she and Eve are
    // both past the first split
    ride(both, PLAYER, t, 30);
    const Seen fined = look();
    const int fayBehindEve = gapOf(fined, 906) - gapOf(fined, 905);
    const int fayAtSplit = static_cast<int>((7.5f + sampleLap(5) / 3.0f + 3.0f - 6.0f - sampleLap(4) / 3.0f) * 1000.0f);
    CHECK_MESSAGE(std::abs(fayBehindEve - fayAtSplit) <= 2, fayBehindEve << " ms, the split with her penalty says " << fayAtSplit);

    // A new session: the riders start over, as the game's do
    ride(both, PLAYER, t, 60);   // 72 s: Ann one lap down
    const Seen before = look();
    REQUIRE(rowOf(before, 901) != nullptr);
    CHECK(rowOf(before, 901)->laps == 1);
    for (auto* x : both) x->session(RACE1 + 1, 8, 0);
    ride(both, PLAYER, t, 2);
    const Seen after = look();
    REQUIRE(rowOf(after, 901) != nullptr);
    CHECK(rowOf(after, 901)->laps == 0);
    for (auto* x : both) x->shutdown();
}

TEST_CASE("outside example: the sample skips the player's number, restarts per event, and steps aside for real riders") {
    PluginHost ours(dllPath());
    PluginHost sample(kSample);
    REQUIRE(ours.loaded());
    REQUIRE(sample.loaded());
    ours.writeSettingsFile(kSave, "[Settings]\nversion=11\n[StandingsHud]\nvisible=1\ndisplayRowCount=16\nnameMode=2\n");
    const float radius = TRACK / (2.0f * 3.14159265f);
    PluginHost* const both[] = { &ours, &sample };

    // The player rides with 901, the sample's first number: it takes another
    constexpr int MINE = 901;
    begin(both, MINE, kSave, radius);
    float t = 0.0f;
    ride(both, MINE, t, 40);
    CHECK(ours.raceEntryKind(MINE) == 2);
    CHECK(ours.raceEntryKind(907) == 1);
    CHECK_MESSAGE(has(ours.hudStringRows("standings_hud"), "Sample Ann"), joined(ours.hudStringRows("standings_hud")));
    const Seen first = look();
    REQUIRE(first.opened);
    CHECK(first.header.sections[MRP3_SECTION_ENTRIES].count == 6);

    // A new event: a new generation, and the sample publishes again
    for (auto* h : both) {
        h->eventInit("Round", "Alice", TRACK, 2, "Test 450", "MX1", "round");
        h->raceEvent("Round");
        h->session(RACE1, 8, 0);
        h->addEntry(MINE, "Alice");
        h->runInit(RACE1);
        h->runStart();
    }
    t = 0.0f;
    ride(both, MINE, t, 40);
    const Seen second = look();
    CHECK(second.header.generation != first.header.generation);
    CHECK(second.header.sections[MRP3_SECTION_CLASSIFICATION].count == 7);

    // A real rider joins the game's field: the sample says "no race on"
    for (auto* h : both) h->addEntry(77, "Bob");
    ride(both, MINE, t, 10);
    CHECK(look().header.sections[MRP3_SECTION_CLASSIFICATION].count == 0);
    CHECK(ours.raceEntryKind(907) == 0);

    for (auto* x : both) x->shutdown();
}

TEST_CASE("outside example: the sample's riders move on the Map with every frame, not in 100 ms steps") {
    // Thomas saw them step on the Map and the Radar: the reader took positions
    // with its 100 ms tick, out of step with a 10 Hz writer, so a rider jumped
    // 2-4 m at a time, now and then twice as far. Positions now come with each
    // of the game's own batches (one a frame), and the sample writes them on
    // every telemetry call (100 Hz): a rider moves between nearly every two
    // frames 10 ms apart, as the game's own do.
    PluginHost ours(dllPath());
    PluginHost sample(kSample);
    REQUIRE(ours.loaded());
    REQUIRE(sample.loaded());
    auto drawn = ours.sym<int (*)(int, float*, float*)>("MXBMRP3_Test_MapReliefRider");
    REQUIRE(drawn);
    ours.writeSettingsFile(kSave, "[Settings]\nversion=11\n[MapHud]\nvisible=1\nrotateToPlayer=0\nzoomEnabled=0\n");
    const float radius = TRACK / (2.0f * 3.14159265f);
    PluginHost* const both[] = { &ours, &sample };
    begin(both, PLAYER, kSave, radius);
    float t = 0.0f;
    ride(both, PLAYER, t, 20);   // ten seconds in: everyone on the track

    // Frames 10 ms apart for 400 ms, as the game sends them: telemetry, the
    // game's position batch, a draw
    int frames = 0, moved = 0;
    float last = 0.0f;
    bool seen = false;
    for (int frame = 0; frame < 40; ++frame) {
        t += 0.01f;
        const float pos = t / PLAYER_LAP - static_cast<float>(static_cast<int>(t / PLAYER_LAP));
        for (auto* h : both) {
            h->telemetry(26.0f, 3, t, pos);
            h->raceTrackPosition({ { .num = PLAYER, .trackPos = pos } });
        }
        ours.drawWithState(0);
        Sleep(10);
        float y = 0.0f;
        if (!drawn(901, &y, nullptr)) continue;
        ++frames;
        if (seen && std::fabs(y - last) > 1e-6f) ++moved;   // a frame's ride is ~1e-4 here
        last = y;
        seen = true;
    }
    REQUIRE_MESSAGE(frames >= 30, "Ann on the Map in " << frames << " of 40 frames");
    CHECK_MESSAGE(moved >= frames * 3 / 4, "Ann moved between " << moved << " of " << frames - 1
                  << " frames (100 ms steps move in about 4)");

    for (auto* x : both) x->shutdown();
}

TEST_CASE("outside example: outside a race the sample orders by best lap, as the game does") {
    // Thomas, in Testing: the deck (best laps outside races) and the legacy
    // Standings (the gaps the data carries) disagreed, because the sample sent
    // race order and race gaps in every session. The game orders a practice by
    // best lap with gaps to the fastest, so the sample does too.
    PluginHost ours(dllPath());
    PluginHost sample(kSample);
    REQUIRE(ours.loaded());
    REQUIRE(sample.loaded());
    ours.writeSettingsFile(kSave, "[Settings]\nversion=11\n[StandingsHud]\nvisible=1\ndisplayRowCount=16\nnameMode=2\n");
    const float radius = TRACK / (2.0f * 3.14159265f);
    PluginHost* const both[] = { &ours, &sample };
    begin(both, PLAYER, kSave, radius, /*eventType=*/1, /*session=*/1);
    float t = 0.0f;
    // The game (5 and 12 Nov tapes, every practice and warmup classification)
    // never orders by track position outside a race: those without a best
    // lap go below by race number, their gap minus the fastest lap (0 while
    // nobody has one). At 40 s nobody has a lap, Ann leads on the track.
    const auto orderOf = [](const Seen& s) {
        std::string o;
        for (const auto& r : s.classification) o += std::to_string(r.num) + ":" + std::to_string(r.gap) + " ";
        return o;
    };
    ride(both, PLAYER, t, 80);
    const Seen none = look();
    const std::vector<int> byNumber = { PLAYER, 901, 902, 903, 904, 905, 906 };
    REQUIRE_MESSAGE(none.classification.size() == byNumber.size(), orderOf(none));
    for (size_t k = 0; k < byNumber.size(); ++k) {
        CHECK_MESSAGE(none.classification[k].num == byNumber[k], orderOf(none));
        CHECK_MESSAGE(none.classification[k].gap == 0, orderOf(none));
    }
    // 61 s: only Ann has a lap
    ride(both, PLAYER, t, 42);
    const Seen one = look();
    const std::vector<int> annFirst = { 901, PLAYER, 902, 903, 904, 905, 906 };
    REQUIRE_MESSAGE(one.classification.size() == annFirst.size(), orderOf(one));
    for (size_t k = 0; k < annFirst.size(); ++k) CHECK_MESSAGE(one.classification[k].num == annFirst[k], orderOf(one));
    for (size_t k = 1; k < annFirst.size(); ++k)
        CHECK_MESSAGE(one.classification[k].gap == -static_cast<int>(sampleLap(0) * 1000.0f), orderOf(one));
    ride(both, PLAYER, t, 38);   // 80 s: everyone a best lap, nobody retired yet

    const Seen a = look();
    REQUIRE(a.opened);
    std::string order;
    for (const auto& r : a.classification) order += std::to_string(r.num) + ":" + std::to_string(r.gap) + "/" +
                                                    std::to_string(r.gapLaps) + " ";
    // Best laps 60.0, 61.2, the player's 62.2, then 62.5, 63.8, 65.2, 66.5
    const std::vector<int> want = { 901, 902, PLAYER, 903, 904, 905, 906 };
    REQUIRE_MESSAGE(a.classification.size() == want.size(), order);
    for (size_t k = 0; k < want.size(); ++k) CHECK_MESSAGE(a.classification[k].num == want[k], order);
    const int ann = static_cast<int>(sampleLap(0) * 1000.0f);
    CHECK_MESSAGE(std::abs(a.classification[1].gap - (static_cast<int>(sampleLap(1) * 1000.0f) - ann)) <= 1, order);
    CHECK_MESSAGE(a.classification[2].gap == static_cast<int>(PLAYER_LAP * 1000.0f) - ann, order);   // the player's own best, from the game
    for (const auto& r : a.classification) CHECK_MESSAGE(r.gapLaps == 0, order);

    // ...and the Standings read it in that order
    const auto rows = ours.hudStringRows("standings_hud");
    const int ben = indexOf(rows, "Sample Ben"), me = indexOf(rows, "Alice"), cal = indexOf(rows, "Sample Cal");
    REQUIRE((ben >= 0 && me >= 0 && cal >= 0));
    CHECK(rows[static_cast<size_t>(ben)].y < rows[static_cast<size_t>(me)].y);
    CHECK(rows[static_cast<size_t>(me)].y < rows[static_cast<size_t>(cal)].y);

    for (auto* x : both) x->shutdown();
}

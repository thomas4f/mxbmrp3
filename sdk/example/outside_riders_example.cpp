// ============================================================================
// sdk/example/outside_riders_example.cpp - a sample outside riders WRITER (MIT)
//
// A complete MX Bikes plugin that invents six riders and publishes them in
// MXBMRP3's outside riders block (sdk/mxbmrp3_outside_riders.h), filling EVERY
// part of the format: entries, the whole field's classification, track
// positions, vehicle data, and the event ring with laps, splits and one
// penalty. Copy what you need; delete what you don't (a section left at count
// 0 is simply "not sent"). The rules are in docs/outside-riders.md.
//
// THE RACE IT FAKES. Six riders ride at steady speeds (15 m/s for Ann, 2%
// slower for each one after her), leaving 1.5 s apart at the start of each
// session (a race's at the gate drop), so their lap times follow the track's
// length. Three show the rest of what the format carries: Dan pits on his
// second lap, Eve crashes just past the line from her second lap on (and
// lies still a moment), Fay takes a penalty at 30 s and retires at 100 s.
// In a race, places and gaps are set at timing points as the game sets
// them (two splits and the line): theirs from the clock, the player's from
// the game's own classification (laps) plus RaceTrackPosition (the fraction
// of this lap). In any other session (testing, practice, qualifying) they
// come from best laps, as the game orders those, the player's from the
// game's classification.
// Their world positions are that progress walked along the game's centerline
// (TrackCenterline), so a map draws them where the order says they are.
//
// It writes only while the game's field is the player alone (offline, or a
// game the player hosts alone): with anyone else in the game's field it
// publishes an empty classification, which MXBMRP3 reads as "no race on".
//
// Build (either):
//   x86_64-w64-mingw32-g++ -std=c++17 -O2 -shared -static -I<dir of mxb_api.h>
//       -I<dir of mxbmrp3_outside_riders.h> outside_riders_example.cpp
//       -o mxbmrp3_outside_example.dlo
//   cl /std:c++17 /O2 /LD /I... outside_riders_example.cpp /Fe:mxbmrp3_outside_example.dlo
// and drop the .dlo in the game's plugins folder beside mxbmrp3.dlo.
//
// MXBMRP3's tests build and load this very file beside MXBMRP3
// (tests/integration/tests/outside_example_test.cpp), so it stays correct.
//
// Copyright (c) 2026 MXBMRP3 contributors. MIT License: see LICENSE.
// ============================================================================
#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "mxb_api.h"                  // PiBoSo's plugin header (the game's structs)
#include "mxbmrp3_outside_riders.h"   // MXBMRP3's format

namespace {

constexpr int RIDERS = 6;
constexpr int CAP = 8;          // room per section (at most 50)
constexpr int RING = 64;        // event ring slots
constexpr int FIRST_NUM = 901;  // our race numbers: 901..906, skipping the player's
const char* const NAMES[RIDERS] = { "Sample Ann", "Sample Ben", "Sample Cal",
                                    "Sample Dan", "Sample Eve", "Sample Fay" };

// The block: the header, then each section's array, then the ring. Any layout
// works as long as the header's offsets say where things are.
struct Block {
    MRP3_OutsideHeader header;
    SPluginsRaceAddEntry_t entries[CAP];
    SPluginsRaceClassificationEntry_t classification[CAP + 1];   // the player too
    SPluginsRaceTrackPosition_t positions[CAP];
    SPluginsRaceVehicleData_t vehicles[CAP];
    MRP3_OutsideRecord ring[RING];
};

// --- what the game tells us ---------------------------------------------------
char g_bike[100] = "";
char g_category[100] = "";
bool g_waitingForPlayer = false;   // after EventInit: the next active entry is the player
int g_player = -1;                 // the player's race number
int g_otherEntries = 0;            // other active riders in the GAME's field
int g_session = 0;
int g_sessionState = 0;            // 16 = in progress (a race: from the gate drop)
int g_eventType = 0;               // EventInit's m_iType: 1 = testing, 2 = race, 4 = straight rhythm
int g_playerBest = -1;             // the player's best lap from the game's own classification, ms
int g_playerLaps = 0;              // from the game's classification
float g_playerTrackPos = 0.0f;     // 0..1 of this lap, from RaceTrackPosition
bool g_running = false;            // RunStart .. RunStop
float g_clock = 0.0f;              // seconds ridden since the first RunStart
constexpr int PLAYER_POINTS = 3 * 200;   // the player's timing points, 200 laps' worth
float g_playerCross[PLAYER_POINTS] = {};  // g_clock as the player crossed each
int g_playerPoint = 0;                   // the last one crossed

// The centerline, for world positions
constexpr int MAX_SEGMENTS = 2048;
SPluginsTrackSegment_t g_segments[MAX_SEGMENTS];
int g_numSegments = 0;
float g_trackLength = 0.0f;
float g_startFinish = 0.0f;         // metres along the centerline where trackPos is 0 (the line)

// --- the block ---------------------------------------------------------------------
HANDLE g_mapping = nullptr;
Block* g_block = nullptr;
bool g_gaveUp = false;
int g_splitsDone[RIDERS] = {};     // line crossings the ring has been told, per rider
bool g_penaltySent = false;
bool g_retireSent = false;

constexpr int PITS = 3, CRASHES = 4, RETIRES = 5;   // Dan, Eve, Fay
constexpr float RETIRE_AT = 100.0f;                  // seconds

// Each rider rides the track at their own steady speed, 15 m/s (54 km/h, an
// average MX pace) for Ann and 2% slower for each one after her, so the lap
// time follows the track. They leave the line 1.5 s apart.
constexpr float BASE_SPEED = 15.0f;     // m/s
constexpr float START_GAP = 1.5f;       // seconds between riders at the start
float speedOf(int i) { return BASE_SPEED * (1.0f - 0.02f * static_cast<float>(i)); }
float lapTime(int i) { return (g_trackLength > 0.0f ? g_trackLength : 900.0f) / speedOf(i); }

// The game times a race at its timing points, three a lap here (two splits
// and the line, at each third): a rider's gap and place are set as they
// cross one, against the leader's time at that same point, and hold until
// the next. Point k of rider i is crossed at:
constexpr int POINTS = 3;
float crossAt(int i, int k) {
    return START_GAP * static_cast<float>(i) + static_cast<float>(k) / POINTS * lapTime(i);
}
float progressAt(int i, float clock) {
    const float ridden = clock - START_GAP * static_cast<float>(i);
    return ridden > 0.0f ? ridden / lapTime(i) : 0.0f;
}

// A race goes by laps and gaps on track, everything else (testing, practice,
// qualifying) by best lap, as the game's classification does
bool raceSession() {
    return (g_eventType == 2 && g_session >= 6) || (g_eventType == 4 && g_session >= 2);
}

// The riders ride from the start of each session, as the game's do
void restart() {
    g_clock = 0.0f;
    g_playerPoint = 0;
    g_penaltySent = false;
    g_retireSent = false;
    for (int i = 0; i < RIDERS; ++i) g_splitsDone[i] = 0;
}

int numberOf(int i) {
    const int n = FIRST_NUM + i;
    return n == g_player ? FIRST_NUM + RIDERS + i : n;   // never the player's number
}

// First creator wins: if another plugin made the block, write nothing.
bool open() {
    if (g_block) return true;
    if (g_gaveUp) return false;
    char name[64];
    std::snprintf(name, sizeof(name), MRP3_OUTSIDE_NAME_FMT, static_cast<unsigned long>(GetCurrentProcessId()));
    g_mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Block), name);
    if (!g_mapping || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (g_mapping) CloseHandle(g_mapping);
        g_mapping = nullptr;
        g_gaveUp = true;
        return false;
    }
    g_block = static_cast<Block*>(MapViewOfFile(g_mapping, FILE_MAP_WRITE, 0, 0, sizeof(Block)));
    if (!g_block) {
        CloseHandle(g_mapping);
        g_mapping = nullptr;
        g_gaveUp = true;
        return false;
    }
    std::memset(g_block, 0, sizeof(Block));
    MRP3_OutsideHeader& h = g_block->header;
    h.magic = MRP3_OUTSIDE_MAGIC;
    h.version = MRP3_OUTSIDE_VERSION;
    h.headerSize = sizeof(MRP3_OutsideHeader);
    h.blockSize = sizeof(Block);
    h.game = MRP3_GAME_MXBIKES;
    h.interfaceVersion = MRP3_MXBIKES_INTERFACE;
    std::snprintf(h.writerName, sizeof(h.writerName), "%s", "MXBMRP3 sample writer");
    h.generation = static_cast<uint32_t>(GetTickCount64());
    auto section = [&](int s, size_t offset, size_t elemSize, uint32_t capacity) {
        h.sections[s].offset = static_cast<uint32_t>(offset);
        h.sections[s].elemSize = static_cast<uint32_t>(elemSize);
        h.sections[s].capacity = capacity;
        h.sections[s].count = 0;
    };
    section(MRP3_SECTION_ENTRIES, offsetof(Block, entries), sizeof(SPluginsRaceAddEntry_t), CAP);
    section(MRP3_SECTION_CLASSIFICATION, offsetof(Block, classification), sizeof(SPluginsRaceClassificationEntry_t), CAP + 1);
    section(MRP3_SECTION_TRACK_POSITIONS, offsetof(Block, positions), sizeof(SPluginsRaceTrackPosition_t), CAP);
    section(MRP3_SECTION_VEHICLE_DATA, offsetof(Block, vehicles), sizeof(SPluginsRaceVehicleData_t), CAP);
    h.ringOffset = static_cast<uint32_t>(offsetof(Block, ring));
    h.ringCapacity = RING;
    return true;
}

void close() {
    if (g_block) UnmapViewOfFile(g_block);
    if (g_mapping) CloseHandle(g_mapping);
    g_block = nullptr;
    g_mapping = nullptr;
}

// A seqlock counter step. InterlockedIncrement is a full memory barrier, so
// nothing written inside the section moves outside it.
void bump(uint32_t& counter) { InterlockedIncrement(reinterpret_cast<volatile LONG*>(&counter)); }

// One record into the ring: payload, then its number, then the count.
template <typename T> void push(uint32_t type, const T& payload) {
    static_assert(sizeof(T) <= sizeof(MRP3_OutsideRecord::payload), "record payload");
    MRP3_OutsideHeader& h = g_block->header;
    const uint64_t n = h.ringWritten;
    MRP3_OutsideRecord& r = g_block->ring[n % RING];
    r.type = type;
    r.size = sizeof(T);
    std::memset(r.payload, 0, sizeof(r.payload));
    std::memcpy(r.payload, &payload, sizeof(T));
    MemoryBarrier();
    r.number = n;
    MemoryBarrier();
    h.ringWritten = n + 1;
}

// Walk `d` metres along one segment (straight or arc), as MXBMRP3's map does.
void walk(float& x, float& z, float& headingDeg, const SPluginsTrackSegment_t& seg, float d) {
    const float h0 = headingDeg * 3.14159265f / 180.0f;
    if (seg.m_iType == 0 || std::fabs(seg.m_fRadius) < 0.01f) {
        x += std::sin(h0) * d;
        z += std::cos(h0) * d;
        return;
    }
    const float r = seg.m_fRadius, theta = d / r;
    x += r * (std::cos(h0) - std::cos(h0 + theta));
    z += r * (std::sin(h0 + theta) - std::sin(h0));
    headingDeg += theta * 180.0f / 3.14159265f;
}

// A point `metres` along the centerline (wrapped), walked from the first
// segment's start: the game gives the start of segment 0 as the origin.
bool pointAt(float metres, float& x, float& z, float& yawDeg, float& y) {
    if (g_numSegments == 0 || g_trackLength <= 0.0f) return false;
    metres = std::fmod(metres, g_trackLength);
    if (metres < 0.0f) metres += g_trackLength;
    x = g_segments[0].m_afStart[0];
    z = g_segments[0].m_afStart[1];
    yawDeg = g_segments[0].m_fAngle;
    for (int s = 0; s < g_numSegments; ++s) {
        const SPluginsTrackSegment_t& seg = g_segments[s];
        const bool here = metres <= seg.m_fLength || s + 1 == g_numSegments;
        walk(x, z, yawDeg, seg, here ? metres : seg.m_fLength);
        y = seg.m_fHeight;
        if (here) return true;
        metres -= seg.m_fLength;
    }
    return false;
}

// On every telemetry call (100 times a second), while the player rides.
// Positions want that rate: MXBMRP3 shows them with each frame, so a slower
// writer's riders step. The rest could go slower, but is cheap to write.
void write() {
    if (!open()) return;
    MRP3_OutsideHeader& h = g_block->header;
    const bool race = g_player > 0 && g_otherEntries == 0;

    // Where everyone is, in laps
    float progress[RIDERS];
    for (int i = 0; i < RIDERS; ++i) progress[i] = progressAt(i, g_clock);
    const bool retired = g_clock >= RETIRE_AT;
    if (retired) progress[RETIRES] = progressAt(RETIRES, RETIRE_AT);   // where Fay stopped
    const float playerProgress = static_cast<float>(g_playerLaps) + g_playerTrackPos;
    // The player's own timing points, as they cross them (the riders' are known)
    for (int k = static_cast<int>(playerProgress * POINTS); g_playerPoint < k && g_playerPoint + 1 < PLAYER_POINTS;)
        g_playerCross[++g_playerPoint] = g_clock;
    // Send what the game would for this session (best-lap gaps go to the fastest)
    const bool byLaps = raceSession();
    auto bestOf = [&](int i) {
        if (i == RIDERS) return g_playerBest;
        return progress[i] >= 1.0f ? static_cast<int>(lapTime(i) * 1000.0f) : -1;
    };

    // --- the field: entries + classification, under fieldSeq ---------------
    bump(h.fieldSeq);   // odd: writing (an interlocked add is a full barrier)
    int entries = 0;
    for (int i = 0; race && i < RIDERS; ++i) {
        SPluginsRaceAddEntry_t& e = g_block->entries[entries++];
        std::memset(&e, 0, sizeof(e));
        e.m_iRaceNum = numberOf(i);
        std::snprintf(e.m_szName, sizeof(e.m_szName), "%s", NAMES[i]);
        std::snprintf(e.m_szBikeName, sizeof(e.m_szBikeName), "%s", g_bike);
        std::snprintf(e.m_szBikeShortName, sizeof(e.m_szBikeShortName), "%s", g_bike);
        std::snprintf(e.m_szCategory, sizeof(e.m_szCategory), "%s", g_category);
        e.m_iNumberOfGears = 5;
        e.m_iMaxRPM = 13000;
    }
    h.sections[MRP3_SECTION_ENTRIES].count = static_cast<uint32_t>(entries);

    // The whole field in the session's order, the player included (index RIDERS)
    int order[RIDERS + 1];
    int n = 0;
    if (race) {
        for (int i = 0; i <= RIDERS; ++i) order[n++] = i;
        auto prog = [&](int i) { return i == RIDERS ? playerProgress : progress[i]; };
        // The last timing point crossed, when, and the time penalty: a race
        // ranks by points crossed, then by who crossed the last one first,
        // penalties added, as the game does
        auto point = [&](int i) {
            return i == RIDERS ? g_playerPoint : static_cast<int>(progress[i] * POINTS);
        };
        auto penalty = [&](int i) { return i == RETIRES && g_penaltySent ? 3.0f : 0.0f; };
        auto crossed = [&](int i, int k) {
            if (i == RIDERS) return g_playerCross[k < PLAYER_POINTS ? k : PLAYER_POINTS - 1];
            return crossAt(i, k);
        };
        // Retired riders sort last, whatever their laps
        auto ahead = [&](int x, int y) {
            const bool rx = retired && x == RETIRES, ry = retired && y == RETIRES;
            if (rx != ry) return ry;
            if (byLaps) {
                if (point(x) != point(y)) return point(x) > point(y);
                return crossed(x, point(x)) + penalty(x) < crossed(y, point(y)) + penalty(y);
            }
            // Outside a race only best laps count, never where anyone is on
            // the track: riders without one yet go below, by race number
            const int bx = bestOf(x), by = bestOf(y);
            if ((bx > 0) != (by > 0)) return bx > 0;
            if (bx > 0 && bx != by) return bx < by;
            return (x == RIDERS ? g_player : numberOf(x)) < (y == RIDERS ? g_player : numberOf(y));
        };
        for (int a = 1; a < n; ++a)   // insertion sort, furthest first
            for (int b = a; b > 0 && ahead(order[b], order[b - 1]); --b) {
                const int t = order[b]; order[b] = order[b - 1]; order[b - 1] = t;
            }
        const int lead = order[0];
        const int fastest = bestOf(lead);
        for (int k = 0; k < n; ++k) {
            const int i = order[k];
            SPluginsRaceClassificationEntry_t& c = g_block->classification[k];
            std::memset(&c, 0, sizeof(c));
            const float p = prog(i);
            c.m_iRaceNum = i == RIDERS ? g_player : numberOf(i);
            c.m_iState = retired && i == RETIRES ? 3 : 0;   // 3 = retired
            const float lapFrac = p - std::floor(p);
            c.m_iPit = i == PITS && p >= 1.0f && p < 2.0f && lapFrac >= 0.40f && lapFrac < 0.55f ? 1 : 0;
            c.m_iPenalty = i == RETIRES && g_penaltySent ? 3000 : 0;
            c.m_iNumLaps = static_cast<int>(std::floor(p));
            if (byLaps) {
                // At the rider's last point: laps down = the leader's laps
                // past that point by then, else the time behind the leader
                // there. A leader just over the line is seconds ahead of the
                // riders behind, not a lap. No gap before the first point.
                const int k = point(i);
                const float at = crossed(i, k);
                int down = 0;
                while (k + POINTS * (down + 1) <= point(lead) && crossed(lead, k + POINTS * (down + 1)) < at) ++down;
                c.m_iGapLaps = down;
                c.m_iGap = down > 0 || k == 0 || i == lead ? 0
                         : static_cast<int>((at + penalty(i) - crossed(lead, k) - penalty(lead)) * 1000.0f);
            } else {
                const int best = bestOf(i);
                c.m_iGapLaps = 0;
                // As the game sends it: a rider without a best lap is minus
                // the fastest one (0 while nobody has one)
                c.m_iGap = fastest <= 0 ? 0 : best > 0 ? best - fastest : -fastest;
            }
            if (i < RIDERS && c.m_iNumLaps > 0) {
                c.m_iBestLap = static_cast<int>(lapTime(i) * 1000.0f);
                c.m_iBestLapNum = 0;
            } else {
                c.m_iBestLap = -1;    // the player's own row: MXBMRP3 takes it from the game
                c.m_iBestLapNum = -1;
            }
        }
    }
    h.sections[MRP3_SECTION_CLASSIFICATION].count = static_cast<uint32_t>(n);   // 0 = no race on
    bump(h.fieldSeq);   // even: done

    // --- motion: positions + vehicle data, under motionSeq ------------------
    bump(h.motionSeq);
    int moving = 0;
    for (int i = 0; race && i < RIDERS; ++i) {
        if (retired && i == RETIRES) continue;   // off the track
        float x = 0, z = 0, yaw = 0, y = 0;
        const float frac = progress[i] - std::floor(progress[i]);
        // trackPos counts from the start/finish line, which is not where the
        // centerline starts: walk from the line, or the world position and
        // trackPos disagree (MXBMRP3's Radar needs both to agree)
        if (!pointAt(g_startFinish + frac * g_trackLength, x, z, yaw, y)) break;   // no centerline yet
        SPluginsRaceTrackPosition_t& p = g_block->positions[moving];
        p.m_iRaceNum = numberOf(i);
        p.m_fPosX = x; p.m_fPosY = y; p.m_fPosZ = z;
        p.m_fYaw = yaw;
        p.m_fTrackPos = frac;
        const bool down = i == CRASHES && progress[i] > 1.0f && frac >= 0.02f && frac < 0.12f;
        p.m_iCrashed = down ? 1 : 0;
        SPluginsRaceVehicleData_t& v = g_block->vehicles[moving];
        v.m_iRaceNum = numberOf(i);
        v.m_iActive = 1;
        v.m_iRPM = 9000 + 300 * i;
        v.m_iGear = 3;
        v.m_fSpeedometer = down ? 0.0f : speedOf(i);
        v.m_fThrottle = 0.8f;
        v.m_fFrontBrake = 0.0f;
        v.m_fLean = 0.0f;
        ++moving;
    }
    h.sections[MRP3_SECTION_TRACK_POSITIONS].count = static_cast<uint32_t>(moving);
    h.sections[MRP3_SECTION_VEHICLE_DATA].count = static_cast<uint32_t>(moving);
    bump(h.motionSeq);

    // --- events: splits at a third and two thirds, laps, one penalty --------
    for (int i = 0; race && i < RIDERS; ++i) {
        const float t = lapTime(i);
        if (retired && i == RETIRES) continue;   // no more laps
        const int splitsNow = static_cast<int>(std::floor(progress[i] * POINTS));   // crossings so far
        while (g_splitsDone[i] < splitsNow) {
            const int crossing = g_splitsDone[i]++;
            const int lap = crossing / POINTS, point = crossing % POINTS;
            if (point < POINTS - 1) {
                SPluginsRaceSplit_t s = {};
                s.m_iSession = g_session; s.m_iRaceNum = numberOf(i); s.m_iLapNum = lap;
                s.m_iSplit = point; s.m_iSplitTime = static_cast<int>(t * 1000.0f * (point + 1) / 3.0f);
                push(MRP3_RECORD_SPLIT, s);
            } else {
                SPluginsRaceLap_t l = {};
                // m_iLapNum counts laps done (1 = the first); a split's is the lap in progress, from 0
                l.m_iSession = g_session; l.m_iRaceNum = numberOf(i); l.m_iLapNum = lap + 1;
                l.m_iInvalid = 0; l.m_iLapTime = static_cast<int>(t * 1000.0f);
                l.m_aiSplit[0] = static_cast<int>(t * 1000.0f / 3.0f);
                l.m_aiSplit[1] = static_cast<int>(t * 2000.0f / 3.0f);
                // 1 = this rider's best so far, 2 = the best of the whole field (we
                // know it: Ann laps fastest and the player's best can't be seen here)
                l.m_iBest = lap == 0 ? (i == 0 ? 2 : 1) : 0;
                push(MRP3_RECORD_LAP, l);
            }
        }
    }
    if (race && !g_penaltySent && g_clock >= 30.0f) {
        SPluginsRaceCommunication_t c = {};
        c.m_iSession = g_session; c.m_iRaceNum = numberOf(RETIRES);
        c.m_iCommunication = 2;   // penalty
        c.m_iOffence = 2;         // cutting
        c.m_iType = 0;
        c.m_iTime = 3;            // seconds, as the game sends it
        push(MRP3_RECORD_COMMUNICATION, c);
        g_penaltySent = true;
    }
    if (race && retired && !g_retireSent) {
        SPluginsRaceCommunication_t c = {};
        c.m_iSession = g_session; c.m_iRaceNum = numberOf(RETIRES);
        c.m_iCommunication = 1;   // change of state
        c.m_iState = 3;           // retired
        push(MRP3_RECORD_COMMUNICATION, c);
        g_retireSent = true;
    }

    ++h.heartbeat;   // we're alive
}

}  // namespace

extern "C" {

__declspec(dllexport) char* GetModID() { static char id[] = "mxbikes"; return id; }
__declspec(dllexport) int GetModDataVersion() { return 8; }
__declspec(dllexport) int GetInterfaceVersion() { return 9; }

__declspec(dllexport) int Startup(char*) { return 0; }   // telemetry at 100 Hz (1 = 50, 2 = 20, 3 = 10): smooth riders
__declspec(dllexport) void Shutdown() { close(); }

__declspec(dllexport) void EventInit(void* data, int size) {
    if (!data || size < static_cast<int>(sizeof(SPluginsBikeEvent_t))) return;
    const SPluginsBikeEvent_t* ev = static_cast<const SPluginsBikeEvent_t*>(data);
    std::snprintf(g_bike, sizeof(g_bike), "%s", ev->m_szBikeName);
    std::snprintf(g_category, sizeof(g_category), "%s", ev->m_szCategory);
    g_waitingForPlayer = true;
    g_player = -1;
    g_otherEntries = 0;
    g_playerLaps = 0;
    g_playerBest = -1;
    g_eventType = ev->m_iType;
    g_session = 0;
    g_sessionState = 0;
    restart();
    if (g_block) g_block->header.generation++;   // a new event: readers start over
}

__declspec(dllexport) void RunStart() { g_running = true; }

__declspec(dllexport) void RunStop() { g_running = false; }

__declspec(dllexport) void RunTelemetry(void*, int, float time, float) {
    static float last = -1.0f;
    // A race's clock runs from the gate drop, as the game's riders leave then
    // (the rest from the player's first RunStart)
    const bool green = !raceSession() || (g_sessionState & 16) != 0;
    if (g_running && green && last >= 0.0f && time > last && time - last < 1.0f) g_clock += time - last;
    last = time;
    if (g_running) write();
}

__declspec(dllexport) void TrackCenterline(int count, SPluginsTrackSegment_t* segments, void* raceData) {
    g_numSegments = 0;
    g_trackLength = 0.0f;
    // raceData: floats, metres along the centerline: start/finish, split 1, split 2, ...
    g_startFinish = raceData ? static_cast<const float*>(raceData)[0] : 0.0f;
    for (int i = 0; segments && i < count && i < MAX_SEGMENTS; ++i) {
        g_segments[g_numSegments++] = segments[i];
        g_trackLength += segments[i].m_fLength;
    }
}

__declspec(dllexport) void RaceSession(void* data, int size) {
    if (!data || size < static_cast<int>(sizeof(SPluginsRaceSession_t))) return;
    const SPluginsRaceSession_t* s = static_cast<const SPluginsRaceSession_t*>(data);
    if (s->m_iSession != g_session) restart();
    g_session = s->m_iSession;
    g_sessionState = s->m_iSessionState;
}

__declspec(dllexport) void RaceSessionState(void* data, int size) {
    if (!data || size < static_cast<int>(sizeof(SPluginsRaceSessionState_t))) return;
    const SPluginsRaceSessionState_t* s = static_cast<const SPluginsRaceSessionState_t*>(data);
    if (s->m_iSession == g_session) g_sessionState = s->m_iSessionState;
}

__declspec(dllexport) void RaceAddEntry(void* data, int size) {
    if (!data || size < static_cast<int>(sizeof(SPluginsRaceAddEntry_t))) return;
    const SPluginsRaceAddEntry_t* e = static_cast<const SPluginsRaceAddEntry_t*>(data);
    if (e->m_iUnactive) return;
    if (g_waitingForPlayer) { g_player = e->m_iRaceNum; g_waitingForPlayer = false; return; }
    if (e->m_iRaceNum != g_player) ++g_otherEntries;
}

__declspec(dllexport) void RaceRemoveEntry(void* data, int size) {
    if (!data || size < static_cast<int>(sizeof(int))) return;
    if (*static_cast<const int*>(data) != g_player && g_otherEntries > 0) --g_otherEntries;
}

__declspec(dllexport) void RaceClassification(void* data, int size, void* array, int elemSize) {
    if (!data || size < static_cast<int>(sizeof(SPluginsRaceClassification_t))) return;
    if (!array || elemSize < static_cast<int>(sizeof(SPluginsRaceClassificationEntry_t))) return;
    // Only the player's laps are needed from the game's own field
    const int count = static_cast<const SPluginsRaceClassification_t*>(data)->m_iNumEntries;
    const unsigned char* p = static_cast<const unsigned char*>(array);
    for (int i = 0; i < count; ++i) {
        const SPluginsRaceClassificationEntry_t* c =
            reinterpret_cast<const SPluginsRaceClassificationEntry_t*>(p + static_cast<size_t>(i) * elemSize);
        if (c->m_iRaceNum == g_player) { g_playerLaps = c->m_iNumLaps; g_playerBest = c->m_iBestLap; break; }
    }
}

__declspec(dllexport) void RaceTrackPosition(int count, void* array, int elemSize) {
    if (!array || elemSize < static_cast<int>(sizeof(SPluginsRaceTrackPosition_t))) return;
    const unsigned char* p = static_cast<const unsigned char*>(array);
    for (int i = 0; i < count; ++i) {
        const SPluginsRaceTrackPosition_t* t =
            reinterpret_cast<const SPluginsRaceTrackPosition_t*>(p + static_cast<size_t>(i) * elemSize);
        if (t->m_iRaceNum == g_player) { g_playerTrackPos = t->m_fTrackPos; break; }
    }
}

}  // extern "C"

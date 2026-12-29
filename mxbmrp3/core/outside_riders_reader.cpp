// ============================================================================
// core/outside_riders_reader.cpp
// See outside_riders_reader.h. State thread only.
// ============================================================================
#include "outside_riders_reader.h"

#include "../game/game_config.h"
#include "outside_riders.h"
#include "plugin_data.h"
#include "plugin_manager.h"
#include "../diagnostics/logger.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>

namespace OutsideRiders {

// Built only where it can be used: MSVC's /W4 /WX stops on an unreferenced
// local function, so a game without the feature gets the empty answers below.
#if GAME_HAS_OUTSIDE_RIDERS
namespace {

constexpr ULONGLONG TICK_MS = 100;        // entries and classification: their own pace
                                          // (positions follow each game batch: readMotion)
constexpr ULONGLONG OPEN_RETRY_MS = 2000; // looking for a block that is not there
constexpr ULONGLONG STALE_MS = 1500;      // heartbeat standing this long: the writer stopped
constexpr uint32_t MAX_RING = MRP3_OUTSIDE_MAX_RING;
constexpr int COPY_TRIES = 3;

// mt-plain: all of these belong to the state thread (tick, the merge from the
// classification callback, and the sinks that ask, all on that thread).
HANDLE g_mapping = nullptr;
const unsigned char* g_view = nullptr;
size_t g_viewSize = 0;
ULONGLONG g_nextTick = 0;
ULONGLONG g_nextOpen = 0;
bool g_loggedAttach = false;
uint32_t g_loggedRejects = 0;   // each reason logged once per attach (bit per Reject)
bool g_loggedRing = false;       // ring trouble logged once per generation

uint32_t g_heartbeat = 0;
bool g_seenHeartbeat = false;
ULONGLONG g_heartbeatAt = 0;

bool g_active = false;
bool g_seen = false;
bool g_haveGeneration = false;
uint32_t g_generation = 0;
uint64_t g_ringRead = 0;

// The riders we added to PluginData, as we added them
int g_oursCount = 0;
Unified::RaceEntryData g_ours[MAX_ROWS];

Field g_field;        // the last good read: what the merge uses
Field g_candidate;    // the read in progress
Unified::TrackPositionData g_positions[MAX_ROWS];   // our riders' last good positions
int g_positionCount = 0;
alignas(8) unsigned char g_copy[MAX_BLOCK];

#if defined(MXBMRP3_TEST_BUILD)
alignas(8) unsigned char g_testBlock[MAX_BLOCK] = {};
size_t g_testSize = 0;
bool g_testFed = false;
#endif

// The block's bytes as mapped (or the test stand-in), and how many there are.
const unsigned char* source(size_t& n) {
#if defined(MXBMRP3_TEST_BUILD)
    if (g_testFed) { n = g_testSize; return g_testBlock; }
#endif
    n = g_viewSize;
    return g_view;
}

bool open() {
    char name[64];
    std::snprintf(name, sizeof(name), MRP3_OUTSIDE_NAME_FMT, static_cast<unsigned long>(GetCurrentProcessId()));
    HANDLE mapping = OpenFileMappingA(FILE_MAP_READ, FALSE, name);
    if (!mapping) return false;
    // The whole section, then its real size: every offset is bounded by it
    const void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    MEMORY_BASIC_INFORMATION info = {};
    if (!view || VirtualQuery(view, &info, sizeof(info)) == 0 ||
        info.RegionSize < sizeof(MRP3_OutsideHeader)) {
        if (view) UnmapViewOfFile(view);
        CloseHandle(mapping);
        return false;
    }
    g_mapping = mapping;
    g_view = static_cast<const unsigned char*>(view);
    g_viewSize = info.RegionSize < MAX_BLOCK ? info.RegionSize : MAX_BLOCK;
    return true;
}

uint32_t liveU32(const unsigned char* src, size_t offset) {
    return *reinterpret_cast<const volatile uint32_t*>(src + offset);
}
uint64_t liveU64(const unsigned char* src, size_t offset) {
    return *reinterpret_cast<const volatile uint64_t*>(src + offset);
}

// A consistent copy of the block: fieldSeq and motionSeq each even and the
// same before and after.
// Returns the bytes copied, 0 when the writer was mid-write every try.
size_t copyBlock(const unsigned char* src, size_t n) {
    const uint32_t declared = liveU32(src, offsetof(MRP3_OutsideHeader, blockSize));
    const size_t size = declared < n ? declared : n;
    if (size < sizeof(MRP3_OutsideHeader)) return 0;
    for (int attempt = 0; attempt < COPY_TRIES; ++attempt) {
        const uint32_t field = liveU32(src, offsetof(MRP3_OutsideHeader, fieldSeq));
        const uint32_t motion = liveU32(src, offsetof(MRP3_OutsideHeader, motionSeq));
        if ((field | motion) & 1u) continue;
        std::atomic_thread_fence(std::memory_order_acquire);
        std::memcpy(g_copy, src, size);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (liveU32(src, offsetof(MRP3_OutsideHeader, fieldSeq)) == field &&
            liveU32(src, offsetof(MRP3_OutsideHeader, motionSeq)) == motion) {
            return size;
        }
    }
    return 0;
}

// The writer's positions, fresh for each of the game's own position batches
// (one a frame), so outside riders move as smoothly as the writer writes
// them: the header and the positions section only, ~1.6 KB, under motionSeq.
// The field they belong to is the tick's. Mid-write, a header that changed,
// or a new generation (the tick's to take): the last positions stand.
void readMotion() {
    size_t n = 0;
    const unsigned char* src = source(n);
    if (!src) return;
    for (int attempt = 0; attempt < COPY_TRIES; ++attempt) {
        const uint32_t motion = liveU32(src, offsetof(MRP3_OutsideHeader, motionSeq));
        if (motion & 1u) continue;
        std::atomic_thread_fence(std::memory_order_acquire);
        MRP3_OutsideHeader h;
        if (checkHeader(src, n, h) != Reject::None || h.generation != g_generation ||
            !sectionFits(h, MRP3_SECTION_TRACK_POSITIONS, sizeof(SPluginsRaceTrackPosition_t))) {
            return;
        }
        const MRP3_OutsideSection& ps = h.sections[MRP3_SECTION_TRACK_POSITIONS];
        std::memcpy(g_copy, &h, sizeof(h));
        std::memcpy(g_copy + ps.offset, src + ps.offset, ps.count * sizeof(SPluginsRaceTrackPosition_t));
        std::atomic_thread_fence(std::memory_order_acquire);
        if (liveU32(src, offsetof(MRP3_OutsideHeader, motionSeq)) == motion) {
            g_positionCount = parseMotion(g_copy, g_field, g_positions, MAX_ROWS);
            return;
        }
    }
}

int findOurs(int raceNum) {
    for (int i = 0; i < g_oursCount; ++i) if (g_ours[i].raceNum == raceNum) return i;
    return -1;
}

void removeAll() {
    for (int i = 0; i < g_oursCount; ++i) PluginManager::getInstance().handleRaceRemoveEntry(g_ours[i].raceNum);
    g_oursCount = 0;
    g_positionCount = 0;
    g_active = false;
}

// Our riders made to match the writer's entries table
void applyEntries(const Field& f) {
    for (int i = 0; i < g_oursCount;) {
        bool still = false;
        for (int k = 0; k < f.entryCount && !still; ++k) still = f.entries[k].raceNum == g_ours[i].raceNum;
        if (still) { ++i; continue; }
        PluginManager::getInstance().handleRaceRemoveEntry(g_ours[i].raceNum);
        g_ours[i] = g_ours[--g_oursCount];
    }
    for (int k = 0; k < f.entryCount; ++k) {
        Unified::RaceEntryData e = f.entries[k];
        const int at = findOurs(e.raceNum);
        if (at >= 0 && std::memcmp(&g_ours[at], &e, sizeof(e)) == 0) continue;
        PluginManager::getInstance().handleRaceAddEntry(&e);
        if (at >= 0) g_ours[at] = e;
        else g_ours[g_oursCount++] = e;
    }
}

// The ring from where we left off: laps, splits and penalties of OUR riders.
// Lapped by the writer, or a slot rewritten under us: start again from now.
void readRing(const unsigned char* src, size_t n, const MRP3_OutsideHeader& h) {
    const uint32_t cap = h.ringCapacity;
    if (cap == 0) return;   // no ring: no events
    if (cap > MAX_RING || h.ringOffset < h.headerSize ||
        static_cast<uint64_t>(h.ringOffset) + static_cast<uint64_t>(cap) * sizeof(MRP3_OutsideRecord) > n) {
        if (!g_loggedRing) {
            g_loggedRing = true;
            DEBUG_WARN_F("Outside riders: event ring ignored (%u slots at offset %u; at most %u, inside the block)",
                         cap, h.ringOffset, MAX_RING);
        }
        return;
    }
    const uint64_t written = liveU64(src, offsetof(MRP3_OutsideHeader, ringWritten));
    if (written < g_ringRead || written - g_ringRead > cap) {
        if (written != g_ringRead && !g_loggedRing) {
            g_loggedRing = true;
            DEBUG_WARN("Outside riders: lost track of the event ring, reading on from now");
        }
        g_ringRead = written;
        return;
    }
    std::atomic_thread_fence(std::memory_order_acquire);
    PluginManager& pm = PluginManager::getInstance();
    for (; g_ringRead < written; ++g_ringRead) {
        const size_t at = h.ringOffset + static_cast<size_t>(g_ringRead % cap) * sizeof(MRP3_OutsideRecord);
        MRP3_OutsideRecord rec;
        std::memcpy(&rec, src + at, sizeof(rec));
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint64_t after = liveU64(src, at + offsetof(MRP3_OutsideRecord, number));
        // The writer sets a slot's number LAST, so a slot it has started to
        // overwrite (record g_ringRead + cap) still shows our number while its
        // payload changes: the count, read after the copy, tells.
        const uint64_t nowWritten = liveU64(src, offsetof(MRP3_OutsideHeader, ringWritten));
        if (rec.number != g_ringRead || after != g_ringRead || nowWritten - g_ringRead >= cap) {
            if (!g_loggedRing) {
                g_loggedRing = true;
                DEBUG_WARN("Outside riders: an event was overwritten while read, reading on from now");
            }
            g_ringRead = nowWritten;
            return;
        }
        Unified::RaceLapData lap;
        Unified::RaceSplitData split;
        Unified::RaceCommunicationData comm;
        if (toLap(rec, lap)) {
            if (findOurs(lap.raceNum) >= 0) pm.handleRaceLap(&lap);
        } else if (toSplit(rec, split)) {
            if (findOurs(split.raceNum) >= 0) pm.handleRaceSplit(&split);
        } else if (toCommunication(rec, comm)) {
            if (findOurs(comm.raceNum) >= 0) pm.handleRaceCommunication(&comm);
        }
    }
}

// The game's field is the player alone, live: the only place outside riders join.
bool eligible(int& playerNum) {
    const PluginData& pd = PluginData::getInstance();
    playerNum = pd.getPlayerRaceNum();
    if (playerNum < 0 || pd.isWaitingForPlayerEntry()) return false;
    // A replay (the game says so only by its draw state): not a live field
    if (pd.getDrawState() == PluginConstants::ViewState::REPLAY) return false;
    for (const auto& kv : pd.getRaceEntries()) {
        if (kv.first != playerNum && !kv.second.outside) return false;
    }
    return true;
}

void logRejectOnce(Reject r) {
    if (r == Reject::None || r == Reject::Empty) return;
    const uint32_t bit = 1u << static_cast<unsigned>(r);
    if (g_loggedRejects & bit) return;   // a writer flipping between reasons logs each once
    g_loggedRejects |= bit;
    DEBUG_WARN_F("Outside riders: block ignored (%s)", rejectName(r));
}

}  // namespace

void tick() {
    const ULONGLONG now = GetTickCount64();
    if (now < g_nextTick) return;
    g_nextTick = now + TICK_MS;

    int playerNum = -1;
    if (!eligible(playerNum)) {
        if (g_active) removeAll();
        return;
    }
    size_t n = 0;
    const unsigned char* src = source(n);
    if (!src) {
        if (now < g_nextOpen) return;
        g_nextOpen = now + OPEN_RETRY_MS;
        if (!open()) return;
        src = source(n);
    }

    // The writer's heartbeat, read live and before the copy: a writer that
    // stopped mid-write leaves a seqlock odd, and its riders must still go.
    // Paused: the writer stands too, so the field holds.
    if (n < sizeof(MRP3_OutsideHeader)) return;
    const uint32_t beat = liveU32(src, offsetof(MRP3_OutsideHeader, heartbeat));
    if (!g_seenHeartbeat || beat != g_heartbeat) {
        g_seenHeartbeat = true;
        g_heartbeat = beat;
        g_heartbeatAt = now;
    } else if (!PluginData::getInstance().isPlayerRunning()) {
        g_heartbeatAt = now;
    }
    const bool stale = now - g_heartbeatAt >= STALE_MS;

    const size_t copied = stale ? 0 : copyBlock(src, n);
    if (!stale && copied == 0) return;   // mid-write every try: keep what is shown
    const Reject r = stale ? Reject::None : parseField(g_copy, copied, playerNum, g_candidate);
    logRejectOnce(r);
    if (r != Reject::None || stale) {
        if (g_active) {
            DEBUG_INFO(r == Reject::Empty ? "Outside riders: the writer's race is over, back to the game's field"
                                          : "Outside riders: the writer stopped, back to the game's field");
            removeAll();
        }
        return;
    }

    MRP3_OutsideHeader h;
    std::memcpy(&h, g_copy, sizeof(h));
    if (!g_haveGeneration || g_candidate.generation != g_generation) {
        // A writer (re)started: its riders, and its event ring, from now on
        if (g_active) removeAll();
        g_haveGeneration = true;
        g_generation = g_candidate.generation;
        g_ringRead = liveU64(src, offsetof(MRP3_OutsideHeader, ringWritten));
        g_loggedRing = false;
    }
    if (!g_loggedAttach) {
        g_loggedAttach = true;
        DEBUG_INFO_F("Outside riders: reading \"%s\" (read only)", g_candidate.writerName);
    }

    applyEntries(g_candidate);
    std::memcpy(&g_field, &g_candidate, sizeof(Field));
    g_positionCount = parseMotion(g_copy, g_field, g_positions, MAX_ROWS);
    g_active = true;
    g_seen = true;
    readRing(src, copied, h);
}

void detach() {
    // Shutdown: nothing is dispatched any more, the field is being torn down
    g_oursCount = 0;
    g_positionCount = 0;
    g_active = false;
    if (g_view) UnmapViewOfFile(g_view);
    if (g_mapping) CloseHandle(g_mapping);
    g_view = nullptr;
    g_viewSize = 0;
    g_mapping = nullptr;
    g_seenHeartbeat = false;
    g_haveGeneration = false;
    g_loggedAttach = false;
    g_loggedRejects = 0;
    g_loggedRing = false;
    g_nextTick = g_nextOpen = 0;
}

void onFieldCleared() {
    g_oursCount = 0;
    g_positionCount = 0;
    g_active = false;
    g_seen = false;
    g_haveGeneration = false;   // join again from scratch, ring from now
}

bool active() { return g_active; }
bool seenThisEvent() { return g_seen; }

bool isOutside(int raceNum) {
    if (!g_seen) return false;
    const RaceEntryData* e = PluginData::getInstance().getRaceEntry(raceNum);
    return e && e->outside;
}

int gameRiderCount() {
    const auto& entries = PluginData::getInstance().getRaceEntries();
    if (!g_seen) return static_cast<int>(entries.size());
    int n = 0;
    for (const auto& kv : entries) n += kv.second.outside ? 0 : 1;
    return n;
}

Unified::RaceClassificationEntry* mergeClassification(
    const Unified::RaceClassificationEntry* game, int gameN, int& n) {
    if (!g_active) return nullptr;
    static Unified::RaceClassificationEntry s_merged[MAX_ROWS];
    const int m = merge(game, gameN, PluginData::getInstance().getPlayerRaceNum(), g_field, s_merged, MAX_ROWS);
    if (m <= 0) return nullptr;
    n = m;
    return s_merged;
}

Unified::TrackPositionData* mergeTrackPositions(
    const Unified::TrackPositionData* game, int gameN, int& n) {
    if (!g_active) return nullptr;
    readMotion();
    if (g_positionCount == 0) return nullptr;
    static Unified::TrackPositionData s_merged[MAX_ROWS];
    n = mergePositions(game, gameN, g_positions, g_positionCount, s_merged, MAX_ROWS);
    return s_merged;
}

#if defined(MXBMRP3_TEST_BUILD)
void feedForTest(const void* bytes, size_t n, bool readNow) {
    g_testFed = bytes != nullptr;
    g_testSize = n < sizeof(g_testBlock) ? n : sizeof(g_testBlock);
    if (bytes) std::memcpy(g_testBlock, bytes, g_testSize);
    if (readNow) g_nextTick = 0;   // read on the next frame, not the next 100 ms
}
#endif  // MXBMRP3_TEST_BUILD

#else  // no outside riders on this game

void tick() {}
void detach() {}
void onFieldCleared() {}
bool active() { return false; }
bool seenThisEvent() { return false; }
bool isOutside(int) { return false; }
int gameRiderCount() { return static_cast<int>(PluginData::getInstance().getRaceEntries().size()); }
Unified::RaceClassificationEntry* mergeClassification(
    const Unified::RaceClassificationEntry*, int, int&) { return nullptr; }
Unified::TrackPositionData* mergeTrackPositions(
    const Unified::TrackPositionData*, int, int&) { return nullptr; }
#if defined(MXBMRP3_TEST_BUILD)
void feedForTest(const void*, size_t, bool) {}
#endif

#endif

}  // namespace OutsideRiders

// ============================================================================
// core/outside_riders.h
// The pure half of OUTSIDE RIDERS: riders another plugin invents (an offline
// race against computed riders) and publishes in the format we own,
// sdk/mxbmrp3_outside_riders.h. Rules for writers: docs/outside-riders.md.
//
// What this header does, with no OS and no singletons, so it is unit-tested
// whole (tests/unit/test_outside_riders.cpp):
//   - checkHeader / parseField: read a COPY of the block like game data - every
//     offset and count bounded by the bytes we hold, element sizes and the
//     game's interface version exactly ours (a reshaped struct would misread
//     every row past the first, the hazard mxb_api.cpp guards against);
//   - merge: the ONE classification the handlers see while outside riders are
//     on: the writer's order, with the game's own row for the player.
//
// Why a merge, not a second feed into the handlers: the handlers replace their
// data wholesale per batch (batchUpdateStandings rebuilds the order), and the
// game keeps sending its own "you, P1" field, so two feeds would flip the
// field between 1 and 21 rows every tick. The game also stays the owner of
// event, session, clock and the player's own data; the block has no sections
// for them. core/outside_riders_reader.h is the OS and dispatch half.
// ============================================================================
#pragma once

#include "../game/game_config.h"
#include "../../sdk/mxbmrp3_outside_riders.h"

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>

namespace OutsideRiders {

constexpr int MAX_ROWS = Unified::MAX_RACE_ENTRIES;
constexpr uint32_t MAX_BLOCK = MRP3_OUTSIDE_MAX_BLOCK;    // a full v1 block is ~24 KB
static_assert(MAX_ROWS == static_cast<int>(MRP3_OUTSIDE_MAX_ELEMENTS), "the SDK's element limit is ours");
constexpr int MAX_RACE_NUM = 999;

#if defined(GAME_MXBIKES)
constexpr uint32_t GAME_ID = MRP3_GAME_MXBIKES;
constexpr uint32_t INTERFACE = MRP3_MXBIKES_INTERFACE;
// The sizes the SDK header promises writers, checked against the structs the
// adapters read (mxb_api.h). A PiBoSo reshape fails to compile here first.
static_assert(sizeof(SPluginsRaceAddEntry_t) == 0x1a0, "outside entries: AddEntry size");
static_assert(sizeof(SPluginsRaceClassificationEntry_t) == 0x24, "outside rows: classification entry size");
static_assert(sizeof(SPluginsRaceTrackPosition_t) == 0x1c, "outside positions: track position size");
static_assert(sizeof(SPluginsRaceVehicleData_t) == 0x20, "outside vehicles: vehicle data size");
static_assert(sizeof(SPluginsRaceLap_t) == 0x20, "outside laps: lap size");
static_assert(sizeof(SPluginsRaceSplit_t) == 0x14, "outside splits: split size");
static_assert(sizeof(SPluginsRaceCommunication_t) == 0x28, "outside communications: size");
static_assert(sizeof(SPluginsRaceCommunication_t) <= sizeof(MRP3_OutsideRecord::payload),
              "the largest record payload must fit a ring slot");
#endif

// Empty is not an error: a writer with no race on right now (nothing shown, nothing logged)
enum class Reject { None, Empty, Size, Magic, Version, Header, Game, Interface, Section, Player };

inline const char* rejectName(Reject r) {
    switch (r) {
        case Reject::None:      return "ok";
        case Reject::Empty:     return "no race on";
        case Reject::Size:      return "block too small or too large";
        case Reject::Magic:     return "not an outside riders block";
        case Reject::Version:   return "unknown format version";
        case Reject::Header:    return "header size or block size wrong";
        case Reject::Game:      return "written for another game";
        case Reject::Interface: return "written for another game version";
        case Reject::Section:   return "a section does not fit the block";
        case Reject::Player:    return "the classification has no single row for the player";
    }
    return "?";
}

// One consistent read of ENTRIES + CLASSIFICATION, already in our types.
struct Field {
    uint32_t generation = 0;
    char writerName[32] = {};
    int entryCount = 0;
    Unified::RaceEntryData entries[MAX_ROWS];
    int rowCount = 0;                  // the player's row included, writer's order
    Unified::RaceClassificationEntry rows[MAX_ROWS];
};

// The header, from a copy of `n` bytes of the block.
inline Reject checkHeader(const unsigned char* block, size_t n, MRP3_OutsideHeader& h) {
    if (!block || n < sizeof(MRP3_OutsideHeader)) return Reject::Size;
    std::memcpy(&h, block, sizeof(h));
    if (h.magic != MRP3_OUTSIDE_MAGIC) return Reject::Magic;
    if (h.version != MRP3_OUTSIDE_VERSION) return Reject::Version;
    // A larger header is a later v1 writer's (new fields go at its end and
    // older readers skip them); a smaller one is not a v1 header at all
    if (h.headerSize < sizeof(MRP3_OutsideHeader) || h.blockSize < h.headerSize ||
        h.blockSize > n || h.blockSize > MAX_BLOCK) {
        return Reject::Header;
    }
#if defined(GAME_MXBIKES)
    if (h.game != GAME_ID) return Reject::Game;
    if (h.interfaceVersion != INTERFACE) return Reject::Interface;
#else
    return Reject::Game;
#endif
    return Reject::None;
}

// A section's array lies inside the block, past the header, and holds the
// struct we know. A section sent empty (capacity 0) is fine: "not sent".
inline bool sectionFits(const MRP3_OutsideHeader& h, int s, uint32_t elemSize) {
    const MRP3_OutsideSection& sec = h.sections[s];
    if (sec.capacity == 0) return sec.count == 0;
    if (sec.elemSize != elemSize || sec.capacity > static_cast<uint32_t>(MAX_ROWS) ||
        sec.count > sec.capacity || sec.offset < h.headerSize) {
        return false;
    }
    const uint64_t end = static_cast<uint64_t>(sec.offset) +
                         static_cast<uint64_t>(sec.capacity) * elemSize;
    return end <= h.blockSize;
}

// A writer's text, made safe for our renderers and logs: control bytes
// become '?'. Bytes from 0x80 up pass: names are Windows-1252, as the game
// sends them, and its 0x80-0x9f are letters too (the fonts' own table).
inline void cleanText(char* s, size_t n) {
    for (size_t i = 0; i < n && s[i] != '\0'; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x20 || c == 0x7f) s[i] = '?';
    }
}

inline int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

#if defined(GAME_MXBIKES)
// Entries + classification from a copy of the block. `playerNum` is the
// game's own number for the player: no outside rider may wear it, and the
// classification must hold exactly one row carrying it.
//   entries: race numbers 1..999, never the player's, each once, active;
//   rows:    the player's, or one of those entries' - anything else dropped.
inline Reject parseField(const unsigned char* block, size_t n, int playerNum, Field& out) {
    out.entryCount = 0;
    out.rowCount = 0;
    MRP3_OutsideHeader h;
    const Reject r = checkHeader(block, n, h);
    if (r != Reject::None) return r;
    if (!sectionFits(h, MRP3_SECTION_ENTRIES, sizeof(SPluginsRaceAddEntry_t)) ||
        !sectionFits(h, MRP3_SECTION_CLASSIFICATION, sizeof(SPluginsRaceClassificationEntry_t)) ||
        !sectionFits(h, MRP3_SECTION_TRACK_POSITIONS, sizeof(SPluginsRaceTrackPosition_t)) ||
        !sectionFits(h, MRP3_SECTION_VEHICLE_DATA, sizeof(SPluginsRaceVehicleData_t))) {
        return Reject::Section;
    }
    out.generation = h.generation;
    std::memcpy(out.writerName, h.writerName, sizeof(out.writerName));
    out.writerName[sizeof(out.writerName) - 1] = '\0';
    cleanText(out.writerName, sizeof(out.writerName));

    const MRP3_OutsideSection& es = h.sections[MRP3_SECTION_ENTRIES];
    for (uint32_t i = 0; i < es.count; ++i) {
        SPluginsRaceAddEntry_t src;
        std::memcpy(&src, block + es.offset + i * sizeof(src), sizeof(src));
        src.m_szName[sizeof(src.m_szName) - 1] = '\0';
        src.m_szBikeName[sizeof(src.m_szBikeName) - 1] = '\0';
        src.m_szBikeShortName[sizeof(src.m_szBikeShortName) - 1] = '\0';
        src.m_szCategory[sizeof(src.m_szCategory) - 1] = '\0';
        Unified::RaceEntryData e = Game::Adapter::toRaceEntry(&src);
        if (e.inactive || e.raceNum < 1 || e.raceNum > MAX_RACE_NUM || e.raceNum == playerNum) continue;
        bool twice = false;
        for (int k = 0; k < out.entryCount; ++k) twice = twice || out.entries[k].raceNum == e.raceNum;
        if (twice) continue;
        cleanText(e.name, sizeof(e.name));
        cleanText(e.vehicleName, sizeof(e.vehicleName));
        cleanText(e.vehicleShortName, sizeof(e.vehicleShortName));
        cleanText(e.category, sizeof(e.category));
        e.outside = true;
        out.entries[out.entryCount++] = e;
    }

    const MRP3_OutsideSection& cs = h.sections[MRP3_SECTION_CLASSIFICATION];
    if (cs.count == 0) {
        out.entryCount = 0;
        return Reject::Empty;
    }
    int playerRows = 0;
    for (uint32_t i = 0; i < cs.count; ++i) {
        SPluginsRaceClassificationEntry_t src;
        std::memcpy(&src, block + cs.offset + i * sizeof(src), sizeof(src));
        Unified::RaceClassificationEntry row = Game::Adapter::toRaceClassificationEntry(&src);
        bool known = row.raceNum == playerNum;
        for (int k = 0; !known && k < out.entryCount; ++k) known = out.entries[k].raceNum == row.raceNum;
        bool twice = false;
        for (int k = 0; k < out.rowCount; ++k) twice = twice || out.rows[k].raceNum == row.raceNum;
        if (!known || twice) continue;
        if (row.raceNum == playerNum) ++playerRows;
        // As if the game had sent them: the handlers' own clamps cover the
        // rest, these keep a hostile value out of arithmetic
        row.numLaps = clampInt(row.numLaps, 0, 9999);
        row.bestLapNum = clampInt(row.bestLapNum, -1, 9999);
        row.gap = clampInt(row.gap, -86400000, 86400000);
        row.gapLaps = clampInt(row.gapLaps, 0, 9999);
        row.penalty = clampInt(row.penalty, 0, 86400000);
        row.bestLap = clampInt(row.bestLap, -1, 86400000);
        out.rows[out.rowCount++] = row;
    }
    if (playerRows != 1) {
        out.rowCount = 0;
        return Reject::Player;
    }
    // None of the writer's riders in it: the player alone is the game's field
    // already, so no race on (else the player's race would stop counting)
    if (out.rowCount == 1) {
        out.rowCount = 0;
        out.entryCount = 0;
        return Reject::Empty;
    }
    return Reject::None;
}

// TRACK_POSITIONS from a copy of the block (parseField already checked its
// section fits), for the riders `f` lists only, each once. A position that is
// not a finite number is dropped; trackPos is held to 0..1, crashed to 0/1.
// Returns how many went to `out` (at most `cap`).
inline int parseMotion(const unsigned char* block, const Field& f,
                       Unified::TrackPositionData* out, int cap) {
    MRP3_OutsideHeader h;
    std::memcpy(&h, block, sizeof(h));
    const MRP3_OutsideSection& ps = h.sections[MRP3_SECTION_TRACK_POSITIONS];
    int n = 0;
    for (uint32_t i = 0; i < ps.count && n < cap; ++i) {
        SPluginsRaceTrackPosition_t src;
        std::memcpy(&src, block + ps.offset + i * sizeof(src), sizeof(src));
        Unified::TrackPositionData p = Game::Adapter::toTrackPosition(&src);
        bool known = false;
        for (int k = 0; !known && k < f.entryCount; ++k) known = f.entries[k].raceNum == p.raceNum;
        bool twice = false;
        for (int k = 0; k < n; ++k) twice = twice || out[k].raceNum == p.raceNum;
        if (!known || twice) continue;
        if (!std::isfinite(p.posX) || !std::isfinite(p.posY) || !std::isfinite(p.posZ) ||
            !std::isfinite(p.yaw) || !std::isfinite(p.trackPos)) {
            continue;
        }
        p.trackPos = p.trackPos < 0.0f ? 0.0f : (p.trackPos > 1.0f ? 1.0f : p.trackPos);
        p.crashed = p.crashed != 0 ? 1 : 0;
        out[n++] = p;
    }
    return n;
}

// A ring record's payload as one of ours. False = not a record we read, or
// not the exact size of its struct.
inline bool toLap(const MRP3_OutsideRecord& rec, Unified::RaceLapData& out) {
    if (rec.type != MRP3_RECORD_LAP || rec.size != sizeof(SPluginsRaceLap_t)) return false;
    SPluginsRaceLap_t src;
    std::memcpy(&src, rec.payload, sizeof(src));
    out = Game::Adapter::toRaceLap(&src);
    return true;
}
inline bool toSplit(const MRP3_OutsideRecord& rec, Unified::RaceSplitData& out) {
    if (rec.type != MRP3_RECORD_SPLIT || rec.size != sizeof(SPluginsRaceSplit_t)) return false;
    SPluginsRaceSplit_t src;
    std::memcpy(&src, rec.payload, sizeof(src));
    out = Game::Adapter::toRaceSplit(&src);
    return true;
}
inline bool toCommunication(const MRP3_OutsideRecord& rec, Unified::RaceCommunicationData& out) {
    if (rec.type != MRP3_RECORD_COMMUNICATION || rec.size != sizeof(SPluginsRaceCommunication_t)) return false;
    SPluginsRaceCommunication_t src;
    std::memcpy(&src, rec.payload, sizeof(src));
    out = Game::Adapter::toRaceCommunication(&src);
    return true;
}
#endif  // GAME_MXBIKES

// The track positions the handlers see: the game's batch first, as it came,
// then ours - any number the game already sent is the game's. Returns the
// count written to `out` (at most `cap`); the game's are the first `gameN`.
inline int mergePositions(const Unified::TrackPositionData* game, int gameN,
                          const Unified::TrackPositionData* ours, int oursN,
                          Unified::TrackPositionData* out, int cap) {
    int n = 0;
    for (int i = 0; game && i < gameN && n < cap; ++i) out[n++] = game[i];
    const int gameKept = n;
    for (int i = 0; i < oursN && n < cap; ++i) {
        bool taken = false;
        for (int k = 0; k < gameKept && !taken; ++k) taken = out[k].raceNum == ours[i].raceNum;
        if (!taken) out[n++] = ours[i];
    }
    return n;
}

// The classification the handlers see. The game's batch must be the player
// alone (another real rider = the outside field is off, -1); the result is the
// writer's order with the game's own row for the player, taking only the
// writer's gap for it. Writes at most `cap` rows to `out`; -1 = use the game's.
inline int merge(const Unified::RaceClassificationEntry* game, int gameN, int playerNum,
                 const Field& f, Unified::RaceClassificationEntry* out, int cap) {
    if (!game || gameN <= 0 || f.rowCount <= 0 || !out) return -1;
    const Unified::RaceClassificationEntry* mine = nullptr;
    for (int i = 0; i < gameN; ++i) {
        if (game[i].raceNum != playerNum) return -1;
        mine = &game[i];
    }
    if (!mine) return -1;
    int n = 0;
    for (int i = 0; i < f.rowCount && n < cap; ++i) {
        if (f.rows[i].raceNum == playerNum) {
            Unified::RaceClassificationEntry e = *mine;
            e.gap = f.rows[i].gap;
            e.gapLaps = f.rows[i].gapLaps;
            out[n++] = e;
        } else {
            out[n++] = f.rows[i];
        }
    }
    return n;
}

}  // namespace OutsideRiders

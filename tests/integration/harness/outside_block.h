// ============================================================================
// tests/integration/harness/outside_block.h
// A writer of OUTSIDE RIDERS blocks (sdk/mxbmrp3_outside_riders.h) for tests:
// the same layout a real writer publishes, laid out in a byte vector the unit
// tests parse directly and the integration tests hand the DLL through
// MXBMRP3_Test_OutsideRiders (or copy into a real named mapping).
//
// Layout: header | ENTRIES[cap] | CLASSIFICATION[cap] | TRACK_POSITIONS[cap] |
// VEHICLE_DATA[cap] | ring[ringCap]. Every write leaves the seqlocks even
// (a finished write); tests that want a write caught midway set them odd.
// Needs mxb_api.h's structs (the game's), so include it through game_config.h
// or directly before this header.
// ============================================================================
#pragma once

#include "../../../sdk/mxbmrp3_outside_riders.h"

#include <cstdio>
#include <cstring>
#include <vector>

struct OutsideBlock {
    static constexpr unsigned CAP = 32;
    static constexpr unsigned RING = 16;

    std::vector<unsigned char> bytes;

    // headerSize past 192 = a later v1 writer's header, with fields we don't know
    OutsideBlock(unsigned ringCap = RING, unsigned headerSize = sizeof(MRP3_OutsideHeader)) {
        const unsigned eOff = headerSize;
        const unsigned cOff = eOff + CAP * sizeof(SPluginsRaceAddEntry_t);
        const unsigned pOff = cOff + CAP * sizeof(SPluginsRaceClassificationEntry_t);
        const unsigned vOff = pOff + CAP * sizeof(SPluginsRaceTrackPosition_t);
        const unsigned rOff = vOff + CAP * sizeof(SPluginsRaceVehicleData_t);
        bytes.assign(rOff + ringCap * sizeof(MRP3_OutsideRecord), 0);
        MRP3_OutsideHeader& h = header();
        h.magic = MRP3_OUTSIDE_MAGIC;
        h.version = MRP3_OUTSIDE_VERSION;
        h.headerSize = headerSize;
        h.blockSize = static_cast<uint32_t>(bytes.size());
        h.game = MRP3_GAME_MXBIKES;
        h.interfaceVersion = MRP3_MXBIKES_INTERFACE;
        std::snprintf(h.writerName, sizeof(h.writerName), "%s", "Test Writer");
        h.generation = 1;
        h.heartbeat = 1;
        section(MRP3_SECTION_ENTRIES, eOff, sizeof(SPluginsRaceAddEntry_t));
        section(MRP3_SECTION_CLASSIFICATION, cOff, sizeof(SPluginsRaceClassificationEntry_t));
        section(MRP3_SECTION_TRACK_POSITIONS, pOff, sizeof(SPluginsRaceTrackPosition_t));
        section(MRP3_SECTION_VEHICLE_DATA, vOff, sizeof(SPluginsRaceVehicleData_t));
        h.ringOffset = rOff;
        h.ringCapacity = ringCap;
    }

    MRP3_OutsideHeader& header() { return *reinterpret_cast<MRP3_OutsideHeader*>(bytes.data()); }
    const void* data() const { return bytes.data(); }
    int size() const { return static_cast<int>(bytes.size()); }

    template <typename T> T* array(int s) {
        return reinterpret_cast<T*>(bytes.data() + header().sections[s].offset);
    }

    // A rider of yours, appended to ENTRIES
    void addEntry(int num, const char* name, const char* bike = "KTM 450 SX-F", const char* cat = "MX1") {
        MRP3_OutsideSection& s = header().sections[MRP3_SECTION_ENTRIES];
        SPluginsRaceAddEntry_t& e = array<SPluginsRaceAddEntry_t>(MRP3_SECTION_ENTRIES)[s.count++];
        std::memset(&e, 0, sizeof(e));
        e.m_iRaceNum = num;
        std::snprintf(e.m_szName, sizeof(e.m_szName), "%s", name);
        std::snprintf(e.m_szBikeName, sizeof(e.m_szBikeName), "%s", bike);
        std::snprintf(e.m_szBikeShortName, sizeof(e.m_szBikeShortName), "%s", "KTM");
        std::snprintf(e.m_szCategory, sizeof(e.m_szCategory), "%s", cat);
        e.m_iNumberOfGears = 5;
        e.m_iMaxRPM = 13000;
    }
    void clearEntries() { header().sections[MRP3_SECTION_ENTRIES].count = 0; }

    // A rider's place on the track, appended to TRACK_POSITIONS
    void addPosition(int num, float trackPos, float x = 0.0f, float z = 0.0f, int crashed = 0) {
        MRP3_OutsideSection& s = header().sections[MRP3_SECTION_TRACK_POSITIONS];
        SPluginsRaceTrackPosition_t& p = array<SPluginsRaceTrackPosition_t>(MRP3_SECTION_TRACK_POSITIONS)[s.count++];
        std::memset(&p, 0, sizeof(p));
        p.m_iRaceNum = num;
        p.m_fPosX = x;
        p.m_fPosZ = z;
        p.m_fTrackPos = trackPos;
        p.m_iCrashed = crashed;
    }
    void clearPositions() { header().sections[MRP3_SECTION_TRACK_POSITIONS].count = 0; }

    // A row of the WHOLE field's classification, in race order
    void addRow(int num, int laps, int gapMs, int state = 0, int bestLap = 0) {
        MRP3_OutsideSection& s = header().sections[MRP3_SECTION_CLASSIFICATION];
        SPluginsRaceClassificationEntry_t& r =
            array<SPluginsRaceClassificationEntry_t>(MRP3_SECTION_CLASSIFICATION)[s.count++];
        std::memset(&r, 0, sizeof(r));
        r.m_iRaceNum = num;
        r.m_iState = state;
        r.m_iBestLap = bestLap;
        r.m_iBestLapNum = bestLap > 0 ? 0 : -1;
        r.m_iNumLaps = laps;
        r.m_iGap = gapMs;
    }
    void clearRows() { header().sections[MRP3_SECTION_CLASSIFICATION].count = 0; }

    // One record into the event ring, the way the SDK says: payload, then its
    // number, then the count
    template <typename T> void push(uint32_t type, const T& payload) {
        MRP3_OutsideHeader& h = header();
        const uint64_t n = h.ringWritten;
        MRP3_OutsideRecord& rec = *reinterpret_cast<MRP3_OutsideRecord*>(
            bytes.data() + h.ringOffset + (n % h.ringCapacity) * sizeof(MRP3_OutsideRecord));
        std::memset(&rec, 0, sizeof(rec));
        rec.type = type;
        rec.size = sizeof(T);
        std::memcpy(rec.payload, &payload, sizeof(T));
        rec.number = n;
        h.ringWritten = n + 1;
    }
    void pushLap(int num, int lapNum, int lapTime, int best = 0) {
        SPluginsRaceLap_t lap;
        std::memset(&lap, 0, sizeof(lap));
        lap.m_iSession = 6;
        lap.m_iRaceNum = num;
        lap.m_iLapNum = lapNum;
        lap.m_iLapTime = lapTime;
        lap.m_aiSplit[0] = lapTime / 3;
        lap.m_aiSplit[1] = 2 * lapTime / 3;
        lap.m_iBest = best;
        push(MRP3_RECORD_LAP, lap);
    }

    void beat() { ++header().heartbeat; }
    void section(int s, unsigned offset, unsigned elemSize) {
        MRP3_OutsideSection& sec = header().sections[s];
        sec.offset = offset;
        sec.elemSize = elemSize;
        sec.capacity = CAP;
        sec.count = 0;
    }
};

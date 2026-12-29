// ============================================================================
// hud/crash_marks.h
// Where the rider the Map follows went down this session: the spots its crash
// marks are drawn at (MapHud::renderCrashMarks, map_hud_crash.cpp).
//
// WHAT COUNTS. The rising edge of the game's crashed flag in the position feed,
// at the bike's world position in that update: where it went down, not where it
// came to rest. Holding the flag is one crash, however long the tumble.
//
// WHOSE, AND FOR HOW LONG. Only the rider the Map follows (you, or whoever you
// spectate), and only since they were first followed this session: a new rider
// to follow, or a new session, starts with none (his call, 28 Dec: no history).
// Taking over a rider who is already down marks nothing, since nobody saw them
// go down. Recorded even while the marks are switched off, as the Trace records,
// so switching them on mid-session shows what came before.
//
// CAPACITY. A ring of the newest CAPACITY: a long freeride can crash more times
// than a map can show usefully, and a fixed buffer keeps the position feed free
// of allocations. Pinned by tests/unit/test_crash_marks.cpp.
// ============================================================================
#pragma once

#include "../core/history_ring.h"

class CrashMarks {
public:
    static constexpr int CAPACITY = 64;

    struct Mark {
        float x, z;       // world position, metres (the map's ground plane)
        float trackPos;   // 0-1 along the centre line, for Relief's height
    };

    // One position update of the rider the Map follows. Returns true when it
    // added a mark.
    bool observe(int raceNum, int sessionGeneration, bool crashed, float x, float z, float trackPos) {
        if (raceNum != m_raceNum || sessionGeneration != m_sessionGeneration) {
            m_marks.clear();
            m_raceNum = raceNum;
            m_sessionGeneration = sessionGeneration;
            m_wasCrashed = crashed;   // already down when first seen: not seen going down
            return false;
        }
        const bool edge = crashed && !m_wasCrashed;
        m_wasCrashed = crashed;
        if (edge) m_marks.push(Mark{ x, z, trackPos });
        return edge;
    }

    // Forget everything (a new track); the next update starts afresh.
    void clear() {
        m_marks.clear();
        m_raceNum = -1;
        m_sessionGeneration = -1;
        m_wasCrashed = false;
    }

    int raceNum() const { return m_raceNum; }
    int count() const { return static_cast<int>(m_marks.size()); }
    const Mark& at(int i) const { return m_marks[static_cast<std::size_t>(i)]; }   // 0 = oldest

private:
    HistoryRing<Mark, CAPACITY> m_marks;
    int m_raceNum = -1;
    int m_sessionGeneration = -1;
    bool m_wasCrashed = false;
};

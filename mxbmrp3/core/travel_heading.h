// ============================================================================
// core/travel_heading.h
// Which way the followed rider is actually GOING, as a compass heading - the
// angle "up" means on the rotated Map, the Radar's forward and the spotter's
// left/right split.
//
// WHY NOT THE YAW. The game's m_fYaw is where the chassis POINTS. During a whip,
// a scrub or a slide the bike turns well away from its path (on Thomas's own
// 5 and 12 Nov races, more than 25 deg off it for ~8% of riding time at speed,
// peaking past 100 deg), and everything turned by the yaw swung with it: the
// whole Map, every Radar dot, and the spotter's idea of who is beside you. The
// path itself barely moves through a whip.
//
// HOW: A TOW ROPE. An anchor trails the rider on a rope of ROPE_LENGTH_M; when
// the rider moves further away than that, the anchor is pulled along behind
// them, and the heading is the direction from the anchor to the rider. It needs
// no clock and does not depend on how often positions arrive (the game sends
// them once per frame, 60 to 500+ Hz), and at a standstill nothing moves, so
// the last heading simply holds. Measured against an equivalent time-based
// filter on the same races it gives the same result (rotation through whips
// -75..-90%, p99 spin speed about halved, "up" closer to the real direction of
// travel than the yaw ever was), which is why the simpler one is used.
//
// EDGES:
// - Until the rope is taut (just after a reset: spawn, a crash, a new rider to
//   follow) the heading blends from the yaw to the rope by how far the rider
//   has moved, so a bike on the grid points the way it faces.
// - Crashed: the heading holds; on getting back on, the rope starts again.
// - A jump of more than TELEPORT_M in one update (reset to track, a new
//   session) is not travel: the rope starts again from there.
// - Going BACKWARDS (rolling back, pushing the bike, a replay rewound): the
//   rope then points more than REVERSE_DEG away from where the bike faces, and
//   following it would turn the map round and swap the spotter's left/right.
//   The heading holds instead (or is the bike's facing, if the rope has only
//   just started). It HOLDS rather than snapping to the bike's facing because
//   at speed the same opposition is a bike tumbling just before the crash flag
//   comes on: on the 12 Nov race that happened twice, and snapping to the yaw
//   there turned the map 120 deg in one frame. Riding forward again, the
//   rider passes back over the rope's anchor; while the rope is under half
//   its length its direction means nothing, so that holds too.
//
// ONE COPY. DisplayHeading (below) keeps the one instance for the display
// rider; Map, Radar and the spotter all read it. Pure apart from that accessor:
// pinned by tests/unit/test_travel_heading.cpp.
// ============================================================================
#pragma once

#include "plugin_constants.h"

#include <cmath>

namespace Unified { struct TrackPositionData; }

class TravelHeading {
public:
    // Rope length: how much path the heading looks back over. 2 m measured as
    // the best trade on his races (shorter shakes on bumps, longer lags corners).
    static constexpr float ROPE_LENGTH_M = 2.0f;
    // A step longer than this between two updates is a warp, not riding. 10 m
    // is a 0.2 s hitch at 180 km/h; a reset to track is usually further, and a
    // shorter one read as travel turned the map ~80 deg for a few metres.
    static constexpr float TELEPORT_M = 10.0f;
    // Rope this far from the bike's facing = moving backwards (see EDGES).
    static constexpr float REVERSE_DEG = 120.0f;

    void reset() { m_hasAnchor = false; m_taut = false; m_wasCrashed = false; m_hasHeading = false; }

    // One position update; returns the heading in degrees (compass-style, same
    // convention as the game's yaw: from north, clockwise, X east, Z north).
    float update(float posX, float posZ, float yawDeg, bool crashed) {
        if (crashed) {
            m_wasCrashed = true;
            if (!m_hasHeading) { m_heading = yawDeg; m_hasHeading = true; }
            return m_heading;
        }
        if (m_wasCrashed || !m_hasAnchor) {
            restartAt(posX, posZ);
        } else {
            const float sx = posX - m_lastX;
            const float sz = posZ - m_lastZ;
            if (sx * sx + sz * sz > TELEPORT_M * TELEPORT_M) restartAt(posX, posZ);
        }
        m_lastX = posX;
        m_lastZ = posZ;

        float dx = posX - m_anchorX;
        float dz = posZ - m_anchorZ;
        float dist = std::sqrt(dx * dx + dz * dz);
        if (dist > ROPE_LENGTH_M) {
            const float k = ROPE_LENGTH_M / dist;
            m_anchorX = posX - dx * k;
            m_anchorZ = posZ - dz * k;
            dist = ROPE_LENGTH_M;
            m_taut = true;
        }

        if (dist <= 0.0f) {
            // Not moved since the rope (re)started: the bike's own angle.
            m_heading = m_taut ? m_heading : yawDeg;
        } else {
            const float ropeDeg = std::atan2(dx, dz) * PluginConstants::Math::RAD_TO_DEG;
            const float off = wrapDeg(ropeDeg - yawDeg);
            if (std::fabs(off) > REVERSE_DEG || (m_taut && dist < ROPE_LENGTH_M * 0.5f)) {
                // Backwards, or riding forward again back past the anchor a
                // reverse left in front (a short, slack rope points anywhere):
                // hold, or the bike's facing before a heading exists.
                if (!m_taut || !m_hasHeading) m_heading = yawDeg;
            } else {
                const float w = m_taut ? 1.0f : dist / ROPE_LENGTH_M;
                m_heading = wrapDeg(yawDeg + w * off);
            }
        }
        m_hasHeading = true;
        return m_heading;
    }

    float headingDeg() const { return m_heading; }
    bool hasHeading() const { return m_hasHeading; }

    // -180..180
    static float wrapDeg(float a) {
        a = std::fmod(a + 180.0f, 360.0f);
        if (a < 0.0f) a += 360.0f;
        return a - 180.0f;
    }

private:
    void restartAt(float x, float z) {
        m_anchorX = x;
        m_anchorZ = z;
        m_hasAnchor = true;
        m_taut = false;
        m_wasCrashed = false;
    }

    float m_anchorX = 0.0f, m_anchorZ = 0.0f;
    float m_lastX = 0.0f, m_lastZ = 0.0f;
    float m_heading = 0.0f;
    bool m_hasAnchor = false;
    bool m_taut = false;
    bool m_wasCrashed = false;
    bool m_hasHeading = false;
};

// The travel heading of the DISPLAY rider (you, or whoever is spectated), fed
// once per position batch by handleRaceTrackPosition before anything reads it.
// Game thread only. A change of display rider starts the rope again.
class DisplayHeading {
public:
    static DisplayHeading& getInstance();

    void update(int numVehicles, const Unified::TrackPositionData* positions, int displayRaceNum);

    // The heading for raceNum, or fallbackYawDeg when the last batch was for
    // someone else (the display rider changed between batch and draw) or no
    // batch has carried them yet.
    float headingFor(int raceNum, float fallbackYawDeg) const {
        return (raceNum == m_raceNum && m_rope.hasHeading()) ? m_rope.headingDeg() : fallbackYawDeg;
    }

private:
    DisplayHeading() = default;
    TravelHeading m_rope;
    int m_raceNum = -1;
};

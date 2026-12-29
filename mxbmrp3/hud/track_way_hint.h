// ============================================================================
// hud/track_way_hint.h
// The Map's "this way" trail: when it shows, and where its chevrons are.
//
// WHY. A rider who crashes off the track, tumbles and gets up facing anywhere
// often cannot tell which way the track runs, and the split, start/finish and
// holeshot arrows are rarely near. Leaving the pits is the same question. So
// from either moment until the rider is back on the track, or riding the
// track's way, the Map runs a short trail of chevrons along the track from the
// nearest point of the centre line.
//
// WHEN IT ENDS. Whichever comes first:
//   - ON THE TRACK: within ON_TRACK_M of the centre line;
//   - THE RIGHT WAY: travelling (TravelHeading, not the yaw: a bike can point
//     anywhere while it rolls) within RIGHT_WAY_DEG of the track's direction
//     for RIGHT_WAY_M of riding. Distance, not time, so it needs no clock and a
//     bike standing still, or pointed the right way but not moving, keeps it.
// A crash re-arms it. A step longer than TELEPORT_M between two updates is a
// warp (a reset to the track, the pit box), not riding the right way.
//
// THE ANCHOR: where on the track the trail starts, and what "on the track" and
// "the track's way" are measured against. The game's track position is the
// NEAREST point of the centre line, so a rider who tumbles from one section
// towards another would have it jump there, and the trail would point along
// the wrong bit of track (a cut) and end the moment they reached it. So the
// anchor follows moves of up to FOLLOW_M (riding, or walking along the
// section left) and holds through the crash. A bigger jump is another
// section, and before the crash too it only counts once the rider has RIDDEN
// ALONG it: JUMP_RIDE_M of travel with the track position keeping up
// (JUMP_ALONG of it). Being near its centre line is not enough: a rider who
// flies off one section over another, or runs wide across it, is within a few
// metres of it for a moment but moving across it (his Forest tape: 19 m of
// travel, 4 m along). A cut ridden on, or a wide line, keeps up and counts.
// JUMP_RIDE_M is a full FOLLOW_M: landing a jump on a section and rolling on
// along it before going down is not back on the track (his 10 Nov tape, twice:
// 10 m along, then down).
// (Distance from the point left is no test: that flight ended over 50 m from
// it.) Leaving the pits starts it afresh.
//
// REJOINING ELSEWHERE. A rider who does end up on another section (ridden
// across to it, or put there by the game's reset to the nearest track) is not
// lost any more, but the anchor would point back at the old one for up to a
// lap. So a warp (not crashed) moves the anchor to where the rider now is,
// and being on the NEAREST section and riding its way for RIGHT_WAY_M ends
// the trail too. Standing on it, or walking it the wrong way, does not: the
// trail still shows the section left.
//
// THE CHEVRONS. CHEVRON_COUNT of them, CHEVRON_SPACING track widths apart,
// march ahead along the track and loop every PERIOD_S; each fades in at the
// start of the run and out at its end, so the loop has no visible seam.
//
// Pure and header-only, pinned by tests/unit/test_track_way_hint.cpp.
// ============================================================================
#pragma once

#include <algorithm>
#include <cmath>

class TrackWayHint {
public:
    static constexpr float ON_TRACK_M = 5.0f;
    static constexpr float RIGHT_WAY_DEG = 60.0f;
    static constexpr float RIGHT_WAY_M = 3.0f;
    static constexpr float TELEPORT_M = 10.0f;
    static constexpr float FOLLOW_M = 25.0f;   // a bigger move of the track position is another section
    static constexpr float JUMP_RIDE_M = 25.0f;   // travel on a jumped-to section before it counts...
    static constexpr float JUMP_ALONG = 0.7f;     // ...with the track position moving this much of it

    static constexpr int CHEVRON_COUNT = 5;
    static constexpr float CHEVRON_SPACING = 1.4f;   // track widths between chevrons
    static constexpr float CHEVRON_SIZE = 0.8f;      // of a split arrow
    static constexpr float PERIOD_S = 0.9f;          // one chevron's step forward
    static constexpr float FADE_SPAN = 0.25f;        // of the run, at each end
    static constexpr float DARKEN = 0.7f;            // of the rider's marker colour

    void arm() { m_active = true; m_rightWayM = 0.0f; }
    // Leaving the pits: the anchor is wherever the rider now is.
    void armFresh() { arm(); m_hasAnchor = false; m_hasLast = false; m_hasJump = false; }
    void reset() { m_active = false; m_rightWayM = 0.0f; m_hasLast = false; m_hasAnchor = false; m_hasJump = false; }
    bool active() const { return m_active; }
    bool hasAnchor() const { return m_hasAnchor; }
    float anchorM() const { return m_anchorM; }

    // Every update, before update(): the rider's world position and track
    // position as centre-line metres (0..length). Measures the step since the
    // last one and moves the anchor (see THE ANCHOR).
    void follow(float posX, float posZ, float meters, float length, bool crashed) {
        bool warped = false;
        m_step = 0.0f;
        if (m_hasLast) {
            const float dx = posX - m_lastX, dz = posZ - m_lastZ;
            m_step = std::sqrt(dx * dx + dz * dz);
            if (m_step > TELEPORT_M) { m_step = 0.0f; warped = true; }
        }
        m_lastX = posX;
        m_lastZ = posZ;
        m_hasLast = true;

        if (!m_hasAnchor) { m_anchorM = meters; m_hasAnchor = true; m_hasJump = false; return; }
        if (crashed) { m_hasJump = false; return; }
        if (!warped && std::fabs(wrapM(meters - m_anchorM, length)) > FOLLOW_M) {
            if (m_active || !riddenAlong(meters, length)) return;
        }
        m_anchorM = meters;
        m_hasJump = false;
    }

    // The same update, after follow(). At the anchor: offTrackM, the distance
    // from the centre line, and travelOffDeg, travel heading minus the track's
    // direction. The same two at the rider's own (nearest) track position.
    void update(bool crashed, float offTrackM, float travelOffDeg, float nearOffTrackM, float nearOffDeg) {
        if (crashed) { arm(); return; }
        if (!m_active) return;
        if (offTrackM <= ON_TRACK_M) { m_active = false; return; }
        const bool anchorWay = std::fabs(wrapDeg(travelOffDeg)) <= RIGHT_WAY_DEG;
        const bool nearWay = nearOffTrackM <= ON_TRACK_M && std::fabs(wrapDeg(nearOffDeg)) <= RIGHT_WAY_DEG;
        if (anchorWay || nearWay) {
            m_rightWayM += m_step;
            if (m_rightWayM >= RIGHT_WAY_M) m_active = false;
        } else {
            m_rightWayM = 0.0f;
        }
    }

    // Chevron i's place along the run, 0 (nearest point) to 1 (its far end),
    // at loop phase 0..1.
    static float chevronAlong(int i, float phase) {
        return (static_cast<float>(i) + phase) / static_cast<float>(CHEVRON_COUNT);
    }
    // Its opacity there, 0..1: in over the first FADE_SPAN, out over the last.
    static float chevronFade(float along) {
        return std::clamp(std::min(along, 1.0f - along) / FADE_SPAN, 0.0f, 1.0f);
    }
    // The loop phase at a time in seconds.
    static float phaseAt(double seconds) {
        const double p = std::fmod(seconds / PERIOD_S, 1.0);
        return static_cast<float>(p < 0.0 ? p + 1.0 : p);
    }

    // Signed metres, -length/2..length/2.
    static float wrapM(float d, float length) {
        d = std::fmod(d, length);
        if (d > length * 0.5f) d -= length;
        if (d < -length * 0.5f) d += length;
        return d;
    }

    // -180..180
    static float wrapDeg(float a) {
        a = std::fmod(a + 180.0f, 360.0f);
        if (a < 0.0f) a += 360.0f;
        return a - 180.0f;
    }

private:
    float m_lastX = 0.0f, m_lastZ = 0.0f;
    float m_rightWayM = 0.0f;
    float m_step = 0.0f;
    float m_anchorM = 0.0f;
    bool m_hasAnchor = false;
    bool m_hasLast = false;
    bool m_active = false;
    // A held jump to another section: where its track position is now, and
    // how far the rider has travelled since, and moved along it.
    float m_jumpM = 0.0f, m_jumpRideM = 0.0f, m_jumpAlongM = 0.0f;
    bool m_hasJump = false;

    // Off the trail, a jump of the track position: true once the rider has
    // ridden along the new section (see THE ANCHOR).
    bool riddenAlong(float meters, float length) {
        if (!m_hasJump || std::fabs(wrapM(meters - m_jumpM, length)) > FOLLOW_M) {
            m_hasJump = true;   // a new jump: start counting
            m_jumpRideM = m_jumpAlongM = 0.0f;
        } else {
            m_jumpRideM += m_step;
            m_jumpAlongM += wrapM(meters - m_jumpM, length);
        }
        m_jumpM = meters;
        return m_jumpRideM >= JUMP_RIDE_M && std::fabs(m_jumpAlongM) >= JUMP_ALONG * m_jumpRideM;
    }
};

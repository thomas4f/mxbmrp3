// ============================================================================
// hud/map_hud_way.cpp
// The Map's "this way" trail: after a crash or on leaving the pits, a short run
// of chevrons along the track from the nearest point of the centre line, until
// the rider is back on the track or riding its way. When it shows and where its
// chevrons go is hud/track_way_hint.h; this file feeds it and draws it.
//
// WHERE IT STARTS is the anchor (track_way_hint.h): where the rider left the
// track, from the game's track position placed on the centre line as the ghost
// and the segment lines are (trackPosMeters). Not the track position itself:
// that snaps to the NEAREST bit of centre line, so a tumble towards another
// section of track would move the trail there and invite a cut.
//
// THE LOOK is a split arrow's triangle, smaller, in the rider's marker colour
// darkened, so it follows Marker colors and a tracked rider's own colour. It
// draws before every rider, so all rider icons sit on top of it, and it is one
// of the Track markers: off with them.
// ============================================================================
#include "map_hud.h"
#include "map_hud_internal.h"
#include "../core/plugin_data.h"
#include "../core/plugin_constants.h"
#include "../core/plugin_utils.h"
#include "../core/tracked_riders_manager.h"
#include "../core/travel_heading.h"
#include <chrono>
#include <cmath>

using namespace map_hud_detail;

bool MapHud::trackPosMeters(float trackPos, float& outMeters, float& outLength) const {
    const float totalLength = m_centerlineLength;
    if (m_trackSegments.empty() || totalLength <= 0.0f) return false;
    const float sfOffset = (m_sfMeters > 0.0f) ? m_sfMeters : 0.0f;
    float meters = std::fmod(trackPos * totalLength + sfOffset, totalLength);
    if (meters < 0.0f) meters += totalLength;
    outMeters = meters;
    outLength = totalLength;
    return true;
}

void MapHud::armTrackWay() {
    // On the grid nobody is lost: the gate faces the track.
    if (PluginData::getInstance().getSessionData().sessionState & PluginConstants::SessionState::PRE_START) return;
    m_trackWay.armFresh();
    m_trackWayRaceNum = PluginData::getInstance().getPlayerRaceNum();
}

// Once per position batch: the anchor follows the rider's track position, and
// while the trail shows, the rider is placed against the centre line at the
// ANCHOR (not wherever the track position has jumped to) and at their own
// nearest point (a rejoin on another section, track_way_hint.h).
void MapHud::updateTrackWay() {
    const int displayRaceNum = PluginData::getInstance().getDisplayRaceNum();
    if (displayRaceNum != m_trackWayRaceNum) {
        m_trackWay.reset();
        m_trackWayRaceNum = displayRaceNum;
    }
    for (const auto& pos : m_riderPositions) {
        if (pos.raceNum != displayRaceNum) continue;
        float meters, length;
        if (!trackPosMeters(pos.trackPos, meters, length)) {
            m_trackWay.reset();
            return;
        }
        const bool crashed = pos.crashed != 0;
        m_trackWay.follow(pos.posX, pos.posZ, meters, length, crashed);
        float offTrackM = 0.0f, travelOffDeg = 0.0f, nearOffTrackM = 0.0f, nearOffDeg = 0.0f;
        if (m_trackWay.active() && !crashed) {
            const float heading = DisplayHeading::getInstance().headingFor(pos.raceNum, pos.yaw);
            float x, y, angle;
            if (centerlinePositionAt(m_trackWay.anchorM(), x, y, angle)) {
                offTrackM = std::hypot(pos.posX - x, pos.posZ - y);
                travelOffDeg = heading - angle;
            }
            if (centerlinePositionAt(meters, x, y, angle)) {   // the nearest section's, for REJOINING ELSEWHERE
                nearOffTrackM = std::hypot(pos.posX - x, pos.posZ - y);
                nearOffDeg = heading - angle;
            }
        }
        m_trackWay.update(crashed, offTrackM, travelOffDeg, nearOffTrackM, nearOffDeg);
        return;
    }
}

void MapHud::renderTrackWay(const Unified::TrackPositionData& rider, const RiderPass& pass) {
    const RaceEntryData* entry = PluginData::getInstance().getRaceEntry(rider.raceNum);
    if (!entry || !m_trackWay.hasAnchor() || m_centerlineLength <= 0.0f) return;
    const float meters = m_trackWay.anchorM();
    const float length = m_centerlineLength;

    const TrackedRiderConfig* trackedConfig = TrackedRidersManager::getInstance().getTrackedRider(entry->name);
    const unsigned long color = PluginUtils::darkenColor(
        riderMarkerColor(rider, *entry, trackedConfig, true, pass), TrackWayHint::DARKEN);
    const float run = markerTrackWidth() * TrackWayHint::CHEVRON_SPACING * TrackWayHint::CHEVRON_COUNT;
    const double seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const float phase = TrackWayHint::phaseAt(seconds);

    int drawn = 0;
#if defined(MXBMRP3_TEST_BUILD)
    float aheadMin = 0.0f, aheadMax = 0.0f;
#endif
    for (int i = 0; i < TrackWayHint::CHEVRON_COUNT; ++i) {
        const float along = TrackWayHint::chevronAlong(i, phase);
        const float fade = TrackWayHint::chevronFade(along);
        if (fade <= 0.0f) continue;
        RaceMarker chevron;
        chevron.meters = std::fmod(meters + along * run, length);
        if (!centerlinePositionAt(chevron.meters, chevron.worldX, chevron.worldY, chevron.angleDeg)) continue;
        chevron.valid = true;
        MarkerFrame f = markerFrame(chevron);
        f.width *= TrackWayHint::CHEVRON_SIZE;
        SPluginQuad_t quad;
        if (!markerArrowQuad(f, *pass.rotation, pass.clipLeft, pass.clipTop, pass.clipRight, pass.clipBottom, quad)) {
            continue;
        }
        quad.m_ulColor = fadeAlpha(color, fade * edgeFade(quad.m_aafPos[0][0], quad.m_aafPos[0][1]));
        m_quads.push_back(quad);
#if defined(MXBMRP3_TEST_BUILD)
        // Where it actually sits, signed along the track from the anchor.
        float ahead = std::fmod(chevron.meters - m_trackWay.anchorM(), length);
        if (ahead > length * 0.5f) ahead -= length;
        if (ahead < -length * 0.5f) ahead += length;
        if (drawn == 0 || ahead < aheadMin) aheadMin = ahead;
        if (drawn == 0 || ahead > aheadMax) aheadMax = ahead;
#endif
        ++drawn;
    }
#if defined(MXBMRP3_TEST_BUILD)
    m_testTrackWayChevrons = drawn;
    m_testTrackWayColor = color;
    m_testTrackWayEnd = m_quads.size();
    m_testTrackWayAheadM[0] = aheadMin;
    m_testTrackWayAheadM[1] = aheadMax;
    m_testTrackWayAheadM[2] = run;
#else
    (void)drawn;
#endif
}

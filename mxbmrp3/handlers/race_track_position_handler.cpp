// ============================================================================
// handlers/race_track_position_handler.cpp
// Processes race track position data for all riders
// ============================================================================
#include "race_track_position_handler.h"
#include "../core/plugin_data.h"
#include "../core/plugin_constants.h"
#include "../core/hud_manager.h"
#include "../core/spotter_manager.h"
#include "../core/travel_heading.h"

void Handlers::handleRaceTrackPosition(int iNumVehicles, Unified::TrackPositionData* pasRaceTrackPosition,
                                       int iNumGameVehicles) {
    // Defensive null check and bounds validation
    if (!pasRaceTrackPosition || iNumVehicles <= 0) return;
    const int numGame = iNumGameVehicles < 0 ? 0 : (iNumGameVehicles > iNumVehicles ? iNumVehicles : iNumGameVehicles);

    PluginData& pluginData = PluginData::getInstance();

    // The display rider's direction of travel, BEFORE anything below reads it:
    // the Map's rotation, the Radar and the spotter's left/right all turn by it.
    DisplayHeading::getInstance().update(iNumVehicles, pasRaceTrackPosition,
                                         pluginData.getDisplayRaceNum());

    // Forward rider positions to map HUD (fast path - no processing)
    HudManager::getInstance().updateRiderPositions(iNumVehicles, pasRaceTrackPosition);

    int sessionTime = pluginData.getSessionTime();

    // Track which riders are in this batch (for stale gap detection)
    pluginData.updateActiveTrackPosRiders(iNumVehicles, pasRaceTrackPosition);

    // Always update track positions (needed for wrong-way detection in all session types)
    for (int i = 0; i < iNumVehicles; ++i) {
        const Unified::TrackPositionData& pos = pasRaceTrackPosition[i];
        const StandingsData* standing = pluginData.getStanding(pos.raceNum);
        int numLaps = standing ? standing->numLaps : 0;

        pluginData.updateTrackPosition(
            pos.raceNum,
            pos.trackPos,
            numLaps,
            pos.crashed,
            sessionTime
        );
    }

    // Every rider's lap as a trace, for the Server best reference. Every
    // session: the server best matters most in practice and qualifying.
    pluginData.recordFieldLapTraces(iNumVehicles, pasRaceTrackPosition);

    // Spotter proximity/hazard detectors tick on this batch. BEFORE the
    // race-session early-return below: the spotter also calls practice and
    // qualifying (blue flags, hazards, riders closing). One bool test when
    // the spotter is disabled.
    // The game's riders only: another plugin's riders are not on the track
    // to be called out (core/outside_riders_reader.h)
    SpotterManager::getInstance().onTrackPositions(numGame, pasRaceTrackPosition);

    const SessionData& sessionData = pluginData.getSessionData();
    const bool inProgress =
        (sessionData.sessionState & PluginConstants::SessionState::IN_PROGRESS) != 0;

    // Roost. ANY session in progress, not races only: following someone round a
    // practice session is the same riding, and the row's sentence never said
    // race - the only thing that implied it was the page it sits on. What the
    // gate still keeps out is a grid: a race's pre-start is not IN_PROGRESS.
    //
    // And only while the player is RIDING: a replay and a spectated race deliver
    // the same batches with the player's own bike among them, and a bike that is
    // not moving is not riding (that half is in recordProximity, which is where
    // the speed is). Ended rather than paused, like every other gap here.
    if (inProgress && pluginData.isPlayerRunning()) {
        pluginData.updateProximity(numGame, pasRaceTrackPosition);   // a stat: the game's riders only
    } else {
        pluginData.endProximity();
    }

    // Live gaps stay RACE-only: they are the standings' running order, and there
    // is no order to keep in a practice session.
    if (!pluginData.isRaceSession() || !inProgress) return;
    pluginData.updateRealTimeGaps();
}

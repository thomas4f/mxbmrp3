// ============================================================================
// handlers/race_session_handler.cpp
// Processes race session lifecycle data (race session init/deinit)
// ============================================================================
#include "race_session_handler.h"
#include "../core/outside_riders_reader.h"
#include "../core/handler_singleton.h"
#include "../diagnostics/logger.h"
#include "../core/plugin_data.h"
#include "../core/stats_manager.h"
#include "../core/spotter_manager.h"
#include "../core/plugin_utils.h"
#include "../core/fmx_manager.h"

#include <algorithm>

// Log "Session started" event with optional format detail (e.g., "3:00 + 2 laps")
static void logSessionStarted(PluginData& data, const char* sessionStr, int sessionLength, int sessionNumLaps) {
    EventText eventMsg;
    eventMsg.format(N_("%s started"), sessionStr);

    // The Session and Timing panels' helper: "Race 1 started: 10 laps". English
    // here (shown false), as the Event Log stores it.
    char detail[32];
    PluginUtils::formatSessionFormatWords(sessionLength, sessionNumLaps, detail, sizeof(detail));
    if (detail[0] != '\0') {
        data.addEventLogEntry(EventLogType::SessionStarted, eventMsg, detail);
    } else {
        data.addEventLogEntry(EventLogType::SessionStarted, eventMsg);
    }
}

void Handlers::handleRaceSession(Unified::RaceSessionData* psRaceSession) {
    HANDLER_NULL_CHECK(psRaceSession);

    int eventType = PluginData::getInstance().getSessionData().eventType;
    DEBUG_INFO_F("RaceSession changed: session=%d (%s), state=0x%X (%s), length=%d, numLaps=%d",
        psRaceSession->session, PluginUtils::getSessionString(eventType, psRaceSession->session),
        psRaceSession->sessionState, PluginUtils::getSessionStateString(psRaceSession->sessionState),
        psRaceSession->sessionLength, psRaceSession->sessionNumLaps);

    // Log race format interpretation for debugging
    if (psRaceSession->sessionLength > 0 && psRaceSession->sessionNumLaps > 0) {
        DEBUG_INFO_F("[RACE FORMAT] Timed+Laps race: %d ms + %d extra laps after timer",
            psRaceSession->sessionLength, psRaceSession->sessionNumLaps);
    } else if (psRaceSession->sessionLength > 0) {
        DEBUG_INFO_F("[RACE FORMAT] Pure timed race: %d ms", psRaceSession->sessionLength);
    } else if (psRaceSession->sessionNumLaps > 0) {
        DEBUG_INFO_F("[RACE FORMAT] Pure lap race: %d laps", psRaceSession->sessionNumLaps);
    }

    // Clear session-specific data when a new session starts
    // Note: event log persists across sessions within a race weekend (practice -> qualifying -> race).
    // It is only cleared on full event exit via PluginData::clear().
#if GAME_HAS_FMX
    FmxManager::getInstance().reset();
#endif
    PluginData::getInstance().clearAllIdealLap();
    PluginData::getInstance().clearAllLapLog();
    PluginData::getInstance().clearLiveGapTimingPoints();
    PluginData::getInstance().resetAllLapTimers();

    // Reset race finish tracking (overtime and leader finish time)
    PluginData::getInstance().setOvertimeStarted(false);
    PluginData::getInstance().setFinishLap(-1);
    PluginData::getInstance().setLastSessionTime(0);
    PluginData::getInstance().setLeaderFinishTime(-1);
    PluginData::getInstance().setRaceOverClock(0);
    PluginData::getInstance().setSessionTimeExpired(false);
    PluginData::getInstance().resetStandingsFinishState();
    PluginData::getInstance().resetLeaderChangeTracking();
    PluginData::getInstance().clearRaceStartPositions();
    PluginData::getInstance().clearPositionReferences();

    // Update plugin data store
    PluginData::getInstance().setSession(psRaceSession->session);
    PluginData::getInstance().setSessionSeries(psRaceSession->sessionSeries);  // KRP heat index (0 on other games)
    PluginData::getInstance().setSessionState(psRaceSession->sessionState);
    SpotterManager::getInstance().onSessionState(psRaceSession->sessionState);
    PluginData::getInstance().setSessionLength(psRaceSession->sessionLength);
    PluginData::getInstance().setSessionNumLaps(psRaceSession->sessionNumLaps);
    PluginData::getInstance().setConditions(static_cast<int>(psRaceSession->conditions));
    PluginData::getInstance().setAirTemperature(psRaceSession->airTemperature);
    PluginData::getInstance().setTrackTemperature(psRaceSession->trackTemperature);

    // Increment session generation so HUDs can reliably detect new sessions
    // even when session type doesn't change (e.g. Practice→Practice on different track/bike)
    PluginData::getInstance().incrementSessionGeneration();

    // Event log: log initial session state
    // Practice/qualifying arrive directly with state=IN_PROGRESS (16), skipping
    // handleRaceSessionState entirely. Races arrive with PRE_START (256) and later
    // transition to IN_PROGRESS via handleRaceSessionState.
    // eventType persists across sessions within a race event (set by handleEventInit or
    // defaults to Race=2). Safe to use here since RaceSession fires within an active event.
    const char* sessionStr = PluginUtils::getSessionString(
        PluginData::getInstance().getSessionData().eventType, psRaceSession->session);
    if (sessionStr) {
        auto& data = PluginData::getInstance();
        int state = psRaceSession->sessionState;

        if (state & PluginConstants::SessionState::IN_PROGRESS) {
            // Session starts directly in progress (practice/qualifying)
            logSessionStarted(data, sessionStr, psRaceSession->sessionLength, psRaceSession->sessionNumLaps);
        } else if (state & PluginConstants::SessionState::PRE_START) {
            EventText eventMsg;
            eventMsg.format(N_("%s: Pre-Start"), sessionStr);
            data.addEventLogEntry(EventLogType::SessionPreStart, eventMsg);
        }
    }
}

// Time+laps: the game's own "time is up". When the clock runs out the game
// re-sends IN_PROGRESS (carrying the session length) one classification tick
// AFTER the classification clock first reads negative, and the bonus laps count
// from THIS moment: a leader who crosses the line inside that gap (~30 ms
// offline, ~70 ms online) completed a lap the game counts as run before expiry.
// The finish lap armed at the negative tick (race_classification_handler) is
// then one short - CHECKERED, FINAL LAP and the finish a lap early. Re-derive it
// here from the laps the leader has completed by now. Once only; a re-send long
// after expiry is not this moment and leaves the armed lap alone, as does a
// session that never sends one (pure-time sessions don't). Recorded in-game in
// both a solo qualifying and an online race; pinned by session_format_test.
static void confirmOvertimeFinishLap(PluginData& data, const Unified::RaceSessionStateData& state) {
    const SessionData& s = data.getSessionData();
    if (!(state.sessionState & PluginConstants::SessionState::IN_PROGRESS) ||
        !(s.sessionState & PluginConstants::SessionState::IN_PROGRESS) ||
        state.session != s.session || !s.overtimeStarted || s.finishLapConfirmed ||
        s.sessionLength <= 0 || s.sessionNumLaps <= 0 || s.finishLap <= 0 ||
        data.getSessionTime() < -SessionData::FINISH_LAP_CONFIRM_WINDOW_MS) {
        return;
    }

    // RaceLap reaches the lap log at the crossing; the classification's lap count
    // only on the next tick, which comes AFTER this callback.
    int leaderLaps = s.finishLap - s.sessionNumLaps;
    const std::vector<int>& order = data.getClassificationOrder();
    if (!order.empty()) {
        const std::deque<LapLogEntry>* log = data.getLapLog(order.front());
        if (log && !log->empty()) leaderLaps = std::max(leaderLaps, log->front().lapNum + 1);
    }
    const int finishLap = leaderLaps + s.sessionNumLaps;
    if (finishLap != s.finishLap) {
        DEBUG_INFO_F("[OVERTIME CONFIRMED] leader crossed before the game's time-up, finishLap %d -> %d",
            s.finishLap, finishLap);
    }
    data.setFinishLap(finishLap, /*confirmed=*/true);
}

void Handlers::handleRaceSessionState(Unified::RaceSessionStateData* psRaceSessionState) {
    HANDLER_NULL_CHECK(psRaceSessionState);

    int eventType = PluginData::getInstance().getSessionData().eventType;
    DEBUG_INFO_F("RaceSessionState changed: session=%d (%s), state=0x%X (%s)",
        psRaceSessionState->session, PluginUtils::getSessionString(eventType, psRaceSessionState->session),
        psRaceSessionState->sessionState, PluginUtils::getSessionStateString(psRaceSessionState->sessionState));

    confirmOvertimeFinishLap(PluginData::getInstance(), *psRaceSessionState);

    // When race transitions to "in progress" (state 16), reset timing state
    // This prevents false overtime detection when transitioning from pre-start (256)
    // where sessionTime values during countdown could falsely trigger the positive→negative transition
    // Also clear live gap timing points to prevent stale RTG values from pre-start
    // (track position updates during pre-start would otherwise contaminate RTG calculations)
    //
    // Guard: only reset on initial transition TO state 16, not on re-fires.
    // The game re-sends state 16 when overtime starts, which would wipe out
    // accumulated RTG data mid-race.
    // IMPORTANT: This check must happen BEFORE setSessionState() below,
    // since we compare against the cached (old) state to detect the transition.
    if ((psRaceSessionState->sessionState & PluginConstants::SessionState::IN_PROGRESS) &&
        !(PluginData::getInstance().getSessionData().sessionState & PluginConstants::SessionState::IN_PROGRESS)) {
        PluginData::getInstance().setLastSessionTime(0);
        PluginData::getInstance().clearLiveGapTimingPoints();

        // Standing (grid) start: this RaceSessionState flip is NOT the race start. After it the
        // race sits in a VARIABLE gate hold (the classification reports state=Complete/0x20), then
        // the gate DROPS - the classification flips to IN_PROGRESS and the race clock starts. So
        // arm the gate-drop watcher here (the classification handler anchors the lap timer when the
        // classification flips to racing) instead of anchoring now, which would count the whole
        // gate hold as dead lap time ("timer started too soon"). Only standing starts reach this
        // transition (races + grid qualifying pass through PRE_START); pit-start sessions arrive
        // already IN_PROGRESS via handleRaceSession and never get here, so their per-lap-from-S/F
        // timing is unchanged. Not gated on isRaceSession() because grid qualifying needs it too.
        PluginData::getInstance().armGateDropDetect();

        // Race just went green: snapshot the starting grid so the standings HUD can
        // show positions gained/lost. Only races reach this transition (practice/qualify
        // arrive already IN_PROGRESS via handleRaceSession); the guard is belt-and-braces.
        // A restart re-enters PRE_START then IN_PROGRESS, so this re-snapshots the new grid.
        if (PluginData::getInstance().isRaceSession()) {
            PluginData::getInstance().snapshotRaceStartPositions();
        }
    }

    // The spotter keeps its own copy, set BEFORE the logging below: the
    // PluginData store at the end of this function is what the change
    // detection here compares against, so it cannot move earlier — and a cue
    // firing on this transition needs the state being entered, not left.
    SpotterManager::getInstance().onSessionState(
        psRaceSessionState->sessionState);

    // RACE OVER is the game's own word that nobody still out there will get a
    // finish time. The classification-time record (race_classification_handler)
    // waits for the field to SETTLE, and a rider who quit without the
    // classification ever dropping them keeps it waiting for good - the race
    // then landed only at RunDeinit, back in the menus, where no Draw could show
    // the toasts, which is why they first appeared when the server went to
    // practice. Same gates as that path: a race, and the player out there (a
    // replay delivers these states with no RunStart). Idempotent, and the player
    // must have a finish time of their own; RunDeinit stays the last backstop.
    // `final`: the classification is as final here as it will ever be, so the
    // two marks that may have waited for lap logs still filling at the flag (the
    // finishing margin, the last-lap pass) are retried now too, not only at
    // RunDeinit where their toasts could not show either.
    if ((psRaceSessionState->sessionState & PluginConstants::SessionState::RACE_OVER) &&
        PluginData::getInstance().isRaceSession() && PluginData::getInstance().isPlayerRunning() &&
        !OutsideRiders::seenThisEvent()) {   // not a real race (race_classification_handler)
        StatsManager::getInstance().tryRecordRaceFinish(PluginData::getInstance(), /*final=*/true);
    }

    // Event log: session state changes
    {
        auto& data = PluginData::getInstance();
        int oldState = data.getSessionData().sessionState;

        // Only log meaningful transitions (not re-fires of the same state)
        if (psRaceSessionState->sessionState != oldState) {
            const SessionData& sessionData = data.getSessionData();
            const char* sessionStr = PluginUtils::getSessionString(sessionData.eventType, psRaceSessionState->session);
            const char* stateStr = PluginUtils::getSessionStateString(psRaceSessionState->sessionState);

            if (sessionStr && stateStr) {
                // "In Progress" means race/session started (e.g., "Race 1 started (03:00 + 2L)")
                if (psRaceSessionState->sessionState & PluginConstants::SessionState::IN_PROGRESS) {
                    logSessionStarted(data, sessionStr, sessionData.sessionLength, sessionData.sessionNumLaps);
                } else {
                    // Log other state transitions with natural phrasing
                    EventText eventMsg;
                    int state = psRaceSessionState->sessionState;
                    bool isComplete = (state & PluginConstants::SessionState::RACE_OVER) ||
                                      (state & PluginConstants::SessionState::FINISHED);
                    bool isPreStart = (state & PluginConstants::SessionState::PRE_START) ||
                                      (state & PluginConstants::SessionState::SIGHTING_LAP);
                    if (state & PluginConstants::SessionState::RACE_OVER) {
                        eventMsg.format(N_("%s ended"), sessionStr);
                    } else if (state & PluginConstants::SessionState::FINISHED) {
                        eventMsg.format(N_("%s complete"), sessionStr);
                    } else if (state & PluginConstants::SessionState::CANCELLED) {
                        eventMsg.format(N_("%s cancelled"), sessionStr);
                    } else {
                        eventMsg.format(N_("%s: %s"), sessionStr, stateStr);
                    }
                    // logType, not eventType: the enclosing scope already has an
                    // `int eventType` (the SESSION's event type from PluginData).
                    EventLogType logType = isComplete  ? EventLogType::SessionComplete :
                                           isPreStart  ? EventLogType::SessionPreStart :
                                                         EventLogType::SessionStateChange;
                    data.addEventLogEntry(logType, eventMsg);
                }
            }
        }
    }

    // Update plugin data store
    // Note: Do NOT update sessionLength here - it changes during the race to countdown/other values
    // We keep the initial sessionLength from RaceSession for race format display
    PluginData::getInstance().setSession(psRaceSessionState->session);
    PluginData::getInstance().setSessionSeries(psRaceSessionState->sessionSeries);  // KRP heat index (0 on other games)
    PluginData::getInstance().setSessionState(psRaceSessionState->sessionState);
}

// ============================================================================
// handlers/race_classification_handler.cpp
// Processes race classification and standings calculations
// ============================================================================
#include "race_classification_handler.h"
#include "../core/handler_singleton.h"
#include "../diagnostics/logger.h"
#include "../core/outside_riders_reader.h"
#include "../core/plugin_data.h"
#include "../core/spotter_manager.h"
#include "../core/plugin_utils.h"
#include "../core/hud_manager.h"
#include "../core/stats_manager.h"
#include "../core/class_underdog.h"
#include "draw_handler.h"

void Handlers::handleRaceClassification(
    Unified::RaceClassificationData* psRaceClassification,
    Unified::RaceClassificationEntry* pasRaceClassificationEntry,
    int iNumEntries)
{
    HANDLER_NULL_CHECK(psRaceClassification);
    HANDLER_NULL_CHECK(pasRaceClassificationEntry);
    if (iNumEntries <= 0) return;  // Defensive bounds check

    // Event logging handled by PluginManager
    PluginData& pluginData = PluginData::getInstance();

    // Store current session time and state for real-time gap calculations.
    // RACE OVER restarts the game's clock from zero, and the classification that
    // carries the final crossing is already on the restarted one (30 ms), so a
    // finish read from it came out as "30 ms" in a lap race and the session
    // length less 30 ms in a timed one. Hold the clock at its last running value
    // instead: that is when the leader finished. The restarted clock counts up
    // from there, so it is kept apart for a finish read later. Pinned by
    // session_format_test.
    int currentTime = psRaceClassification->sessionTime;
    if (!(psRaceClassification->sessionState & PluginConstants::SessionState::RACE_OVER)) {
        pluginData.setSessionTime(currentTime);
    } else {
        pluginData.setRaceOverClock(currentTime);
    }
    pluginData.setSessionState(psRaceClassification->sessionState);

    // Gate drop: on a grid start the classification sessionState flips from the gate hold
    // (Complete/0x20) to IN_PROGRESS when the gate actually drops and the race is underway. THIS is
    // the standing-start's true t0, so anchor the display rider's lap timer here (not at the earlier
    // RaceSessionState IN_PROGRESS flip). The live time then counts from the real start through the
    // grid->S/F run and matches the official splits, with no jump when the first split arrives.
    // Fires at most once per start (self-disarms); no-op for pit starts (never armed).
    if (pluginData.detectGateDrop(psRaceClassification->sessionState)) {
        pluginData.startLapTimerAtRaceStart(pluginData.getDisplayRaceNum());
        // The gate physically dropping — a moment only a standing start has,
        // and a different one from the session becoming active. This edge
        // already existed for the lap timer; the spotter just says it.
        SpotterManager::getInstance().onGateDrop();
        // Holeshot arms here, for a grid of at least two STARTERS - the riders
        // in the classification that drops the gate, less any marked DNS, which
        // is the same count the finish rows read (RaceFinish::starters), so a
        // rider sat in the pits makes a field for none of the three - and is
        // claimed by the first opening line. The per-race state starts over
        // here too, which is what makes a RESTARTED race count. See
        // StatsManager::onRaceStart(). ONLY WHILE THE PLAYER RIDES: a replay
        // delivers this same edge, and the stats must not start a race nobody
        // is riding. The lap timer and the spotter cue above are display, and
        // follow whoever is being watched.
        //
        // The same pass reads each starter's class for Underdog and Above
        // Your Weight (core/class_underdog.h): at the drop, because a rider who
        // leaves before the flag takes their class with them.
        // NOR WITH ANOTHER PLUGIN'S RIDERS IN THE FIELD: not a real race
        // (core/outside_riders_reader.h). Gated here (the holeshot arms only
        // here) and at the three finish paths - the flag below, RACE_OVER,
        // RunDeinit - which are the only places a race, a win, Charger or the
        // fastest lap is credited. Pinned by outside_riders_test.cpp.
        if (pluginData.isPlayerRunning() && !OutsideRiders::seenThisEvent()) {
            const int playerNum = pluginData.getPlayerRaceNum();
            int starters = 0;
            int otherMx1 = 0;
            ClassUnderdog::Family playerFamily = ClassUnderdog::Family::Other;
            for (int i = 0; i < iNumEntries; ++i) {
                const Unified::RaceClassificationEntry& e = pasRaceClassificationEntry[i];
                if (e.state == Unified::EntryState::DNS) continue;
                ++starters;
                const RaceEntryData* entry = pluginData.getRaceEntry(e.raceNum);
                const ClassUnderdog::Family family =
                    ClassUnderdog::familyOf(entry ? entry->category : nullptr);
                if (e.raceNum == playerNum) playerFamily = family;
                else if (family == ClassUnderdog::Family::MX1) ++otherMx1;
            }
            const bool underdog = ClassUnderdog::isUnderdog(playerFamily, starters - 1, otherMx1);
            StatsManager::getInstance().onRaceStart(starters, underdog);
        }
    }

    // Batch update all standings AND build classification order in single pass
    // This eliminates the duplicate iteration - both done in one tight loop
    pluginData.batchUpdateStandings(pasRaceClassificationEntry, iNumEntries);

    // Now the order includes the lap that was just completed, so the spotter's
    // lap report reads the standings AFTER that crossing rather than before
    // it. Same reason the "finished P#" event log entry is raised from
    // in here rather than from the lap handler.
    //
    // This also speaks a fastest lap held since the last classification — a
    // different cue deferred to this same moment, for a different reason (see
    // SpotterManager::PendingFastest).
    SpotterManager::getInstance().flushDeferredCues();

    // The race finish is recorded HERE, at the flag - not at RunDeinit, where it
    // used to be. The plugin gets no callbacks at all once the player is back in
    // the menus, so an achievement earned by finishing had no Draw to render its
    // toast into and first surfaced at the NEXT track load. Waiting for the field
    // to settle rather than for the player's own crossing also means the margin
    // to second and "every rider a lap down" are read off the final
    // classification instead of a mid-race one. Idempotent (m_raceFinishRecorded).
    // A field that never settles - a rider who quit without the classification
    // ever dropping them - is recorded at the game's RACE_OVER state instead
    // (race_session_handler), and handleRunDeinit stays the last backstop.
    // The trade: a penalty handed out AFTER the field is in no longer counts
    // against the race's clean run. Penalties are live race events (cutting, a
    // jump start), so in practice they land laps earlier.
    {
        // AND ONLY WHILE THE PLAYER IS OUT THERE. This fires off the all-rider
        // classification, which a replay delivers in full: without the gate,
        // watching a replay of your own race credits the race, the win, the
        // podium and the clean run a second time - and on a fresh launch, where
        // nothing has been recorded yet, watching one credits them at all.
        // RunStop clears the flag, and handleRunDeinit's final pass is still the
        // backstop for a player who pits before the field settles.
        StatsManager& stats = StatsManager::getInstance();
        if (!stats.raceFinishRecorded() && pluginData.isRaceSession() &&
            pluginData.isPlayerRunning() && pluginData.isRaceFieldSettled() &&
            !OutsideRiders::seenThisEvent()) {
            stats.tryRecordRaceFinish(pluginData);
        }
    }

    // Detect overtime start for time+laps races (skip if already detected)
    const SessionData& sessionData = pluginData.getSessionData();

    if (!sessionData.overtimeStarted && sessionData.sessionNumLaps > 0 && sessionData.sessionLength > 0) {
        // This is a time+laps race, check if overtime just started
        // Only detect when race is in progress (state 16), not during pre-start (256)
        // Pre-start can have negative sessionTime (countdown) which would falsely trigger this
        // Note: uses < 0 (strictly negative), not <= 0, because sessionTime == 0 means the clock
        // just hit zero — overtime hasn't started yet until the next tick goes negative.
        if (psRaceClassification->sessionState == 16 &&
            sessionData.lastSessionTime > 0 && psRaceClassification->sessionTime < 0 &&
            pasRaceClassificationEntry && iNumEntries > 0) {
            // Overtime just started! Capture leader's current lap
            // numLaps is the number of completed laps (0 = on first lap, 6 = completed 6 laps)
            const Unified::RaceClassificationEntry& leader = pasRaceClassificationEntry[0];
            int leaderCurrentLap = leader.numLaps;

            // Calculate finish lap: current lap + extra laps to complete
            // Leader finishes when numLaps > finishLap (i.e., they've COMPLETED finishLap)
            int finishLap = leaderCurrentLap + sessionData.sessionNumLaps;

            DEBUG_INFO_F("[OVERTIME STARTED] leader on lap %d, finishLap=%d (+%d laps), sessionNumLaps=%d",
                leaderCurrentLap, finishLap, sessionData.sessionNumLaps, sessionData.sessionNumLaps);

            pluginData.setFinishLap(finishLap);
            pluginData.setOvertimeStarted(true);

            // Event log: "Overtime" with the bonus laps in the DETAIL column
            // ("2L") for the race feed, and the same count as a NUMBER for the
            // spotter, which speaks "two laps after this one". The column is a
            // display format again — it used to be parsed back.
            char overtimeDetail[8];
            snprintf(overtimeDetail, sizeof(overtimeDetail), "%dL",
                     sessionData.sessionNumLaps);
            pluginData.addEventLogEntry(
                EventLogType::OvertimeStarted, N_("Overtime"), overtimeDetail, -1, -1,
                EventNumbers::bonus(sessionData.sessionNumLaps));
        }
    }

    // Detect session time expiry in non-race sessions (practice/warmup/qualifying)
    // When sessionTime transitions from positive to <=0, the session duration has elapsed.
    // Note: uses <= 0 (not < 0) because sessionTime == 0 means "time is up" — the session
    // has fully elapsed and riders crossing the line should be marked finished immediately.
    // Individual riders are marked finished as they cross the line (RaceLap).
    if (!sessionData.sessionTimeExpired && !pluginData.isRaceSession() &&
        sessionData.sessionLength > 0 &&
        psRaceClassification->sessionState == 16 &&
        sessionData.lastSessionTime > 0 && psRaceClassification->sessionTime <= 0) {

        DEBUG_INFO_F("[SESSION TIME EXPIRED] Non-race session time expired (lastSessionTime=%d, sessionTime=%d)",
            sessionData.lastSessionTime, psRaceClassification->sessionTime);

        pluginData.setSessionTimeExpired(true);

        // Event log: session time expired
        const char* sessionStr = PluginUtils::getSessionString(sessionData.eventType, sessionData.session);
        EventText eventMsg;
        eventMsg.format(N_("%s time expired"), sessionStr ? sessionStr : "Session");
        pluginData.addEventLogEntry(EventLogType::SessionTimeExpired, eventMsg);
    }

    pluginData.setLastSessionTime(psRaceClassification->sessionTime);
}

// ============================================================================
// handlers/race_lap_handler.cpp
// Processes race lap timing data for all riders
// ============================================================================
#include "race_lap_handler.h"
#include "../core/outside_riders_reader.h"
#include "../core/handler_singleton.h"
#include "../diagnostics/logger.h"
#include "../core/plugin_utils.h"
#include "../core/plugin_data.h"
#include "../core/stats_manager.h"
#include "../core/spotter_manager.h"
#include "../core/hud_manager.h"
#if GAME_HAS_RECORDS_PROVIDER
#include "../hud/records_hud.h"
#endif
#include <ctime>

namespace {

// Race distance at the line, for a lap-counted session: the finish and white-flag
// verdicts, their log line, and the Final lap event log rows.
void logRaceDistanceLap(PluginData& data, const SessionData& sessionData,
                        const Unified::RaceLapData* psRaceLap) {
    // lapNum is the lap just COMPLETED (not the lap we're starting)
    // This is clear from pure lap races: 3 RaceLap events for a 3-lap race
    int completedLapNum = psRaceLap->lapNum;

    // Determine finish status based on race type
    // For timed+laps: finishLap set during overtime, finish when completed > finishLap
    // For pure lap: finish when completedLap >= sessionNumLaps
    bool isFinished = false;
    bool isLastLap = false;
    if (sessionData.sessionLength > 0) {
        // Timed+laps race: use finishLap (set during overtime)
        isFinished = sessionData.finishLap > 0 && completedLapNum > sessionData.finishLap;
        // Not while the armed lap may be one short: with one added lap, the
        // leader crossing in the gap before the game's time-up completes the
        // armed lap, a lap the game counts as run before expiry, and the
        // white flag fired a lap early. The re-derived lap brings it back.
        isLastLap = sessionData.finishLap > 0 && completedLapNum == sessionData.finishLap &&
                    !sessionData.finishLapUnconfirmed(data.getSessionTime());
    } else {
        // Pure lap race: completedLap = laps finished so far
        isFinished = completedLapNum >= sessionData.sessionNumLaps;
        isLastLap = completedLapNum == sessionData.sessionNumLaps - 1;
    }

    DEBUG_INFO_F("[LAP COMPLETE] raceNum=%d completed lap %d of %d, finishLap=%d, overtimeStarted=%d, isLastLap=%s, isFinished=%s",
        psRaceLap->raceNum,
        completedLapNum,
        sessionData.sessionNumLaps,
        sessionData.finishLap,
        sessionData.overtimeStarted ? 1 : 0,
        isLastLap ? "YES" : "NO",
        isFinished ? "YES" : "NO");

    // Event log: the white flag, which is TWO moments and not one.
    //
    // The LEADER starting the last lap is a fact about the race, and fires
    // with no raceNum so it reads as session-level ("Final lap").
    //
    // YOU starting your last lap is a different moment — a lap or more
    // later if you are down the order, and the one that actually concerns
    // you. It fires with your race number, which is what lets the spotter
    // resolve "you" and reach final_lap_you. Only for the DISPLAY rider:
    // every other rider's last lap is noise on a full grid, the same
    // reason finished_other is default-quiet.
    if (isLastLap) {
        // YOURS wins when you are also the leader. Tested the other way
        // round — `position == 1` first, `else if` you — a player leading
        // the race only ever gets the session-level cue, and a pack that
        // mutes final_lap leaves the leader silent on their own last lap.
        // The two facts coincide there; the one about you is the one
        // worth having, and firing both would just say it twice.
        //
        // The two rows say DIFFERENT things, because on this branch a
        // mid-pack display rider gets both — the leader's when they take
        // the white flag, and their own a lap or more later. Identical
        // text there reads as the log repeating itself, and "Final lap"
        // stops describing the second one.
        if (psRaceLap->raceNum == data.getDisplayRaceNum()) {
            data.addEventLogEntry(EventLogType::FinalLap, N_("Your final lap"),
                                  nullptr, -1, psRaceLap->raceNum);
        } else if (data.getPositionForRaceNum(psRaceLap->raceNum) == 1) {
            data.addEventLogEntry(EventLogType::FinalLap, N_("Final lap"));
        }
    }

    // Note: "finished P#" event log entry is created in batchUpdateStandings()
    // where the classification order is freshly rebuilt, ensuring accurate positions.
}

// The lap's sectors, from the accumulated split times.
struct LapSectors {
    int sector1 = 0;
    int sector2 = 0;
    int sector3 = 0;
    int sector4 = -1;  // Only valid for 4-sector games (GP Bikes)
};

// Each sector is computed independently — a broken sector is zeroed out without
// affecting other sectors or lap validity. This handles tracks with misplaced split
// markers (e.g., split1 == lapTime, split2 == 0) gracefully.
// For 2-split games (MX Bikes): S1, S2, S3 (final sector)
// For 3-split games (GP Bikes): S1, S2, S3, S4 (final sector)
LapSectors sectorsFromSplits(int lapTime, int splitCount, int split1, int split2, int split3) {
    LapSectors s;
    if (lapTime > 0) {
        // Sector 1: valid if split1 is a proper sub-interval of the lap
        if (split1 > 0 && split1 < lapTime) {
            s.sector1 = split1;
        }

        if (splitCount >= 3) {
            // 3-split game (GP Bikes): 4 sectors
            if (split2 > split1 && split2 < lapTime) {
                s.sector2 = split2 - split1;
            }
            if (split3 > split2 && split3 < lapTime) {
                s.sector3 = split3 - split2;
                s.sector4 = lapTime - split3;
            }
        } else if (splitCount >= 2) {
            // 2-split game (MX Bikes): 3 sectors
            if (split2 > split1 && split2 < lapTime) {
                s.sector2 = split2 - split1;
                s.sector3 = lapTime - split2;
            }
        }
    }
    return s;
}

// The player's lap into the stats file; another rider's overall fastest lap
// takes the fastest-lap mark away from the player.
void recordLapStats(PluginData& data, const Unified::RaceLapData* psRaceLap, int raceNum,
                    int completedLapNumZeroIndexed, int lapTime, const LapSectors& s,
                    bool isLapValid) {
    if (raceNum == data.getPlayerRaceNum()) {
        bool isFastestLapForStats = (psRaceLap->bestFlag == 2);
        bool isRace = data.isRaceSession();
        // Riding, not watching: a replay reports the player's own laps back, and
        // the race rows must not be fed from one (see the classification
        // handler's finish gate).
        if (isRace && data.isPlayerRunning()) {
            // Where the player sits after this lap: Charger and Wire to Wire.
            const auto& order = data.getClassificationOrder();
            for (int i = 0; i < static_cast<int>(order.size()); ++i) {
                if (order[i] == raceNum) {
                    StatsManager::getInstance().exploration().onRaceLapPosition(
                        i + 1, completedLapNumZeroIndexed + 1);
                    break;
                }
            }
        }
        StatsManager::getInstance().recordLap(lapTime, s.sector1, s.sector2, s.sector3, s.sector4, isLapValid, isFastestLapForStats, isRace);
    } else if (psRaceLap->bestFlag == 2 && data.isRaceSession()) {
        // Another rider set the overall fastest lap — player no longer holds it
        StatsManager::getInstance().clearPlayerFastestLap();
    }
}

// The stats file's verdicts on the lap (player only), handed to the lap timer:
// they decide which live-gap references the lap becomes.
struct PbVerdicts {
    bool isAllTimePB = false;
    bool bikePbStored = false;
};

// All-time PB tracking is player-only (we only store the local player's history).
PbVerdicts updateAllTimePB(PluginData& data, const SessionData& sessionData, int raceNum,
                           int completedLapNumZeroIndexed, int lapTime, const LapSectors& s) {
    PbVerdicts v;
    StatsPersonalBestData pbEntry;
    pbEntry.lapTime = lapTime;
    pbEntry.sector1 = s.sector1;
    pbEntry.sector2 = s.sector2;
    pbEntry.sector3 = s.sector3;
    pbEntry.sector4 = s.sector4;
    pbEntry.setupName = sessionData.setupFileName;
    pbEntry.conditions = sessionData.conditions;
    pbEntry.timestamp = std::time(nullptr);
    // The best this lap is up against, read before the update replaces it.
    const StatsPersonalBestData* previousPb = StatsManager::getInstance().getPersonalBest(
        sessionData.trackId, sessionData.bikeName);
    const int previousPbMs = previousPb ? previousPb->lapTime : -1;

    // The store is always keyed by track+bike, but the notice must reflect what
    // the player is SHOWN as their all-time reference — under the default
    // PBScope::CATEGORY that is the fastest lap across every bike in the class.
    // Use beatsScopedBest, never stored: a first lap on a new bike in a class you
    // already have a faster time in is stored (that bike had no PB) yet is not an
    // all-time PB, and firing on it both shows green against a red Alltime row
    // and suppresses the genuine fastest-lap notice below.
    const PersonalBestUpdate pbUpdate = StatsManager::getInstance().updatePersonalBest(
        sessionData.trackId, sessionData.bikeName, pbEntry);
    v.isAllTimePB = pbUpdate.beatsScopedBest;
    v.bikePbStored = pbUpdate.stored;
    // Sandbagger: a PB stored on the last lap of a race. Asked of the
    // race-finish helper, never of sessionNumLaps: in a time + laps
    // race that is the BONUS lap count, and lap two of "8:00 + 2L"
    // earned the row minutes before the clock ran out. The helper
    // reads the lap the rider was ON, so it gets the count before
    // this crossing - and it covers a lapped rider's last lap too.
    const StandingsData* pbStanding = data.getStanding(raceNum);
    const int lapsAtLeaderFinish = pbStanding ? pbStanding->numLapsAtLeaderFinish : -1;
    if (pbUpdate.stored && data.isRaceSession() &&
        sessionData.isRiderOnLastLap(completedLapNumZeroIndexed, lapsAtLeaderFinish)) {
        StatsManager::getInstance().exploration().onSandbag();
    }
    if (v.isAllTimePB) {
        data.notifyAllTimePB(lapTime, previousPbMs);
        // The spotter speaks the same edge the notice latches on —
        // taken here so it never has to read (or worse, clear) the
        // consumable notice flags NoticesHud owns.
        SpotterManager::getInstance().onPersonalBest(
            data.getSessionElapsedTime(), lapTime);
#if GAME_HAS_RECORDS_PROVIDER
        // Notify RecordsHud to refresh player's position in the leaderboard
        HudManager::getInstance().getRecordsHud().setDataDirty();
#endif
    }
    return v;
}

// A best lap (bestFlag 1 = personal, 2 = overall): the notices, the best-lap
// entries and the event log rows. Returns the player's stats verdicts.
PbVerdicts handleBestLap(PluginData& data, const SessionData& sessionData,
                         const Unified::RaceLapData* psRaceLap, int completedLapNumZeroIndexed,
                         const LapSectors& s, const LapLogEntry& completedLap, bool isLapValid) {
    const int raceNum = psRaceLap->raceNum;
    const int lapTime = psRaceLap->lapTime;
    // Notify session/overall PB for the displayed rider (player or spectated)
    // Check BEFORE setBestLapEntry overwrites the previous best - we only want to
    // notify when the rider improves on an existing best, not on their first clean lap
    // Determine which PB notices to fire. Higher-tier notices suppress lower-tier
    // ones since they're redundant (all-time PB implies session PB, fastest lap
    // implies session PB). Only the most significant notice is shown.
    int displayRaceNum = data.getDisplayRaceNum();
    int playerRaceNum = data.getPlayerRaceNum();
    bool hadPreviousBest = (data.getBestLapEntry(raceNum) != nullptr);
    bool isDisplayRider = (raceNum == displayRaceNum && isLapValid && hadPreviousBest);
    bool isFastestLap = (psRaceLap->bestFlag == 2 && sessionData.isOnline());

    // Checked before firing session/fastest notifications so they can be suppressed.
    PbVerdicts v;
    if (raceNum == playerRaceNum && isLapValid) {
        v = updateAllTimePB(data, sessionData, raceNum, completedLapNumZeroIndexed, lapTime, s);
    }
    const bool isAllTimePB = v.isAllTimePB;

    // Fire the highest applicable notice for the display rider, suppressing redundant ones:
    // - All-time PB supersedes fastest lap and session PB
    // - Fastest lap supersedes session PB
    if (isDisplayRider) {
        if (isAllTimePB) {
            // All-time PB is the highest tier — skip fastest lap and session PB
        } else if (isFastestLap) {
            // The fastest lap until now (still the previous one: set below).
            const LapLogEntry* previousFastest = data.getOverallBestLap();
            data.notifyFastestLap(lapTime, previousFastest ? previousFastest->lapTime : -1);
        } else {
            // hadPreviousBest: the rider's session best until this lap.
            data.notifySessionPB(lapTime, data.getBestLapEntry(raceNum)->lapTime);
            // Third tier of the same ladder, and not one to skip: in
            // practice this is the most common good-news moment there is.
            SpotterManager::getInstance().onSessionBest(
                data.getSessionElapsedTime(), lapTime);
        }
    }

    data.setBestLapEntry(raceNum, completedLap);

    // If this is the overall best lap (bestFlag == 2), store it with splits
    // for gap comparison at splits (not just lap completion)
    if (psRaceLap->bestFlag == 2) {
        data.setOverallBestLap(completedLap);
    }

    // Event log: your own personal bests (local player only - other riders'
    // PBs would flood a full grid). One line per lap, naming the higher of
    // the two: an all-time PB is also a session PB. Session PB needs a
    // previous best, like its notice - the first clean lap is not news.
    // Independent of the fastest-lap line below; each has its own toggle.
    if (raceNum == playerRaceNum && isLapValid && (isAllTimePB || hadPreviousBest)) {
        char lapTimeStr[16];
        PluginUtils::formatLapTime(lapTime, lapTimeStr, sizeof(lapTimeStr));
        data.addEventLogEntry(isAllTimePB ? EventLogType::AllTimePB : EventLogType::SessionPB,
                              isAllTimePB ? N_("All-time PB") : N_("Session PB"), lapTimeStr,
                              -1, raceNum, EventNumbers::lapTime(lapTime));
    }

    // Event log: overall fastest lap, any rider
    if (isLapValid && psRaceLap->bestFlag == 2) {
        const RaceEntryData* entry = data.getRaceEntry(raceNum);
        const char* riderLabel = entry ? entry->formattedRaceNum : "???";
        char lapTimeStr[16];
        PluginUtils::formatLapTime(lapTime, lapTimeStr, sizeof(lapTimeStr));
        EventText eventMsg;
        eventMsg.format(N_("%s fastest lap"), riderLabel);
        data.addEventLogEntry(EventLogType::FastestLap, eventMsg, lapTimeStr, -1, raceNum,
                              EventNumbers::lapTime(lapTime));
    }
    return v;
}

}  // namespace

void Handlers::handleRaceLap(Unified::RaceLapData* psRaceLap) {
    HANDLER_NULL_CHECK(psRaceLap);

    // =========================================================================
    // API Lap Numbering Convention:
    // lapNum is 1-indexed and represents the lap just completed.
    // For a 3-lap race, RaceLap fires 3 times with lapNum = 1, 2, 3.
    //
    // Usage in this handler:
    // - Finish detection (isFinished): use lapNum directly (1-indexed count)
    // - Lap log storage (completedLapNumZeroIndexed): subtract 1 for 0-indexed
    //   internal storage
    // - New lap setup (setCurrentLapNumber): lapNum is the new lap starting
    // =========================================================================

    // RaceLap events fire for ALL riders (includes spectated players)
    // Process lap data for all riders to support spectate mode
    PluginData& data = PluginData::getInstance();
    const SessionData& sessionData = data.getSessionData();

    // Filter out historical lap events from previous sessions
    // When joining mid-race, the game sends RaceLap events from earlier sessions
    // which would pollute our lap log with stale data.
    // KRP multi-heat formats reuse the same `session` id across heats and only differ
    // by `sessionSeries` (0 on other games), so compare both — otherwise a mid-heat
    // join replays the previous heat's laps into the current heat's log.
    int currentSession = sessionData.session;
    int currentSeries = sessionData.sessionSeries;
    if (psRaceLap->session != currentSession || psRaceLap->sessionSeries != currentSeries) {
        DEBUG_INFO_F("RaceLap: Ignoring event from session %d/series %d (current is %d/%d)",
                     psRaceLap->session, psRaceLap->sessionSeries, currentSession, currentSeries);
        return;
    }

    // Snapshot this rider's position as the rolling start/finish reference for the standings
    // positions-gained column (also advances the split reference, since S/F is a split
    // boundary). Races only; self-heals on mid-race joins. See PluginData::recordSfReference.
    if (data.isRaceSession()) {
        data.recordSfReference(psRaceLap->raceNum);
        data.holdSplitGaps(psRaceLap->raceNum);   // the line is a timing point (see the split handler)
    }

    // Pure-timed non-race session (no lap target): a rider finishes their current lap
    // the next time they cross S/F after the timer expires. Timed+laps sessions run
    // extra laps after the clock, so their finish is detected via the lap-based
    // finishLap path (isRiderFinished) instead — marking finished here would fly the
    // checkered flag a lap or two early (sessionFinished feeds StandingsHud, the
    // dash's rider rows and the spotter; the rest already use isRiderFinished).
    if (sessionData.sessionTimeExpired && sessionData.sessionNumLaps <= 0) {
        data.setRiderSessionFinished(psRaceLap->raceNum);
    }

    if (sessionData.sessionNumLaps > 0) {
        logRaceDistanceLap(data, sessionData, psRaceLap);
    }

    int raceNum = psRaceLap->raceNum;

    // Lap log only uses RaceLap event data (splits) - no RaceSplit integration
    // This keeps it simple and consistent with historical lap data when joining mid-race
    int lapTime = psRaceLap->lapTime;
    int splitCount = psRaceLap->splitCount;  // Use dynamic split count (2 for MX Bikes, 3 for GP Bikes)

    // Extract splits based on actual count
    int split1 = splitCount >= 1 ? psRaceLap->splits[0] : 0;
    int split2 = splitCount >= 2 ? psRaceLap->splits[1] : 0;
    int split3 = splitCount >= 3 ? psRaceLap->splits[2] : 0;

    // Lap validity: a lap is valid if lap time is positive and not flagged invalid by the game.
    // Broken sector data (e.g., tracks with misplaced split markers) should NOT invalidate the lap.
    // API behavior differs by session type:
    //   - Non-race (practice/warmup): invalid laps have lapTime=0, invalid is always false
    //   - Race: invalid laps have invalid=true but timing data is preserved
    bool isLapValid = (lapTime > 0) && !psRaceLap->invalid;
    // Consumed for EVERY lap so a mark never outlives the lap it was made in; it
    // means something only when the lap did not count (PluginData::markLapViaPits).
    const bool pitLap = data.consumeLapViaPits(raceNum) && !isLapValid;

    // Convert accumulated split times to sector times per-sector (sectorsFromSplits).
    const LapSectors sectors = sectorsFromSplits(lapTime, splitCount, split1, split2, split3);
    const int sector1 = sectors.sector1;
    const int sector2 = sectors.sector2;
    const int sector3 = sectors.sector3;
    const int sector4 = sectors.sector4;

    // Convert to 0-indexed for internal storage (see lap numbering convention above)
    int completedLapNumZeroIndexed = psRaceLap->lapNum - 1;

    // Update ideal lap data for ALL completed laps (so TimingHud can detect them)
    // Best sectors only updated for valid laps; invalid laps still trigger detection
    data.updateIdealLap(raceNum, completedLapNumZeroIndexed, lapTime, sector1, sector2, sector3, sector4, isLapValid);

    // Add completed lap to log (both valid and invalid laps)
    // Invalid laps in non-race: no lap time (the crossed sectors are kept below)
    // Invalid laps in race: show muted times (timing data preserved)
    LapLogEntry completedLap(
        completedLapNumZeroIndexed,
        sector1,
        sector2,
        sector3,
        sector4,
        lapTime,
        isLapValid,
        true                        // isComplete
    );
    completedLap.viaPits = pitLap;

    // A lap without a time (a cut outside a race, a pit lap) still carries the
    // splits the rider crossed before it ended: an in-game capture shows a pit lap
    // reported as time 0 with split 1 intact. The Lap Log row keeps those sectors
    // (muted, the lap being invalid) instead of blanking a lap the rider partly ran.
    // The final sector needs the lap time, so it stays unknown. Lap log only: the
    // ideal lap and the stats keep the game's verdict that the lap has no times.
    if (lapTime <= 0) {
        if (split1 > 0) completedLap.sector1 = split1;
        if (split1 > 0 && split2 > split1) completedLap.sector2 = split2 - split1;
        if (split1 > 0 && split2 > split1 && split3 > split2) completedLap.sector3 = split3 - split2;
    }

    data.updateLapLog(raceNum, completedLap);

    // Machine-parseable per-lap record for EVERY rider (release too, via
    // DEBUG_INFO_F) so the whole race can be reconstructed from the log file —
    // the Session Charts HUD's offline twin (cf. the director cut log). Stable,
    // greppable format: "[LAP DATA] num=.. lap=.. time=.. valid=.. s=[..]".
    DEBUG_INFO_F("[LAP DATA] num=%d lap=%d time=%d valid=%d s=[%d,%d,%d,%d]",
        raceNum, completedLapNumZeroIndexed + 1, lapTime, isLapValid ? 1 : 0,
        sector1, sector2, sector3, sector4);

    recordLapStats(data, psRaceLap, raceNum, completedLapNumZeroIndexed, lapTime, sectors, isLapValid);

    // The stats file's verdicts on the lap (player only), handed to the lap timer
    // below: they decide which live-gap references the lap becomes.
    PbVerdicts pb;
    if (psRaceLap->bestFlag > 0) {
        pb = handleBestLap(data, sessionData, psRaceLap, completedLapNumZeroIndexed, sectors,
                           completedLap, isLapValid);
    }

    // Spotter: the lap report (lap_completed — your position, your lap time),
    // places made up, and the gap reports either side. WHERE this sits is
    // load-bearing three times over:
    //
    //  - FUNCTION SCOPE, not inside `if (bestFlag > 0)`. Nested there, the
    //    lap report only speaks on a personal-best lap.
    //  - OUTSIDE the `sessionNumLaps > 0` block. That block is about race
    //    distance, so a session with no lap count — every practice and
    //    qualifying session, and a purely timed race — never reaches a call
    //    inside it, whatever the manager would decide.
    //  - AFTER the lap log, ideal lap and best-lap entry are committed, so
    //    {last_lap_time}, {gap_to_last_lap} and the reference-lap variables
    //    describe the lap that just ended rather than the one before it. The
    //    cost is that the PB cues speak first, which reads fine: the news,
    //    then the position.
    //
    // Before setCurrentLapNumber/resetLapTimerForNewLap below, which move the
    // rider on to the lap they are now starting.
    // (never about another plugin's rider: the spotter speaks of the game's world)
    if (!OutsideRiders::isOutside(raceNum)) {
        SpotterManager::getInstance().onRaceLapCompleted(
            raceNum, psRaceLap->lapNum, lapTime, isLapValid, pitLap);
    }

    // Initialize tracking for the next lap (clears splits, sets lap number)
    // After completing lap N, we're now on lap N+1, but the API gives us N
    // So setCurrentLapNumber(N) sets us to be tracking lap N (the one just starting)
    data.setCurrentLapNumber(raceNum, psRaceLap->lapNum);

    // Reset centralized lap timer for new lap (start timing from 0)
    // lapNum is the new lap number we're starting
    data.resetLapTimerForNewLap(raceNum, psRaceLap->lapNum, isLapValid, pb.bikePbStored, pb.isAllTimePB);

    // The server best reference, AFTER the display rider's own lap was committed:
    // that lap's last-lap gaps read against the server best it was ridden against.
    data.onFieldLapCompleted(raceNum, lapTime, isLapValid, psRaceLap->bestFlag == 2);
}

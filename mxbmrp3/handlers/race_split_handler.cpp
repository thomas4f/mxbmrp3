// ============================================================================
// handlers/race_split_handler.cpp
// Processes race split timing data for current lap tracking
// ============================================================================
#include "race_split_handler.h"
#include "../core/outside_riders_reader.h"
#include "opening_line.h"
#include "../core/handler_singleton.h"
#include "../diagnostics/logger.h"
#include "../core/plugin_utils.h"
#include "../core/plugin_data.h"
#include "../core/spotter_manager.h"

void Handlers::handleRaceSplit(Unified::RaceSplitData* psRaceSplit) {
    HANDLER_NULL_CHECK(psRaceSplit);

    // RaceSplit events fire for ALL riders (includes spectated players)
    // Defensive: validate timing data
    if (psRaceSplit->splitTime <= 0) {
        return;  // Invalid timing data, skip processing
    }

    PluginData& data = PluginData::getInstance();

    // Filter out historical split events from previous sessions
    // When joining mid-race, the game sends RaceSplit events from earlier sessions
    // which would create phantom "current lap" data.
    // KRP multi-heat formats reuse the same `session` id across heats and only
    // differ by `sessionSeries` (0 on other games), so compare both — the same
    // two-field filter the lap handler documents; with only `session` a
    // mid-heat KRP join replayed the previous heat's splits into the sector
    // and on-pace cues.
    int currentSession = data.getSessionData().session;
    int currentSeries = data.getSessionData().sessionSeries;
    if (psRaceSplit->session != currentSession ||
        psRaceSplit->sessionSeries != currentSeries) {
        DEBUG_INFO_F("RaceSplit: Ignoring event from session %d/series %d (current is %d/%d)",
                     psRaceSplit->session, psRaceSplit->sessionSeries,
                     currentSession, currentSeries);
        return;
    }

    int raceNum = psRaceSplit->raceNum;
    int lapNum = psRaceSplit->lapNum;
    int splitIndex = psRaceSplit->splitIndex;
    int splitTime = psRaceSplit->splitTime;

    DEBUG_INFO_F("[RACE SPLIT] raceNum=%d, lap=%d, splitIdx=%d, splitTime=%d (%.3fs), session=%d",
        raceNum, lapNum, splitIndex, splitTime, splitTime / 1000.0f, psRaceSplit->session);

    // Validate split index (expected range: 0-2 for split 1, split 2, and GP Bikes' split 3)
    if (splitIndex < 0 || splitIndex > 2) {
        DEBUG_WARN_F("RaceSplit: Invalid split index %d (expected 0-2), raceNum=%d", splitIndex, raceNum);
        return;
    }

    // Update current lap split data (used by IdealLapHud for real-time tracking)
    // splitIndex is 0-indexed (0 = split 1, 1 = split 2, 2 = split 3 on GP Bikes;
    // the finish line arrives as RaceLap, not as a split)
    data.updateCurrentLapSplit(raceNum, lapNum, splitIndex, splitTime);
    // A timing point: the gap between this rider and the display rider is held
    // as it stands (the gap column's value when it is not live)
    if (data.isRaceSession()) data.holdSplitGaps(raceNum);

    // The first split after the gate is the opening line (handlers/opening_line.h).
    // Every split reports here, not only index 0: the splits are numbered from
    // the start/finish line and a grid need not sit behind it, so on MXB Test
    // Track the first line off the gate is split 2 - and with an index-0 test
    // the row could never be earned there by anyone. The claim keeps its own
    // arms, so every later split costs a couple of bool tests inside.
    Handlers::claimOpeningLine(raceNum, splitIndex);

    // Spotter: every rider's split is a timing point for the pace tracker (it
    // may resolve a pending behind-gap report), and the focused rider's is
    // also the sector cue. AFTER updateCurrentLapSplit, so the manager reads
    // this split rather than the previous one; gating lives in the manager.
    if (!OutsideRiders::isOutside(raceNum)) {
        SpotterManager::getInstance().onRaceSplit(raceNum, lapNum, splitIndex,
                                                  splitTime);
    }

    // Update centralized lap timer anchor for real-time elapsed time calculation
    // This allows HUDs to show continuously ticking time from last split
    data.setLapTimerAnchor(raceNum, splitTime, lapNum, splitIndex);

    // Snapshot this rider's position as the rolling split reference for the standings
    // positions-gained column (races only; self-heals on mid-race joins).
    if (data.isRaceSession()) {
        data.recordSplitReference(raceNum);
    }

    // Note: Lap log is NOT updated here - it only updates on RaceLap events
    // This keeps lap log simple and consistent with historical lap data
}

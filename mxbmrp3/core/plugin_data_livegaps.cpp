// ============================================================================
// core/plugin_data_livegaps.cpp
// Live gaps: every rider's trail (core/live_gap_engine.h) fed on each
// RaceTrackPosition batch, the gap between any two riders read from them
// (liveGap), and the gaps to the leader kept on the standings and
// time-coalesced into Standings notifications (see the gapNotifyIntervalMs
// notes in plugin_data.h).
// (Split from plugin_data_standings.cpp.)
// ============================================================================

#include "plugin_data.h"
#include "plugin_utils.h"
#include "ui_config.h"
#include "xinput_reader.h"
#include "rumble_profile_manager.h"
#include "hud_manager.h"  // Direct include for notification
#if GAME_HAS_DISCORD
#include "discord_manager.h"  // Direct include for Discord presence updates
#endif
#if GAME_HAS_STEAM_FRIENDS
#include "steam_friends_manager.h"  // Steam friends rich-presence integration
#endif
#if GAME_HAS_HTTP_SERVER
#include "http_server.h"  // Direct include for web overlay updates
#endif
#include "../diagnostics/logger.h"
#include "../diagnostics/timer.h"
#include <algorithm>
#include <cmath>
#include <cstring>


void PluginData::updateRealTimeGaps() {
    if (m_classificationOrder.empty()) {
        return;
    }

    // Every rider in this batch leaves a point on their trail. m_trackPositions
    // RETAINS the last-seen entry of a rider the batch missed (a batch often
    // misses one to four), so only the riders in it are sampled: the others go
    // stale by the clock (LiveGap::FRESH_MS), not by one missed batch.
    const int sessionUp = m_sessionData.sessionLength > 0 ? -m_currentSessionTime : m_currentSessionTime;
    const long long wallMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const int now = m_liveGapClock.read(sessionUp, wallMs);
    m_liveGapClock.lapMs = getOverallBestLapTime();
    for (int raceNum : m_classificationOrder) {
        if (m_activeTrackPosRiders.count(raceNum) == 0) continue;
        auto posIt = m_trackPositions.find(raceNum);
        if (posIt == m_trackPositions.end()) continue;
        LiveGap::sample(m_liveGapTracks[raceNum], posIt->second.trackPos, now);
    }

    // The gap to the leader, kept on the standing for the overlay and as the
    // cue that the gaps moved. A rider with no live gap right now keeps the
    // last one (the readers ask liveGap() for validity, not this number); the
    // leader and a lapped rider read 0.
    const int leaderRaceNum = m_classificationOrder[0];
    bool anyUpdated = false;
    for (int raceNum : m_classificationOrder) {
        auto standingIt = m_standings.find(raceNum);
        if (standingIt == m_standings.end()) continue;
        StandingsData& standing = standingIt->second;
        int gap = 0;
        if (raceNum != leaderRaceNum && standing.gapLaps == 0) {
            if (!liveGap(leaderRaceNum, raceNum, &gap)) continue;
            // Ahead of the leader as the classification counts it (a pass the
            // game has not made official): no gap TO the leader to show
            if (gap < 0) gap = 0;
        }
        standing.realTimeGap = gap;
        if (std::abs(gap - standing.liveGapNotified) >= GAP_UPDATE_THRESHOLD_MS) {
            standing.liveGapNotified = gap;
            anyUpdated = true;
        }
    }

    // Only notify if something actually changed - and coalesce to at most one
    // Standings notification per m_gapNotifyIntervalMs (see the member
    // comment). A skipped notify is carried in m_gapNotifyPending and flushed
    // by a later call, so the final change is never lost while callbacks keep
    // arriving; once they stop, the session transition events notify Standings
    // consumers anyway.
    if (anyUpdated) {
        m_gapNotifyPending = true;
    }
    if (m_gapNotifyPending) {
        auto wall = std::chrono::steady_clock::now();
        if (wall - m_lastGapNotify >= std::chrono::milliseconds(m_gapNotifyIntervalMs)) {
            m_lastGapNotify = wall;
            m_gapNotifyPending = false;
            notifyHudManager(DataChangeType::Standings);
        }
    }
}

// How far `raceNum` is behind `refNum` right now, the way the classification
// will count it: the time between them on the track, plus the difference of
// their time penalties (the game folds a penalty into the official gap and the
// order as soon as it is given, so a live gap without it disagrees with both).
// Negative when ahead.
//
// Only in a race in progress, and only between two riders racing on the
// leader's lap who have not finished: across laps the official fields say it
// (gapLaps), and a finished rider's gap is final. Once the race is over
// nothing is live. False when there is no live gap to give.
bool PluginData::liveGap(int refNum, int raceNum, int* gapMs) const {
    if (refNum == raceNum || !isRaceSession() ||
        (m_sessionData.sessionState & PluginConstants::SessionState::IN_PROGRESS) == 0 ||
        (m_sessionData.sessionState & PluginConstants::SessionState::RACE_OVER) != 0) {
        return false;
    }
    const auto refStanding = m_standings.find(refNum);
    const auto standing = m_standings.find(raceNum);
    const auto refTrack = m_liveGapTracks.find(refNum);
    const auto track = m_liveGapTracks.find(raceNum);
    if (refStanding == m_standings.end() || standing == m_standings.end() ||
        refTrack == m_liveGapTracks.end() || track == m_liveGapTracks.end()) {
        return false;
    }
    const StandingsData& a = refStanding->second;
    const StandingsData& b = standing->second;
    const auto racing = [this](const StandingsData& s) {
        return s.state == PluginConstants::RiderState::NORMAL && s.gapLaps == 0 &&
            !m_sessionData.isRiderFinished(s.numLaps, s.numLapsAtLeaderFinish);
    };
    if (!racing(a) || !racing(b)) return false;

    // The official gaps say which way round the two are (they are within a lap
    // of each other, so the track alone cannot); penalties out, as the trails
    // know nothing of them
    const int penalty = b.penalty - a.penalty;
    const int hint = (b.gap - a.gap) - penalty;
    int onTrack = 0;
    if (!LiveGap::gapBehind(refTrack->second, track->second, m_liveGapClock.now, hint,
                            m_liveGapClock.lapMs, &onTrack)) {
        return false;
    }
    *gapMs = onTrack + penalty;
    return true;
}

// A rider crossed a timing point (a split or the line): hold the gap between
// them and the display rider as it stands now.
//
// WHY. Without live gaps the column under the Player reference was the
// difference of two official gaps to the leader, each refreshed at its OWN
// rider's crossing: a figure taken at two moments, so it jumped at every
// crossing of either rider and between them was wrong by however much the
// leader's gap to each had moved (11.5 s at worst, and the wrong sign for 45 s,
// on the recorded races). The game's own gap is taken where the rider BEHIND
// crosses a point the rider ahead has passed; so is this one, read off the
// trails at that moment: a pair's gap moves when whichever of the two is behind
// crosses, once, to the true gap.
//
// A pair with no live gap at that moment (a lap apart, not sampled, finished)
// drops its held one, and the column falls back to the official gaps.
void PluginData::holdSplitGaps(int raceNum) {
    const int from = getDisplayRaceNum();
    if (from <= 0) return;
    if (m_splitGaps.from != from) {   // measured from someone else: start over
        m_splitGaps.clear();
        m_splitGaps.from = from;
    }
    const auto hold = [this, from](int other, bool wantBehind) {
        int gap = 0;
        if (!liveGap(from, other, &gap)) {
            m_splitGaps.erase(other);
        } else if ((gap >= 0) == wantBehind) {
            m_splitGaps.gaps[other] = gap;
            m_splitGaps.at[other] = m_liveGapClock.now;   // the gap column holds it from here (RunningOrder::gapRow)
        }
    };
    if (raceNum != from) {
        hold(raceNum, /*wantBehind=*/true);     // they crossed: theirs to move if they are behind
    } else {
        for (int other : m_classificationOrder) {
            if (other != from) hold(other, /*wantBehind=*/false);   // the riders ahead of the display rider
        }
    }
}

bool PluginData::splitGap(int refNum, int raceNum, int* gapMs, int* heldAt) const {
    if (refNum != m_splitGaps.from) return false;
    const auto it = m_splitGaps.gaps.find(raceNum);
    if (it == m_splitGaps.gaps.end()) return false;
    *gapMs = it->second;
    if (heldAt) {
        const auto at = m_splitGaps.at.find(raceNum);
        *heldAt = at != m_splitGaps.at.end() ? at->second : INT_MIN;
    }
    return true;
}

void PluginData::clearLiveGapTimingPoints() {
    // Clear all trails when a new session starts
    m_liveGapTracks.clear();
    m_splitGaps.clear();
    m_liveGapClock = LiveGapClock{ m_liveGapClock.wall };

    // Reset session time
    m_currentSessionTime = 0;

    // Clear track positions
    m_trackPositions.clear();
    m_activeTrackPosRiders.clear();
    m_blueFlagsDirty = true;

    // Clear cached official gaps for new session
    m_lastValidOfficialGap.clear();

    // Clear realTimeGap values from standings (prevent old session data from persisting)
    for (auto& pair : m_standings) {
        pair.second.realTimeGap = 0;
        pair.second.liveGapNotified = 0;
    }

    DEBUG_INFO("Live gap timing points cleared for new session");
}

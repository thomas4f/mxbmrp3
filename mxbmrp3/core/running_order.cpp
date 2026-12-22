// ============================================================================
// core/running_order.cpp
// See running_order.h. Moved out of StandingsHud so the Position widget, the
// Dash and the decks read the order from PluginData rather than from a HUD.
// ============================================================================
#include "running_order.h"

#include <algorithm>
#include <climits>

#include "plugin_data.h"
#include "plugin_utils.h"
#include "ui_config.h"

using namespace PluginConstants;

bool RunningOrder::watched() const {
    return UiConfig::getInstance().getLiveUpdates() || m_active;
}

int RunningOrder::positionOf(int raceNum) {
    poll();
    return placeOf(raceNum);
}

int RunningOrder::placeOf(int raceNum) const {
    if (!m_active) return PluginData::getInstance().getDisplayPositionForRaceNum(raceNum);
    const auto it = m_places.find(raceNum);
    return it != m_places.end() ? it->second : -1;
}

// Races in progress only; anywhere else the tracker forgets its passes, so one
// race's pairs never carry into the next.
const std::vector<int>& RunningOrder::get() {
    const PluginData& pluginData = PluginData::getInstance();
    const std::vector<int>& official = pluginData.getDisplayClassificationOrder();
    const SessionData& sessionData = pluginData.getSessionData();
    const bool live = UiConfig::getInstance().getLiveUpdates() && pluginData.isRaceSession() &&
        (sessionData.sessionState & SessionState::IN_PROGRESS) != 0;
    if (!live) {
        if (m_active) {   // hand the official order back, once
            m_active = false;
            m_tracker.reset();
            ++m_revision;
        }
        return official;
    }

    const auto now = std::chrono::steady_clock::now();
    const auto since = now - m_time;
    if (m_active && since < std::chrono::milliseconds(POLL_MS) && official == m_input) {
        return m_rows;
    }
    if (since >= std::chrono::milliseconds(IDLE_MS)) m_tracker.reset();
    m_time = now;
    m_input.assign(official.begin(), official.end());

    m_riders.clear();
    m_riders.reserve(official.size());
    for (int raceNum : official) {
        StandingsLiveOrder::Rider rider;
        rider.raceNum = raceNum;
        const StandingsData* standing = pluginData.getStanding(raceNum);
        const RiderTrackState* track = pluginData.getRiderTrackState(raceNum);
        if (standing && track) {
            // The live gap to the official leader, penalties in. None right now,
            // or going the wrong way (a crash, a reset), is no evidence either
            // way: the rider keeps any pass already shown rather than jumping
            // back to their official row and out again.
            rider.fresh = (raceNum == official[0] || pluginData.liveGap(official[0], raceNum, &rider.gapMs)) &&
                !track->wrongWay;
            rider.racing = standing->state == RiderState::NORMAL && standing->pit == 0 &&
                standing->gapLaps == 0 &&
                !sessionData.isRiderFinished(standing->numLaps, standing->numLapsAtLeaderFinish);
        }
        m_riders.push_back(rider);
    }

    const int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();
    m_next.reserve(official.size());
    m_tracker.update(m_riders, nowMs, m_next);
    const bool moved = !m_active || m_next != m_rows;
    m_rows.swap(m_next);
    m_active = true;
    if (moved) {
        ++m_revision;
        m_places.clear();
        m_places.reserve(m_rows.size());
        for (size_t i = 0; i < m_rows.size(); ++i) m_places[m_rows[i]] = static_cast<int>(i) + 1;
    }
    return m_rows;
}

StandingsGap::Table RunningOrder::gapTable(const std::vector<int>& order, int displayRaceNum,
                                           StandingsGap::Reference reference, StandingsGap::Scope scope) {
    const PluginData& pluginData = PluginData::getInstance();
    const SessionData& sessionData = pluginData.getSessionData();
    const bool isRace = pluginData.isRaceSession();

    // Gather the table-wide gap inputs once. Everything the gap decision needs
    // from PluginData is read HERE; StandingsGap::planGap() sees only these
    // numbers (see standings_gap_plan.h).
    const StandingsData* playerStanding = pluginData.getStanding(displayRaceNum);
    // The leader (P1) has gap == 0 legitimately — their zero is valid data, not missing.
    const bool playerIsLeader = (!order.empty() && order[0] == displayRaceNum);

    StandingsGap::Table gapTable;
    gapTable.reference = reference;
    gapTable.scope = scope;
    gapTable.isRace = isRace;
    // Live gaps in race sessions when enabled
    gapTable.liveGapsEnabled = isRace && UiConfig::getInstance().getLiveUpdates();
    gapTable.playerIsLeader = playerIsLeader;
    gapTable.playerOfficialGap = (playerStanding && playerStanding->gap > 0) ? playerStanding->gap : 0;
    gapTable.playerGapLaps = playerStanding ? playerStanding->gapLaps : 0;
    gapTable.playerFinishTime = playerStanding ? playerStanding->finishTime : 0;
    gapTable.leaderFinishTime = sessionData.leaderFinishTime;
    // Player needs valid gap data for relative comparisons to be meaningful.
    gapTable.playerHasGapData = playerStanding &&
        (playerStanding->bestLap > 0 || playerStanding->gap > 0 ||
         playerStanding->gapLaps > 0 || playerIsLeader);
    // Who the rows' live gaps are measured from (gapRow): the player, or the
    // rider in first place of the order shown, which with Live updates on
    // "Gaps + order" is whoever leads on track.
    if (reference == StandingsGap::Reference::PLAYER) {
        gapTable.referenceRaceNum = displayRaceNum;
    } else {
        const std::vector<int>& shown = PluginData::getInstance().getRunningOrder().get();
        gapTable.referenceRaceNum = shown.empty() ? -1 : shown[0];
    }
    gapTable.officialLeaderRaceNum = order.empty() ? -1 : order[0];
    // An exact gap that has just come in is held for General's Freeze (gapRow)
    if (gapTable.liveGapsEnabled) {
        gapTable.freezeMs = UiConfig::getInstance().getDefaultFreezeMs();
        gapTable.now = pluginData.liveGapNow();
    }

    return gapTable;
}

StandingsGap::Row RunningOrder::gapRow(const StandingsGap::Table& table, int raceNum, int index, bool isPlayer,
                                       bool isLeader) {
    StandingsGap::Row row;
    row.index = index;
    row.isLeaderRow = isLeader;
    row.isPlayerRow = isPlayer;
    row.isOfficialLeader = (raceNum == table.officialLeaderRaceNum);
    const PluginData& pd = PluginData::getInstance();
    const StandingsData* s = pd.getStanding(raceNum);
    if (!s) return row;
    row.stateNormal = (s->state == RiderState::NORMAL);
    row.hasStateAbbr = (PluginUtils::getRiderStateAbbreviation(s->state)[0] != '\0');
    row.officialGap = s->gap;
    row.gapLaps = s->gapLaps;
    row.bestLap = s->bestLap;
    row.isFinished = pd.getSessionData().isRiderFinished(s->numLaps, s->numLapsAtLeaderFinish);
    // Rider to rider, from the table's reference: PluginData says whether
    // there is one at all (both fresh, racing, on the leader's lap)
    row.liveValid = table.liveGapsEnabled && pd.liveGap(table.referenceRaceNum, raceNum, &row.liveGap);
    // And as it stood at the pair's last timing point, measured from the player
    int heldAt = INT_MIN;
    row.heldValid = table.reference == StandingsGap::Reference::PLAYER &&
        pd.splitGap(table.referenceRaceNum, raceNum, &row.heldGap, &heldAt);
    // Frozen while that exact gap is fresh: the held one from the player, the
    // game's own from the leader (only while the reference IS the official
    // leader: the game's gap is to them). Only a row that would be live.
    if (row.liveValid && table.freezeMs > 0) {
        // A stamp ahead of the clock is a session's before it restarted
        const auto fresh = [&table](int at) { return at != INT_MIN && at <= table.now && table.now - at < table.freezeMs; };
        if (table.reference == StandingsGap::Reference::PLAYER) {
            row.frozen = row.heldValid && fresh(heldAt);
        } else {
            heldAt = s->gapAt;
            row.frozen = table.referenceRaceNum == table.officialLeaderRaceNum && s->gap > 0 && s->gapLaps == 0 &&
                fresh(heldAt);
        }
        if (row.frozen) row.thawAt = heldAt + table.freezeMs;
    }
    return row;
}

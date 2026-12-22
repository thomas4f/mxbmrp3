// ============================================================================
// hud/stats_hud.cpp
// On-screen stats widget — shows session stats for current bike/track combo
// ============================================================================
#include "stats_hud.h"
#include "../core/i18n.h"
#include "default_slots.h"
#include "speed_widget.h"
#include "../core/plugin_data.h"
#include "../core/hud_manager.h"
#include "../core/stats_manager.h"
#include "../core/plugin_utils.h"
#include "../core/plugin_constants.h"
#include "../diagnostics/logger.h"

#include <cstdio>
#include <cmath>
#include <initializer_list>

using namespace PluginConstants;

StatsHud::StatsHud() {
    m_strings.reserve(45);  // title + header row + up to 10 rows * 4 strings

    setDraggable(true);
    // Body card: this HUD draws a content BLOCK under its title, which is what the
    // themed card frames. Opt-in; see BaseHud::m_bContentCard.
    m_bContentCard = true;
    setTextureBaseName("stats_hud");
    resetToDefaults();
    rebuildRenderData();
}

bool StatsHud::handlesDataType(DataChangeType dataType) const {
    // No InputTelemetry — StatsHud displays accumulated stats, not raw telemetry.
    // Live distance/time refreshes are handled via checkFrequentUpdates() at ~1Hz.
    // SpectateTarget triggers a rebuild when the display rider changes so the
    // spectate-mode N/A overrides are applied immediately.
    return dataType == DataChangeType::LapLog ||
           dataType == DataChangeType::SessionData ||
           dataType == DataChangeType::SpectateTarget;
}

void StatsHud::update() {
    // "On Finish" auto-show: appear when the player finishes the race,
    // stay visible through pits, hide when re-entering the track
    if (m_visibilityMode == VisibilityMode::SESSION_END) {
        const auto& pd = PluginData::getInstance();
        // Use player's race number, not display rider (avoids triggering in spectate mode)
        int playerRaceNum = pd.getPlayerRaceNum();
        const StandingsData* playerStanding = (playerRaceNum >= 0) ? pd.getStanding(playerRaceNum) : nullptr;
        bool finished = playerStanding && pd.getSessionData().isRiderFinished(playerStanding->numLaps, playerStanding->numLapsAtLeaderFinish);
        bool running = pd.isPlayerRunning();
        if (finished && !m_finishAutoShown) {
            m_finishAutoShown = true;
            m_wasInPits = false;
            setVisible(true);
        } else if (m_finishAutoShown) {
            if (!running) {
                m_wasInPits = true;  // Entered pits after finishing
            } else if (m_wasInPits || !finished) {
                // Back on track after pits, or new session — hide
                m_finishAutoShown = false;
                m_wasInPits = false;
                setVisible(false);
            }
        }
    }

    if (isVisibleAnySurface()) {
        checkFrequentUpdates();
        processDirtyFlags();
    } else {
        clearDataDirty();
        clearLayoutDirty();
    }
}

bool StatsHud::needsFrequentUpdates() const {
    // Only need periodic ticks in ALWAYS mode for live distance/time updates
    return m_visibilityMode == VisibilityMode::ALWAYS;
}

int StatsHud::getTickIntervalMs() const {
    return STATS_TICK_INTERVAL_MS;  // ~1Hz — stats data changes slowly
}

const char* StatsHud::getVisibilityModeName(VisibilityMode mode) {
    switch (mode) {
        case VisibilityMode::ALWAYS:      return TR("Always");
        case VisibilityMode::SESSION_END: return TR("On finish");
        default:                          return TR("Unknown");
    }
}

int StatsHud::getColumnCount() const {
    return (m_showLap ? 1 : 0) + (m_showSession ? 1 : 0) + (m_showAllTime ? 1 : 0);
}

int StatsHud::getRowCount() const {
    return DATA_ROWS + 1;  // a dedicated column-header row (below the title) + the data rows
}

bool StatsHud::computeLayout(Layout& out) const {
    out.cols = getColumnCount();
    if (out.cols == 0) return false;

    out.dim = getScaledDimensions();

    int rowCount = getRowCount();
    int colGaps = (out.cols > 1) ? (out.cols - 1) * COLUMN_GAP_CHARS : 0;
    int widthChars = LABEL_WIDTH_CHARS + out.cols * COLUMN_WIDTH_CHARS + colGaps;
    // BOX-MODEL: the plan owns the box; the caption band is its, not a content
    // term. This file must not spell the panel terms itself — the plan is the one
    // owner.
    PanelWant want;
    want.contentW = PluginUtils::calculateMonospaceTextWidth(widthChars, out.dim.fontSize);
    want.sectionH = { out.dim.lineHeightNormal * rowCount };
    want.captionW = planTitleWidth(out.dim, TR("Stats"), TitleTier::Large);
    want.tier = TitleTier::Large;
    out.plan = planPanel(out.dim, want);
    out.backgroundWidth = out.plan.width();
    out.backgroundHeight = out.plan.height();
    out.titleHeight = 0.0f;   // the band is the plan's; kept for struct stability
    out.contentStartX = out.plan.contentX();
    out.contentStartY = out.plan.contentY();

    float rightX = out.plan.contentRight();
    float colStride = PluginUtils::calculateMonospaceTextWidth(COLUMN_WIDTH_CHARS + COLUMN_GAP_CHARS, out.dim.fontSize);
    for (int i = 0; i < out.cols; i++) {
        out.col[out.cols - 1 - i] = rightX - i * colStride;
    }
    return true;
}

void StatsHud::rebuildLayout() {
    Layout lay;
    if (!computeLayout(lay)) {
        setBounds(0, 0, 0, 0);
        return;
    }

    setBounds(0, 0, lay.backgroundWidth, lay.backgroundHeight);
    updateBackgroundQuadPosition(0, 0, lay.backgroundWidth, lay.backgroundHeight);

    float currentY = lay.contentStartY;
    size_t stringIndex = 0;

    // Title — the plan's caption row, above the content.
    positionString(stringIndex, lay.plan.X(lay.plan.g.captionX), planTitleY(lay.plan));
    stringIndex++;

    // Column headers — their own row below the title (like StandingsHud)
    float labelOffset = labelRowYOffset(lay.dim);  // Headers/row labels render at Small size, centered
    for (int i = 0; i < lay.cols; i++) {
        positionString(stringIndex++, lay.col[i], currentY + labelOffset);
    }
    currentY += lay.dim.lineHeightNormal;

    // Data rows: label + value per column
    for (int row = 0; row < DATA_ROWS; row++) {
        positionString(stringIndex++, lay.contentStartX, currentY + labelOffset);
        for (int i = 0; i < lay.cols; i++) {
            positionString(stringIndex++, lay.col[i], currentY);
        }
        currentY += lay.dim.lineHeightNormal;
    }
}

namespace {

// One cell of the table: its text and its colour.
struct StatsCell {
    char text[32];
    unsigned long color;
};

// One column's ten rows, top to bottom as drawn.
struct StatsColumn {
    StatsCell best, laps, time, dist, crash, shift, penCnt, penTime, speed, avg;
};

struct StatsColors {
    unsigned long value;
    unsigned long muted;
};

struct StatsUnits {
    bool useKmh;
    float speedFactor;
    const char* speedLabel;
};

void setText(StatsCell& c, const char* text) {
    snprintf(c.text, sizeof(c.text), "%s", text);
}

void setMuted(StatsCell& c, const char* text, const StatsColors& col) {
    setText(c, text);
    c.color = col.muted;
}

void setAllMuted(StatsColumn& c, const char* text, const StatsColors& col) {
    for (StatsCell* cell : {&c.best, &c.laps, &c.time, &c.dist, &c.crash, &c.shift,
                            &c.penCnt, &c.penTime, &c.speed, &c.avg}) {
        setMuted(*cell, text, col);
    }
}

// Format avg speed from distance (meters) and time (ms)
void formatAvgSpeed(StatsCell& c, double distM, int64_t timeMs, const StatsUnits& u,
                    const StatsColors& col) {
    if (distM > 0.0 && timeMs > 0) {
        double avgMs = distM / (timeMs / 1000.0);  // m/s
        snprintf(c.text, sizeof(c.text), "%.0f %s", avgMs * u.speedFactor, u.speedLabel);
        return;
    }
    setMuted(c, Placeholders::GENERIC, col);
}

void formatTopSpeed(StatsCell& c, float topMs, const StatsUnits& u, const StatsColors& col) {
    if (topMs > 0.0f) {
        snprintf(c.text, sizeof(c.text), "%.0f %s", topMs * u.speedFactor, u.speedLabel);
    } else {
        setMuted(c, Placeholders::GENERIC, col);
    }
}

void formatPenaltyCount(StatsCell& c, int count, const StatsColors& col) {
    snprintf(c.text, sizeof(c.text), "%d", count);
    if (count == 0) c.color = col.muted;
}

// Last completed lap. Best lap and laps have no per-lap value. Ride time,
// distance, crashes and shifts are muted until a lap is complete.
void fillLastColumn(StatsColumn& c, const StatsManager& stats, const StatsUnits& u,
                    const StatsColors& col) {
    setMuted(c.best, Placeholders::GENERIC, col);
    setMuted(c.laps, Placeholders::GENERIC, col);
    if (!stats.hasLastLapData()) {
        // No completed lap yet — all placeholders
        setAllMuted(c, Placeholders::GENERIC, col);
        return;
    }
    int lastLapMs = stats.getLastLapTimeMs();
    PluginUtils::formatDuration(static_cast<int64_t>(lastLapMs), c.time.text, sizeof(c.time.text));

    double lastDist = stats.getLastLapDistance();
    PluginUtils::formatDistance(lastDist, c.dist.text, sizeof(c.dist.text), !u.useKmh);

    snprintf(c.crash.text, sizeof(c.crash.text), "%d", stats.getLastLapCrashes());
    snprintf(c.shift.text, sizeof(c.shift.text), "%d", stats.getLastLapGearShifts());

    formatPenaltyCount(c.penCnt, stats.getLastLapPenaltyCount(), col);

    int64_t lastPenMs = stats.getLastLapPenaltyTimeMs();
    if (lastPenMs > 0) {
        snprintf(c.penTime.text, sizeof(c.penTime.text), "%ds", static_cast<int>((lastPenMs + 500) / 1000));
    } else {
        setMuted(c.penTime, Placeholders::GENERIC, col);
    }

    formatTopSpeed(c.speed, stats.getLastLapTopSpeedMs(), u, col);
    formatAvgSpeed(c.avg, lastDist, static_cast<int64_t>(lastLapMs), u, col);
}

void fillSessionColumn(StatsColumn& c, const StatsManager& stats, bool shown, const StatsUnits& u,
                       const StatsColors& col) {
    int sessionBestLapMs = shown ? stats.getSessionBestLapMs() : 0;
    if (sessionBestLapMs > 0) {
        PluginUtils::formatLapTime(sessionBestLapMs, c.best.text, sizeof(c.best.text));
    } else {
        setMuted(c.best, Placeholders::GENERIC, col);
    }
    snprintf(c.laps.text, sizeof(c.laps.text), "%d", shown ? stats.getSessionLaps() : 0);
    int64_t sessionDurMs = shown ? stats.getSessionDurationMs() : 0;
    PluginUtils::formatDuration(sessionDurMs, c.time.text, sizeof(c.time.text));
    double sessionDistM = shown ? stats.getSessionTripDistance() : 0.0;
    PluginUtils::formatDistance(sessionDistM, c.dist.text, sizeof(c.dist.text), !u.useKmh);
    snprintf(c.crash.text, sizeof(c.crash.text), "%d", shown ? stats.getSessionCrashes() : 0);
    snprintf(c.shift.text, sizeof(c.shift.text), "%d", shown ? stats.getSessionGearShifts() : 0);

    formatPenaltyCount(c.penCnt, shown ? stats.getSessionPenaltyCount() : 0, col);

    int64_t sessionPenMs = shown ? stats.getSessionPenaltyTimeMs() : 0;
    if (sessionPenMs > 0) {
        snprintf(c.penTime.text, sizeof(c.penTime.text), "%llds", (long long)(sessionPenMs + 500) / 1000);
    } else {
        setMuted(c.penTime, Placeholders::GENERIC, col);
    }

    formatTopSpeed(c.speed, shown ? stats.getSessionTopSpeedMs() : 0.0f, u, col);
    formatAvgSpeed(c.avg, sessionDistM, sessionDurMs, u, col);
}

void fillAllTimeColumn(StatsColumn& c, const StatsManager& stats, const TrackBikeStats* tbStats,
                       bool shown, const StatsUnits& u, const StatsColors& col) {
    if (tbStats && tbStats->bestLapTimeMs > 0) {
        PluginUtils::formatLapTime(tbStats->bestLapTimeMs, c.best.text, sizeof(c.best.text));
    } else {
        setMuted(c.best, Placeholders::GENERIC, col);
    }
    snprintf(c.laps.text, sizeof(c.laps.text), "%d", tbStats ? tbStats->validLaps : 0);
    int64_t allTimeMs = stats.getCurrentTotalTimeOnTrackMs();
    PluginUtils::formatDuration(allTimeMs, c.time.text, sizeof(c.time.text));
    double allTimeDistM = shown ? stats.getCurrentTotalDistanceM() : 0.0;
    PluginUtils::formatDistance(allTimeDistM, c.dist.text, sizeof(c.dist.text), !u.useKmh);
    snprintf(c.crash.text, sizeof(c.crash.text), "%d", tbStats ? tbStats->crashCount : 0);
    snprintf(c.shift.text, sizeof(c.shift.text), "%d", tbStats ? tbStats->gearShiftCount : 0);

    formatPenaltyCount(c.penCnt, tbStats ? tbStats->penaltyCount : 0, col);

    int64_t allTimePenMs = tbStats ? tbStats->penaltyTimeMs : 0;
    if (allTimePenMs > 0) {
        snprintf(c.penTime.text, sizeof(c.penTime.text), "%llds", (long long)(allTimePenMs + 500) / 1000);
    } else {
        setMuted(c.penTime, Placeholders::GENERIC, col);
    }

    formatTopSpeed(c.speed, tbStats ? tbStats->topSpeedMs : 0.0f, u, col);
    // Average speed is never tracked all-time (no per-session distance persistence)
    // even for the player, so it is GENERIC muted regardless of mode.
    setMuted(c.avg, Placeholders::GENERIC, col);
}

// Spectating: the session column from per-rider sources where possible (best
// lap, laps and penalty time from standings, crashes from the per-rider edge-
// detection counter); the rest is N/A muted.
void fillSpectatedSessionColumn(StatsColumn& c, const PluginData& pd, int displayRaceNum,
                                const StatsColors& col) {
    // Not available per-rider: ride time, distance, shifts, penalty count
    // (standings only carries cumulative time), top speed, avg speed.
    setAllMuted(c, Placeholders::NOT_AVAILABLE, col);

    const StandingsData* spec = pd.getStanding(displayRaceNum);
    if (spec && spec->bestLap > 0) {
        PluginUtils::formatLapTime(spec->bestLap, c.best.text, sizeof(c.best.text));
        c.best.color = col.value;
    }
    if (spec) {
        snprintf(c.laps.text, sizeof(c.laps.text), "%d", spec->numLaps);
        c.laps.color = col.value;
    }
    snprintf(c.crash.text, sizeof(c.crash.text), "%d", pd.getRiderSessionCrashCount(displayRaceNum));
    c.crash.color = col.value;
    if (spec && spec->penalty > 0) {
        snprintf(c.penTime.text, sizeof(c.penTime.text), "%ds", static_cast<int>((spec->penalty + 500) / 1000));
        c.penTime.color = col.value;
    }
}

}  // namespace

void StatsHud::rebuildRenderData() {
    clearStrings();
    m_quads.clear();

    Layout lay;
    if (!computeLayout(lay)) {
        setBounds(0, 0, 0, 0);  // Clear hit-test bounds
        return;
    }

    addPlanBackground(lay.plan, 0.0f, 0.0f);
    setBounds(0, 0, lay.backgroundWidth, lay.backgroundHeight);

    float currentY = lay.contentStartY;

    unsigned long labelColor = this->getColor(ColorSlot::TERTIARY);
    const StatsColors col{this->getColor(ColorSlot::SECONDARY), this->getColor(ColorSlot::MUTED)};
    unsigned long primaryColor = this->getColor(ColorSlot::PRIMARY);

    // Spectator detection: when the display rider isn't the local player,
    // StatsManager's player-only data doesn't apply. We still surface what we
    // can from per-rider sources (StandingsData + per-rider crash counter);
    // the rest falls back to "N/A" muted, matching the TelemetryHud convention.
    const PluginData& pd = PluginData::getInstance();
    int playerRaceNum = pd.getPlayerRaceNum();
    int displayRaceNum = pd.getDisplayRaceNum();
    const bool isSpectating = (displayRaceNum >= 0 && displayRaceNum != playerRaceNum);

    // Get stats from StatsManager. All-time stats only apply to the local
    // player, so suppress the source fetch entirely when spectating.
    const StatsManager& stats = StatsManager::getInstance();
    const TrackBikeStats* tbStats = (m_showAllTime && !isSpectating) ? stats.getTrackBikeStats() : nullptr;

    // Speed unit preference, which also picks km or miles for the distances
    // (guard for early construction before HudManager is fully initialized)
    bool useKmh = false;
    const auto& hm = HudManager::getInstance();
    if (hm.isInitialized()) {
        useKmh = hm.getSpeedWidget().getSpeedUnit() == SpeedWidget::SpeedUnit::KMH;
    }
    const StatsUnits units{useKmh, useKmh ? UnitConversion::MS_TO_KMH : UnitConversion::MS_TO_MPH,
                           UnitConversion::speedLabel(useKmh)};

    // Build column header names
    const char* headerNames[3];
    int headerIdx = 0;
    if (m_showLap)     headerNames[headerIdx++] = TR("Last");
    if (m_showSession) headerNames[headerIdx++] = TR("Session");
    if (m_showAllTime) headerNames[headerIdx++] = TR("All-time");

    // Title — the plan's caption row, above currentY.
    addPlanTitle(lay.plan, TR("Stats"), primaryColor);

    // Column headers — their own row below the title (like StandingsHud)
    for (int i = 0; i < lay.cols; i++) {
        addLabel(headerNames[i], lay.col[i], currentY, Justify::RIGHT, labelColor, lay.dim);
    }
    currentY += lay.dim.lineHeightNormal;

    StatsColumn last{}, session{}, allTime{};
    for (StatsColumn* c : {&last, &session, &allTime}) {
        for (StatsCell* cell : {&c->best, &c->laps, &c->time, &c->dist, &c->crash, &c->shift,
                                &c->penCnt, &c->penTime, &c->speed, &c->avg}) {
            cell->color = col.value;
        }
    }
    fillLastColumn(last, stats, units, col);
    fillSessionColumn(session, stats, m_showSession, units, col);
    fillAllTimeColumn(allTime, stats, tbStats, m_showAllTime, units, col);

    // ---- Spectator mode overrides ----
    // When we're displaying a non-player rider, most of the StatsManager-sourced
    // values above are meaningless (they belong to the local player).
    if (isSpectating) {
        // Last-lap column: no lap-level data is tracked for other riders.
        setAllMuted(last, Placeholders::NOT_AVAILABLE, col);
        setMuted(last.best, Placeholders::GENERIC, col);
        setMuted(last.laps, Placeholders::GENERIC, col);
        if (m_showSession) fillSpectatedSessionColumn(session, pd, displayRaceNum, col);
        // All-time column: cross-session stats only exist for the local player.
        if (m_showAllTime) setAllMuted(allTime, Placeholders::NOT_AVAILABLE, col);
    }

    // ---- Emit rows with descriptive labels ----
    // A row: label + one value per enabled column.
    auto row = [&](const char* label, StatsCell StatsColumn::*cell) {
        addLabel(label, lay.contentStartX, currentY, Justify::LEFT, labelColor, lay.dim);
        int ci = 0;
        for (const StatsColumn* c : {m_showLap ? &last : nullptr, m_showSession ? &session : nullptr,
                                     m_showAllTime ? &allTime : nullptr}) {
            if (!c) continue;
            addString((c->*cell).text, lay.col[ci], currentY, Justify::RIGHT,
                this->getFont(FontCategory::DIGITS), (c->*cell).color, lay.dim.fontSize);
            ci++;
        }
        currentY += lay.dim.lineHeightNormal;
    };
    row(TR("Best lap"),  &StatsColumn::best);
    row(TR("Laps"),      &StatsColumn::laps);
    row(TR("Ride time"), &StatsColumn::time);
    row(TR("Distance"),  &StatsColumn::dist);
    row(TR("Crashes"),   &StatsColumn::crash);
    row(TR("Shifts"),    &StatsColumn::shift);
    row(TR("Penalties"), &StatsColumn::penCnt);
    row(TR("Pen. time"), &StatsColumn::penTime);
    row(TR("Top speed"), &StatsColumn::speed);
    row(TR("Avg speed"), &StatsColumn::avg);
}

void StatsHud::resetToDefaults() {
    m_bVisible = false;
    m_bShowTitle = true;
    setTextureVariant(0);
    m_fBackgroundOpacity = SettingsLimits::DEFAULT_OPACITY;
    setScale(1.0f);
    m_visibilityMode = VisibilityMode::ALWAYS;
    m_showLap = true;
    m_showSession = true;
    m_showAllTime = false;
    setPosition(DefaultSlots::rightColumnX(DefaultSlots::NARROW_CELLS), DefaultSlots::rightColumnY());
    setDataDirty();
}

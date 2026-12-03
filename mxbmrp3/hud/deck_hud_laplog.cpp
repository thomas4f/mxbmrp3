// ============================================================================
// hud/deck_hud_laplog.cpp
// The Lap Log deck (deck_hud.h): the last laps, oldest on top, and the lap
// running at the foot, each a row of the layout's row template (deck_layout.h,
// Deck::rows): its number, its sectors and its time. A game timing three
// fills the row-s cells; one timing four (GP Bikes) fills the four smaller
// row-sN-of-4 cells instead, so a layout places both and each draws only on
// the game that fills it.
// A sector or lap that is your best is lit, and a lap that sets nothing
// (struck, or through the pits) muted; the running lap's sectors read good or
// bad against your best ones, as they are crossed, and its time against the
// reference lap at this point (the Lap Log HUD's gap row). Logged times are
// in hundredths, their sectors in tenths: finer, a monospaced face
// overflows the columns.
// ============================================================================
#include "deck_hud.h"
#include "deck_format.h"
#include "lap_log_plan.h"

#include <algorithm>
#include <cstdio>
#include <deque>

#include "../core/i18n.h"
#include "../core/plugin_data.h"
#include "../core/plugin_utils.h"
#include "../core/plugin_constants.h"

using namespace PluginConstants;
using namespace DeckLayout;
using namespace DeckFormat;

namespace {

// A row's cells, in the order of its fields
constexpr int F_LAP = ROW_LAP - ROW_FIELD_FIRST;
constexpr int F_TIME = ROW_TIME - ROW_FIELD_FIRST;
constexpr int F_ME = ROW_ME - ROW_FIELD_FIRST;

// The sector cells this game fills, in lap order
#if GAME_SECTOR_COUNT >= 4
constexpr int CELLS = 4;
constexpr int F_SECTOR[CELLS] = { ROW_S1_OF4 - ROW_FIELD_FIRST, ROW_S2_OF4 - ROW_FIELD_FIRST,
                                    ROW_S3_OF4 - ROW_FIELD_FIRST, ROW_S4_OF4 - ROW_FIELD_FIRST };
#else
constexpr int CELLS = 3;
constexpr int F_SECTOR[CELLS] = { ROW_S1 - ROW_FIELD_FIRST, ROW_S2 - ROW_FIELD_FIRST, ROW_S3 - ROW_FIELD_FIRST };
#endif

void sectorCell(char* text, size_t n, uint8_t& tone, int ms, int best) {
    if (ms <= 0) {
        snprintf(text, n, "%s", Placeholders::GENERIC);
        tone = TONE_EMPTY;
        return;
    }
    formatSector(text, n, ms);
    if (best > 0 && ms <= best) tone = TONE_BEST;
}

}  // namespace

void DeckHud::gatherLapLog(int rows) {
    const PluginData& pd = PluginData::getInstance();
    setText(TITLE, title(Kind::LapLog));

    const std::deque<LapLogEntry>* log = pd.getLapLog();
    const LapLogEntry* bestEntry = pd.getBestLapEntry();
    const IdealLapData* ideal = pd.getIdealLapData();
    const int bestLap = bestEntry && bestEntry->isComplete ? bestEntry->lapTime : -1;
    const int best[4] = { ideal ? ideal->bestSector1 : -1, ideal ? ideal->bestSector2 : -1,
                          ideal ? ideal->bestSector3 : -1, ideal ? ideal->bestSector4 : -1 };
    const bool shortForm = pd.isShortTimeFormat();

    // The lap running, as the Lap Log HUD shows it (LapLogPlan::runningLapShown)
    const bool pitLap = pd.isLapViaPits(pd.getDisplayRaceNum());
    const bool running = LapLogPlan::runningLapShown(pd.isLapTimerValid(), pitLap, pd.isDisplayRiderFinished());

    rows = std::clamp(rows, 0, MAX_ROWS);
    const int logged = log ? static_cast<int>(log->size()) : 0;
    const int done = std::min(logged, std::max(0, rows - (running ? 1 : 0)));
    const int n = rows > 0 ? std::max(done + (running ? 1 : 0), 1) : 0;
    m_rows.rowCount = n;
    m_rows.rowBreakAt = -1;

    for (int r = 0; r < n; ++r) {
        char (&text)[ROW_FIELD_COUNT][32] = m_rows.rowText[r];
        uint8_t (&tone)[ROW_FIELD_COUNT] = m_rows.rowTone[r];
        for (int f = 0; f < ROW_FIELD_COUNT; ++f) {
            text[f][0] = '\0';
            tone[f] = TONE_NORMAL;
        }
        m_rows.rowNum[r] = r;
        const size_t len = sizeof(text[0]);

        if (r < done) {
            // A lap logged: the log is newest first, the rows oldest on top
            const LapLogEntry& e = (*log)[static_cast<size_t>(done - 1 - r)];
            snprintf(text[F_LAP], len, "L%d", e.lapNum + 1);
            // As the Lap Log HUD writes it: a lap with a time shows it, one
            // without says why (through the pits, or struck out)
            const bool timed = e.lapTime > 0 && e.isComplete;
            const bool counts = timed && e.isValid;
            const int sector[4] = { e.sector1, e.sector2, e.sector3, e.sector4 };
            for (int i = 0; i < CELLS; ++i)
                sectorCell(text[F_SECTOR[i]], len, tone[F_SECTOR[i]], sector[i], counts ? best[i] : -1);
            if (timed) {
                formatLapHundredths(text[F_TIME], len, e.lapTime, shortForm);
                if (counts && bestLap > 0 && e.lapTime <= bestLap) tone[F_TIME] = TONE_BEST;
            } else {
                snprintf(text[F_TIME], len, "%s", Placeholders::untimedLap(e.viaPits, e.isValid));
            }
            // A lap that sets nothing (struck, through the pits, untimed):
            // every cell muted
            if (!counts) for (int f = 0; f < ROW_FIELD_COUNT; ++f) tone[f] = TONE_EMPTY;
            continue;
        }

        if (!running) {
            // Nothing logged and nothing running: one empty row
            snprintf(text[F_LAP], len, "%s", Placeholders::GENERIC);
            for (int i = 0; i < CELLS; ++i) snprintf(text[F_SECTOR[i]], len, "%s", Placeholders::GENERIC);
            snprintf(text[F_TIME], len, "%s", Placeholders::GENERIC);
            for (int f = 0; f < ROW_FIELD_COUNT; ++f) tone[f] = TONE_EMPTY;
            continue;
        }

        // The lap running: lit, its crossed sectors good or bad against your
        // best, the last still to come
        snprintf(text[F_ME], len, "%s", "1");
        snprintf(text[F_LAP], len, "L%d", pd.getLapTimerCurrentLap() + 1);
        tone[F_LAP] = TONE_BEST;
        const CurrentLapData* cur = pd.getCurrentLapData();
        // A sector is timed once its split is crossed, and the one before it
        const int split[3] = { cur ? cur->split1 : -1, cur ? cur->split2 : -1, cur ? cur->split3 : -1 };
        int prev = 0;
        for (int i = 0; i < CELLS; ++i) {
            const int f = F_SECTOR[i];
            const int ms = i < CELLS - 1 && prev >= 0 && split[i] > prev ? split[i] - prev : -1;
            prev = ms > 0 ? split[i] : -1;
            if (ms <= 0) {
                snprintf(text[f], len, "%s", Placeholders::GENERIC);
                tone[f] = TONE_EMPTY;
                continue;
            }
            formatSector(text[f], len, ms);
            if (best[i] > 0) tone[f] = ms <= best[i] ? TONE_GOOD : TONE_BAD;
        }
        const int elapsed = pitLap ? -1 : pd.getElapsedLapTime();
        if (pitLap) {
            snprintf(text[F_TIME], len, "%s", Placeholders::PIT_LAP);
            tone[F_TIME] = TONE_EMPTY;
        } else if (elapsed > 0) {
            PluginUtils::formatLapTimeTenths(elapsed, text[F_TIME], len);
            tone[F_TIME] = runningTone();
        } else {
            snprintf(text[F_TIME], len, "%s", Placeholders::GENERIC);
            tone[F_TIME] = TONE_EMPTY;
        }
    }
}

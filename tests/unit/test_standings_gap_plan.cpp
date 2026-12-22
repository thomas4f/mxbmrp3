// ============================================================================
// tests/unit/test_standings_gap_plan.cpp
// Unit tests for hud/standings_gap_plan.h — the standings gap column decision.
//
// This tree used to be ~170 lines of nested if/else inside
// StandingsHud::rebuildRenderData(), only reachable by cross-compiling the DLL
// and driving real callbacks under Wine. The rules worth pinning are the ones a
// plausible-looking edit breaks silently (see the header):
//
//   - LAPPED and FINISHED riders must fall back to the OFFICIAL gap. A live gap
//     between riders on different laps is meaningless — it reads as a small
//     time difference when the truth is "+1 lap".
//   - A row is live only when the caller has a live gap from the reference
//     rider to it right now (Row::liveValid); it is measured rider to rider, so
//     the leader's row is live from the player's side like any other, and a
//     rider ahead of the reference reads negative.
//   - The official leader's zero official gap is a real value on whichever row
//     the running order puts them (the "-" a live lead pass used to leave).
//   - Under PLAYER reference a live gap is data enough: live from the gate.
//
// The formatting half (formatLapTime / formatTimeDiff) is covered by
// test_plugin_utils.cpp, and the end-to-end strings by the Wine integration
// tests (race_test.cpp, livegaps_test.cpp). This file covers the decision only.
// ============================================================================
#include "doctest.h"

#include "hud/standings_gap_plan.h"
#include <initializer_list>

using namespace StandingsGap;

namespace {

// A mid-race table with live gaps on, leader reference, everything shown.
Table raceTable() {
    Table t;
    t.reference = Reference::LEADER;
    t.scope = Scope::ALL;
    t.isRace = true;
    t.liveGapsEnabled = true;
    t.playerRowIndex = 5;
    t.playerHasGapData = true;
    t.leaderFinishTime = -1;  // race still running
    return t;
}

// An ordinary running rider a few seconds down the road, sampled this frame.
Row runningRow() {
    Row r;
    r.index = 2;
    r.stateNormal = true;
    r.officialGap = 4200;
    r.liveGap = 3900;   // from the table's reference rider
    r.liveValid = true;
    r.bestLap = 95000;
    return r;
}

}  // namespace

// --- non-participants -------------------------------------------------------

TEST_CASE("non-participant shows its state abbreviation as a label") {
    Table t = raceTable();
    Row r = runningRow();
    r.stateNormal = false;
    r.hasStateAbbr = true;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::StateAbbr);
    CHECK(p.style == Style::LABEL);
}

TEST_CASE("non-participant with no abbreviation blanks the cell") {
    // Deliberately Empty rather than Placeholder: an unrecognised state reads as
    // "nothing to say", not as missing data.
    Table t = raceTable();
    Row r = runningRow();
    r.stateNormal = false;
    r.hasStateAbbr = false;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::Empty);
    CHECK(p.style == Style::OFFICIAL);
}

TEST_CASE("state outranks everything, including the reference row") {
    // A retired leader must not show "Leader" as though still racing.
    Table t = raceTable();
    Row r = runningRow();
    r.isLeaderRow = true;
    r.stateNormal = false;
    r.hasStateAbbr = true;

    CHECK(planGap(t, r).kind == Kind::StateAbbr);
}

// --- the reference row ------------------------------------------------------

TEST_CASE("leader row mid-race shows the Leader label") {
    Table t = raceTable();
    Row r = runningRow();
    r.isLeaderRow = true;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::Label);
    CHECK(p.style == Style::LABEL);
}

TEST_CASE("leader row after the finish shows the finish time") {
    Table t = raceTable();
    t.leaderFinishTime = 1234567;
    Row r = runningRow();
    r.isLeaderRow = true;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::LapTime);
    CHECK(p.value == 1234567);
}

TEST_CASE("leader row finished with an unusable time falls back to the label") {
    // leaderFinishTime == 0 means "finished" without a usable duration; showing
    // a 0:00.000 finish time would be worse than the label.
    Table t = raceTable();
    t.leaderFinishTime = 0;
    Row r = runningRow();
    r.isLeaderRow = true;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::Label);
    CHECK(p.style == Style::LABEL);
}

TEST_CASE("player row under PLAYER reference shows the Player label") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    Row r = runningRow();
    r.isPlayerRow = true;

    CHECK(planGap(t, r).kind == Kind::Label);
}

TEST_CASE("player row under PLAYER reference after the finish shows its own time") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.leaderFinishTime = 1000000;  // the LEADER finishing is what ends the race
    t.playerFinishTime = 1050000;
    Row r = runningRow();
    r.isPlayerRow = true;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::LapTime);
    CHECK(p.value == 1050000);  // the player's time, not the leader's
}

TEST_CASE("reference row outside a race shows its best lap") {
    Table t = raceTable();
    t.isRace = false;
    Row r = runningRow();
    r.isLeaderRow = true;
    r.bestLap = 92345;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::LapTime);
    CHECK(p.value == 92345);
}

TEST_CASE("reference row outside a race with no lap yet is a placeholder") {
    Table t = raceTable();
    t.isRace = false;
    Row r = runningRow();
    r.isLeaderRow = true;
    r.bestLap = 0;

    CHECK(planGap(t, r).kind == Kind::Placeholder);
}

TEST_CASE("the leader row is live from the player's side like any other row") {
    // Under PLAYER reference the leader is an ordinary row. It used to read
    // from the official gap in every mode (its gap to the leader is 0, and a
    // zero never went live), so the one row the chasing player watches stood
    // still between splits: 43 s without a change on the 5 Nov race tape.
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.playerOfficialGap = 5200;
    Row r = runningRow();
    r.isLeaderRow = true;
    r.isOfficialLeader = true;
    r.officialGap = 0;
    r.liveGap = -5100;   // the leader is 5.1 s ahead of the player right now

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == -5100);
    CHECK(p.style == Style::LIVE);

    // No live gap right now: the official one, the leader's zero being data
    r.liveValid = false;
    p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == -5200);  // 0 - the player's own official gap
    CHECK(p.style == Style::OFFICIAL);
}

TEST_CASE("the official leader's zero gap is data on whichever row they are") {
    // Live updates on "Gaps + order": a rider passes the leader on track, so
    // the official leader is on row 2. With no live gap for a moment the row
    // must still read from the official gaps, not show a placeholder.
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.playerOfficialGap = 700;
    Row r = runningRow();
    r.index = 1;
    r.isLeaderRow = false;
    r.isOfficialLeader = true;
    r.officialGap = 0;
    r.liveValid = false;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == -700);

    // And an ordinary rider with no official gap yet has nothing to show
    r.isOfficialLeader = false;
    CHECK(planGap(t, r).kind == Kind::Placeholder);
}

// --- live vs official (leader reference) ------------------------------------

TEST_CASE("a fresh same-lap rider uses the live gap") {
    Plan p = planGap(raceTable(), runningRow());
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == 3900);  // live, not the 4200 official
    CHECK(p.style == Style::LIVE);
}

TEST_CASE("a LAPPED rider uses whole laps, never the live gap") {
    // The trap: gapLaps > 0 means a live time difference is meaningless.
    Row r = runningRow();
    r.gapLaps = 1;

    Plan p = planGap(raceTable(), r);
    CHECK(p.kind == Kind::LapDiff);
    CHECK(p.value == 1);
    CHECK(p.style == Style::OFFICIAL);  // not LIVE
}

TEST_CASE("a FINISHED rider uses the official gap, never the live gap") {
    Row r = runningRow();
    r.isFinished = true;

    Plan p = planGap(raceTable(), r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == 4200);  // official
    CHECK(p.style == Style::OFFICIAL);
}

TEST_CASE("a rider with no live gap right now keeps the official gap") {
    // Not sampled lately, or the reference rider is not: the caller says so.
    Row r = runningRow();
    r.liveValid = false;

    Plan p = planGap(raceTable(), r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == 4200);
    CHECK(p.style == Style::OFFICIAL);
}

TEST_CASE("a rider ahead of the reference reads a negative live gap") {
    // A pass on track the game has not made official: the passer is ahead of
    // the rider the gaps are measured from. The gap used to freeze instead.
    Table t = raceTable();
    Row r = runningRow();
    r.liveGap = -300;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.style == Style::LIVE);
    CHECK(p.value == -300);
}

TEST_CASE("live gaps switched off forces the official gap") {
    Table t = raceTable();
    t.liveGapsEnabled = false;

    Plan p = planGap(t, runningRow());
    CHECK(p.value == 4200);
    CHECK(p.style == Style::OFFICIAL);
}

TEST_CASE("no gap data at all is a placeholder") {
    Row r = runningRow();
    r.officialGap = 0;
    r.liveValid = false;
    r.gapLaps = 0;

    CHECK(planGap(raceTable(), r).kind == Kind::Placeholder);
}

// --- player reference -------------------------------------------------------

TEST_CASE("player-relative live gap is the gap from the player to the row") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    Row r = runningRow();
    r.liveGap = -1100;  // ahead of the player

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == -1100);
    CHECK(p.style == Style::LIVE);
}

TEST_CASE("a row with no live gap from the player falls back to the official gaps") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.playerOfficialGap = 5000;
    Row r = runningRow();
    r.liveValid = false;

    Plan p = planGap(t, r);
    CHECK(p.style == Style::OFFICIAL);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == 4200 - 5000);
}

TEST_CASE("player reference is live from the gate, before any official gap") {
    // From the gate to the player's first split there is no official gap, so
    // the column showed best laps (none yet: placeholders) for 24 s on the
    // 5 Nov race tape while the live gaps were there after 2.5 s.
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.playerHasGapData = false;
    Row r = runningRow();
    r.officialGap = 0;
    r.bestLap = 0;
    r.liveGap = 800;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.style == Style::LIVE);
    CHECK(p.value == 800);
}

TEST_CASE("a whole-lap difference outranks a time difference") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.liveGapsEnabled = false;
    t.playerGapLaps = 0;
    t.playerOfficialGap = 1000;
    Row r = runningRow();
    r.gapLaps = 2;
    r.officialGap = 4200;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::LapDiff);
    CHECK(p.value == 2);
}

TEST_CASE("player-relative lap difference is signed: a rider a lap ahead reads -1L") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.liveGapsEnabled = false;
    t.playerGapLaps = 2;  // the player is two laps down
    Row r = runningRow();
    r.gapLaps = 1;        // this rider is only one lap down

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::LapDiff);
    CHECK(p.value == -1);
}

TEST_CASE("a rider level with the player on both laps and time is a placeholder") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.liveGapsEnabled = false;
    t.playerOfficialGap = 4200;
    t.playerGapLaps = 0;

    CHECK(planGap(t, runningRow()).kind == Kind::Placeholder);
}

TEST_CASE("with no player reference yet, the column shows absolute best laps") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.playerHasGapData = false;
    Row r = runningRow();
    r.liveValid = false;
    r.bestLap = 94500;

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::LapTime);
    CHECK(p.value == 94500);
    CHECK(p.style == Style::OFFICIAL);
}

TEST_CASE("with no player reference and no lap time, the cell is a placeholder") {
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.playerHasGapData = false;
    Row r = runningRow();
    r.liveValid = false;
    r.bestLap = 0;

    CHECK(planGap(t, r).kind == Kind::Placeholder);
}

// --- scope ------------------------------------------------------------------

TEST_CASE("scope PLAYER blanks every row but the player's") {
    Table t = raceTable();
    t.scope = Scope::PLAYER;

    CHECK(planGap(t, runningRow()).kind == Kind::Placeholder);

    Row own = runningRow();
    own.isPlayerRow = true;
    own.index = t.playerRowIndex;
    CHECK(planGap(t, own).kind == Kind::TimeDiff);
}

TEST_CASE("scope ADJACENT shows only the player's row and its two neighbours") {
    Table t = raceTable();
    t.scope = Scope::ADJACENT;
    t.playerRowIndex = 5;

    for (int idx : {0, 1, 2, 3, 7, 8, 9}) {
        Row r = runningRow();
        r.index = idx;
        INFO("row " << idx);
        CHECK(planGap(t, r).kind == Kind::Placeholder);
    }
    for (int idx : {4, 5, 6}) {
        Row r = runningRow();
        r.index = idx;
        r.isPlayerRow = (idx == 5);
        INFO("row " << idx);
        CHECK(planGap(t, r).kind != Kind::Placeholder);
    }
}

TEST_CASE("scope ADJACENT with the player off screen blanks every row") {
    Table t = raceTable();
    t.scope = Scope::ADJACENT;
    t.playerRowIndex = -1;

    for (int idx = 0; idx < 6; ++idx) {
        Row r = runningRow();
        r.index = idx;
        INFO("row " << idx);
        CHECK(planGap(t, r).kind == Kind::Placeholder);
    }
}

TEST_CASE("the reference row keeps its label regardless of scope") {
    // Scope filtering must not blank the leader's "Leader" caption.
    Table t = raceTable();
    t.scope = Scope::PLAYER;
    Row r = runningRow();
    r.isLeaderRow = true;

    CHECK(planGap(t, r).kind == Kind::Label);
}

// --- adjacent tint ----------------------------------------------------------

TEST_CASE("adjacent tint marks the row above as Ahead and below as Behind") {
    Table t = raceTable();
    t.scope = Scope::ADJACENT;
    t.reference = Reference::PLAYER;
    t.playerRowIndex = 5;

    Row above = runningRow();
    above.index = 4;
    CHECK(planGap(t, above).tint == Tint::Ahead);

    Row below = runningRow();
    below.index = 6;
    CHECK(planGap(t, below).tint == Tint::Behind);
}

TEST_CASE("the player's own row is never tinted") {
    Table t = raceTable();
    t.scope = Scope::ADJACENT;
    t.reference = Reference::PLAYER;
    t.playerRowIndex = 5;
    Row r = runningRow();
    r.index = 5;
    r.isPlayerRow = true;

    // (isPlayerRow makes this the reference row under PLAYER reference.)
    CHECK(planGap(t, r).tint == Tint::None);
}

TEST_CASE("no tint under LEADER reference, even in adjacent scope") {
    // The tint means "ahead of / behind YOU", which is meaningless when the
    // numbers are relative to the leader.
    Table t = raceTable();
    t.scope = Scope::ADJACENT;
    t.reference = Reference::LEADER;
    t.playerRowIndex = 5;
    Row r = runningRow();
    r.index = 4;

    CHECK(planGap(t, r).tint == Tint::None);
}

TEST_CASE("no tint on a cell that ended up empty") {
    // A tinted placeholder would colour a dash for no reason.
    Table t = raceTable();
    t.scope = Scope::ADJACENT;
    t.reference = Reference::PLAYER;
    t.playerRowIndex = 5;
    t.playerOfficialGap = 4200;
    t.liveGapsEnabled = false;
    Row r = runningRow();
    r.index = 4;  // same lap, same official gap as the player -> placeholder

    Plan p = planGap(t, r);
    REQUIRE(p.kind == Kind::Placeholder);
    CHECK(p.tint == Tint::None);
}

TEST_CASE("no tint while the player has no gap data") {
    // The column is showing absolute lap times, so "ahead/behind" does not apply.
    Table t = raceTable();
    t.scope = Scope::ADJACENT;
    t.reference = Reference::PLAYER;
    t.playerRowIndex = 5;
    t.playerHasGapData = false;
    Row r = runningRow();
    r.index = 4;
    r.liveValid = false;

    Plan p = planGap(t, r);
    REQUIRE(p.kind == Kind::LapTime);
    CHECK(p.tint == Tint::None);
}

TEST_CASE("no tint outside adjacent scope") {
    Table t = raceTable();
    t.scope = Scope::ALL;
    t.reference = Reference::PLAYER;
    t.playerRowIndex = 5;
    Row r = runningRow();
    r.index = 4;

    CHECK(planGap(t, r).tint == Tint::None);
}

// --- totality ---------------------------------------------------------------

TEST_CASE("every input combination yields a usable plan") {
    // The caller switches on kind and casts style straight into the palette
    // index, so an unset or out-of-range field would render garbage rather than
    // fail. Sweep the flag space and assert the plan is always well-formed.
    for (int ref = 0; ref <= 1; ++ref) {
        for (int scope = 1; scope <= 3; ++scope) {
            for (int bits = 0; bits < 256; ++bits) {
                Table t = raceTable();
                t.reference = static_cast<Reference>(ref);
                t.scope = static_cast<Scope>(scope);
                t.isRace = (bits & 1) != 0;
                t.liveGapsEnabled = (bits & 2) != 0;
                t.playerHasGapData = (bits & 4) != 0;
                t.playerIsLeader = (bits & 8) != 0;

                Row r = runningRow();
                r.stateNormal = (bits & 16) != 0;
                r.hasStateAbbr = (bits & 32) != 0;
                r.isLeaderRow = (bits & 64) != 0;
                r.isFinished = (bits & 128) != 0;

                Plan p = planGap(t, r);
                INFO("ref=" << ref << " scope=" << scope << " bits=" << bits);
                CHECK(p.kind >= Kind::Empty);
                CHECK(p.kind <= Kind::LapDiff);
                CHECK(p.style >= Style::OFFICIAL);
                CHECK(p.style <= Style::LABEL);
                // A tint is only ever attached to a cell that shows something.
                if (p.tint != Tint::None) {
                    CHECK(p.kind != Kind::Placeholder);
                    CHECK(p.kind != Kind::Empty);
                }
                // The non-numeric kinds carry no value.
                if (p.kind == Kind::Empty || p.kind == Kind::Placeholder ||
                    p.kind == Kind::Label || p.kind == Kind::StateAbbr) {
                    CHECK(p.value == 0);
                }
            }
        }
    }
}

TEST_CASE("player reference, not live: the gap held at the last timing point outranks the official difference") {
    // The two official gaps are each refreshed at their own rider's crossing,
    // so their difference mixes two moments: on the 5 Nov race tape it showed
    // a rider on the wrong side of the player for 45 s, 11.5 s out at worst.
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.liveGapsEnabled = false;
    t.playerOfficialGap = 5000;
    Row r = runningRow();   // official 4200: "0.8 s ahead" by the difference
    r.heldValid = true;
    r.heldGap = 350;        // in truth 0.35 s behind at the last timing point

    Plan p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == 350);
    CHECK(p.style == Style::OFFICIAL);

    // A lap apart, the laps still win; and a finished rider's gap is final
    r.gapLaps = 1;
    CHECK(planGap(t, r).kind == Kind::LapDiff);
    r.gapLaps = 0;
    r.isFinished = true;
    CHECK(planGap(t, r).value == 4200 - 5000);
}

// --- the freeze on an exact gap ---------------------------------------------

// A live gap ticks between timing points; when an exact one comes in (the
// game's gap to the leader, or the gap held at a pair's timing point from the
// player) the row shows that one for General's Freeze, then goes live again.
TEST_CASE("a frozen row shows the exact gap, in the official style, instead of the live one") {
    // Leader reference: the game's own gap
    Row r = runningRow();
    r.frozen = true;
    Plan p = planGap(raceTable(), r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == 4200);   // not the live 3900
    CHECK(p.style == Style::OFFICIAL);

    // Player reference: the gap held at the pair's last timing point
    Table t = raceTable();
    t.reference = Reference::PLAYER;
    t.playerOfficialGap = 5000;
    r.heldValid = true;
    r.heldGap = -812;
    p = planGap(t, r);
    CHECK(p.kind == Kind::TimeDiff);
    CHECK(p.value == -812);
    CHECK(p.style == Style::OFFICIAL);

    // Thawed, live again
    r.frozen = false;
    p = planGap(t, r);
    CHECK(p.value == r.liveGap);
    CHECK(p.style == Style::LIVE);
}

TEST_CASE("the freeze changes nothing a lap apart or once finished") {
    Row r = runningRow();
    r.frozen = true;
    r.gapLaps = 1;
    CHECK(planGap(raceTable(), r).kind == Kind::LapDiff);
    r.gapLaps = 0;
    r.isFinished = true;
    const Plan p = planGap(raceTable(), r);
    CHECK(p.value == 4200);
    CHECK(p.style == Style::OFFICIAL);
}

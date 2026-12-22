// ============================================================================
// tests/integration/tests/gap_truth_test.cpp
// The live gaps against the TRUTH: a scripted race in which every rider's
// place on the lap is a known function of time, so the real gap between any two
// is known at every moment, driven through the real callbacks and compared with
// what the plugin says (PluginData::liveGap) and draws (the Standings rows).
//
// WHY THIS TEST EXISTS. Every gap test before it pinned the plugin against
// itself: "the row shows the engine's number". None asked whether the number
// was the gap. So for a year the live gaps read 0.35-0.53 s short and sawed,
// the leader's row never went live from the player's side, a whole lap flashed
// as the gap at the line, and a rider who passed the leader on track had no
// gap at all - each found only by replaying Thomas's race tapes against the
// track positions (the 5 Dec 2026 audit). The cases below are those faults:
//
//   - any pair, any moment, within TOLERANCE_MS of the truth: across the line,
//     across the first crossing after the gate (which the game does not count
//     as a lap), with speed varying round the lap
//   - the LEADER from the player's side (the row a chasing rider watches)
//   - two riders 0.15 s apart (inside one timing slot: no gap before)
//   - live from the gate, before any official gap exists
//   - a pass on track the game has not made official: the passer reads AHEAD
//   - a rider missing from one batch in seven keeps a live gap
//   - a time penalty is in the live gap as it is in the official one
//   - nothing is live once the race is over
//
// And how the column shows them: a live gap in tenths (in thousandths it never
// sits still), and for General's Freeze after an exact gap comes in - the gap
// held at a pair's timing point from the player, the game's own from the
// leader - that one, in full, its figures where the tenths' were.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "assertions.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

constexpr int RACE1 = 6;
constexpr int LAP_MS = 20000;
constexpr int STEP_MS = 10;
constexpr int TOLERANCE_MS = 30;
// A drawn live row: a rebuild at most 20 ms old, in tenths (the rest cut)
constexpr int ROW_TOLERANCE_MS = TOLERANCE_MS + 20 + 99;
constexpr double GATE = 0.90;   // where on the lap the gate is: the line comes 2 s after the drop

constexpr int LEAD = 10, ME = 22, CLOSE = 33, BACK = 44;
constexpr int PENALTY_MS = 5000;
constexpr int PENALTY_AT = 20000;

// Laps ridden after `ms` of riding: the first half of a lap takes 60% of its time
double ridden(double ms) {
    if (ms <= 0.0) return 0.0;
    const double laps = ms / LAP_MS;
    const double whole = std::floor(laps);
    const double f = laps - whole;
    return whole + (f < 0.6 ? f / 0.6 * 0.5 : 0.5 + (f - 0.6) / 0.4 * 0.5);
}

// How far behind the leader's schedule a rider is at `t`, in ms. ME closes from
// 1.5 s behind to 0.5 s ahead between 30 and 40 s (the pass is at 37.5 s).
double delay(int num, double t) {
    double me = 1500.0;
    if (t >= 40000.0) me = -500.0;
    else if (t > 30000.0) me = 1500.0 - (t - 30000.0) / 10000.0 * 2000.0;
    switch (num) {
        case LEAD: return 0.0;
        case ME: return me;
        case CLOSE: return me + 150.0;
        default: return 6000.0;
    }
}

float posOf(int num, double t) {
    const double p = GATE + ridden(t - delay(num, t));
    return static_cast<float>(p - std::floor(p));
}

// The first crossing after the gate is not counted
int lapsOf(int num, double t) {
    const double r = ridden(t - delay(num, t)) - (1.0 - GATE);
    return r < 1.0 ? 0 : static_cast<int>(std::floor(r));
}

// How long after `ahead` was at the spot `behind` is at now; negative when
// `behind` is in fact in front. Solves s - delay(ahead, s) = t - delay(behind, t).
double truthBehind(int ahead, int behind, double t) {
    const double riding = t - delay(behind, t);
    double s = riding;
    for (int i = 0; i < 40; ++i) s = riding + delay(ahead, s);
    return t - s;
}

std::vector<ClassRow> classification(double t) {
    // The game's order and gaps stay as they were at the first split: the pass
    // at 37.5 s is on track only. BACK's penalty is in his official gap.
    const int pen = t >= PENALTY_AT ? PENALTY_MS : 0;
    const int best = t > 2 * LAP_MS ? LAP_MS : 0;
    const bool gaps = t >= 8000.0;   // nobody has an official gap before the first split
    return {
        { .num = LEAD, .best = best, .laps = lapsOf(LEAD, t), .gap = 0 },
        { .num = ME, .best = best, .laps = lapsOf(ME, t), .gap = gaps ? 1500 : 0 },
        { .num = CLOSE, .best = best, .laps = lapsOf(CLOSE, t), .gap = gaps ? 1650 : 0 },
        { .num = BACK, .best = best, .laps = lapsOf(BACK, t), .gap = gaps ? 6000 + pen : 0, .penalty = pen },
    };
}

// The gap text on a rider's Standings row, in ms; false when it is not a time
bool rowGapMs(PluginHost& host, int num, int* gapMs) {
    double y = -1.0;
    const auto rows = host.hudStringRows("standings_hud");
    for (const auto& r : rows) if (r.text == std::to_string(num)) y = r.y;
    if (y < 0.0) return false;
    for (const auto& r : rows) {
        if (r.y != y || r.text.size() < 4 || (r.text[0] != '+' && r.text[0] != '-')) continue;
        if (r.text.find('.') == std::string::npos || r.text.find(':') != std::string::npos) continue;
        *gapMs = static_cast<int>(std::lround(std::atof(r.text.c_str()) * 1000.0));
        return true;
    }
    return false;
}

// A rider's gap cell on the Standings rows: its text and where it is drawn
// (the anchor: the column right-aligns); false when the row has no gap figure
bool rowGapCell(PluginHost& host, int num, std::string* text, double* x) {
    double y = -1.0;
    const auto rows = host.hudStringRows("standings_hud");
    for (const auto& r : rows) if (r.text == std::to_string(num)) y = r.y;
    if (y < 0.0) return false;
    for (const auto& r : rows) {
        if (r.y != y || r.text.size() < 4 || (r.text[0] != '+' && r.text[0] != '-')) continue;
        if (r.text.find('.') == std::string::npos) continue;
        *text = r.text;
        *x = r.x;
        return true;
    }
    return false;
}

// Figures after the point: 3 for an exact gap, 1 for a live one
int decimals(const std::string& text) {
    const size_t dot = text.find('.');
    return dot == std::string::npos ? 0 : static_cast<int>(text.size() - dot - 1);
}

}  // namespace

TEST_CASE("live gaps match the real gap between the riders, start to finish") {
    const char* save = "Z:\\tmp\\mxbmrp3-tests\\gap_truth\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasStringRows());
    REQUIRE(host.startup(save) >= 0);
    host.writeSettingsFile(save, "[Settings]\nversion=10\n\n[General]\nliveUpdates=1\n\n"
                                 "[StandingsHud]\nvisible=1\ngapMode=ALL\ngapReferenceMode=PLAYER\n");
    host.loadSettings(save);

    host.eventInit("TestTrack", "Bob");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(ME, "Bob");   // the first entry is the player
    host.addEntry(LEAD, "Alice");
    host.addEntry(CLOSE, "Carl");
    host.addEntry(BACK, "Dave");

    struct Pair { int ref, num; int from; };
    // From when each pair must have a live gap: the rider behind has to reach
    // where the one ahead has been (BACK leaves the gate 6 s after the leader)
    const std::vector<Pair> pairs = {
        { LEAD, ME, 3000 }, { ME, LEAD, 3000 }, { ME, CLOSE, 3000 }, { LEAD, BACK, 8000 }, { ME, BACK, 8000 },
    };
    int worst = 0, checked = 0, missing = 0;
    for (int step = 0, t = 0; t <= 60000; ++step, t += STEP_MS) {
        host.classify(RACE1, t, classification(t));
        std::vector<TrackRow> batch;
        for (int num : { LEAD, ME, CLOSE, BACK }) {
            // One batch in seven misses a rider, as the game's do
            if (step % 7 == 3 && num == (step % 2 ? ME : CLOSE)) continue;
            batch.push_back({ num, posOf(num, t) });
        }
        host.raceTrackPosition(batch);

        for (const Pair& p : pairs) {
            if (t < p.from) continue;
            int gap = 0;
            if (!host.liveGapBetween(p.ref, p.num, &gap)) {
                ++missing;
                INFO("no live gap " << p.ref << "->" << p.num << " at t=" << t);
                CHECK(false);
                continue;
            }
            double truth = truthBehind(p.ref, p.num, t);
            // Whoever is in front, the gap is read where the rider behind is
            if (truth < 0.0) truth = -truthBehind(p.num, p.ref, t);
            if (p.num == BACK && t >= PENALTY_AT) truth += PENALTY_MS;
            const int err = std::abs(gap - static_cast<int>(std::lround(truth)));
            if (err > TOLERANCE_MS) {
                INFO("gap " << p.ref << "->" << p.num << " at t=" << t << ": " << gap << " ms, truth " << truth);
                CHECK(err <= TOLERANCE_MS);
            }
            worst = std::max(worst, err);
            ++checked;
        }

        // The drawn rows, from the player's side
        if (t == 5000 || t == 25000 || t == 50000) {
            host.draw();
            host.draw();
            int shown = 0;
            // The leader's row: live before any official gap (5 s), mid-race
            // (25 s), and after the player has passed them on track (50 s)
            REQUIRE(rowGapMs(host, LEAD, &shown));
            const int want = t == 50000 ? 500 : -1500;
            INFO("leader row at t=" << t << ": " << shown);
            CHECK(std::abs(shown - want) <= ROW_TOLERANCE_MS);
            REQUIRE(rowGapMs(host, CLOSE, &shown));
            CHECK(std::abs(shown - 150) <= ROW_TOLERANCE_MS);
        }
    }
    MESSAGE("live gaps: " << checked << " readings, worst error " << worst << " ms, missing " << missing);
    CHECK(missing == 0);
    CHECK(worst <= TOLERANCE_MS);

    // The overlay's flag follows: a rider behind the leader is valid in the race
    {
        auto d = host.snapshot();
        CHECK(riderByNum(d, BACK).value("liveGapValid", false) == true);
        // CLOSE is ahead of the official leader on track: no gap TO the leader
        CHECK(riderByNum(d, CLOSE).value("liveGapValid", true) == false);
    }

    // Race over: nothing is live any more
    host.raceSessionState(RACE1, 16 | 512);
    host.classify(RACE1, 60010, classification(60010), /*sessionState=*/16 | 512);
    int gap = 0;
    CHECK_FALSE(host.liveGapBetween(LEAD, BACK, &gap));
    CHECK_FALSE(host.liveGapBetween(ME, LEAD, &gap));
    {
        auto d = host.snapshot();
        CHECK(riderByNum(d, BACK).value("liveGapValid", true) == false);
    }

    host.shutdown();
}

// Live updates Off, gaps measured from the player. The column was the
// difference of two official gaps to the leader, each refreshed at its own
// rider's crossing: here the game's figures have CLOSE 0.6 s AHEAD of the
// player (a stale gap from before the player passed them), and that is what
// the row showed until CLOSE's next crossing. Now each pair's gap is held as it
// stands when whichever of the two is behind crosses a timing point.
TEST_CASE("live updates off: the player's gaps are the real gap at the last timing point") {
    const char* save = "Z:\\tmp\\mxbmrp3-tests\\gap_truth_off\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasStringRows());
    REQUIRE(host.startup(save) >= 0);
    host.writeSettingsFile(save, "[Settings]\nversion=10\n\n[General]\nliveUpdates=0\n\n"
                                 "[StandingsHud]\nvisible=1\ngapMode=ALL\ngapReferenceMode=PLAYER\n");
    host.loadSettings(save);

    host.eventInit("TestTrack", "Bob");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(ME, "Bob");   // the first entry is the player
    host.addEntry(LEAD, "Alice");
    host.addEntry(CLOSE, "Carl");

    // A split line half a lap after the gate
    const auto throughSplit = [](int num, double t) {
        return static_cast<int>(std::floor(ridden(t - delay(num, t)) + 0.5));
    };
    int crossings = 0;
    for (int t = 0; t <= 29000; t += STEP_MS) {
        host.classify(RACE1, t, {
            { .num = LEAD, .laps = lapsOf(LEAD, t), .gap = 0 },
            { .num = ME, .laps = lapsOf(ME, t), .gap = 1500 },
            { .num = CLOSE, .laps = lapsOf(CLOSE, t), .gap = 900 },   // stale: in truth 1650
        });
        host.raceTrackPosition({ { LEAD, posOf(LEAD, t) }, { ME, posOf(ME, t) }, { CLOSE, posOf(CLOSE, t) } });
        for (int num : { LEAD, ME, CLOSE }) {
            if (t > 0 && throughSplit(num, t) != throughSplit(num, t - STEP_MS)) {
                host.raceSplit(RACE1, num, lapsOf(num, t), 0, 10000);
                ++crossings;
            }
        }
    }
    REQUIRE(crossings == 3);   // the split once for each of the three
    host.draw();
    host.draw();
    int shown = 0;
    REQUIRE(rowGapMs(host, CLOSE, &shown));
    CHECK(std::abs(shown - 150) <= TOLERANCE_MS);     // not the official -600
    REQUIRE(rowGapMs(host, LEAD, &shown));
    CHECK(std::abs(shown + 1500) <= TOLERANCE_MS);

    // And it holds between timing points: the same a second later
    for (int t = 29010; t <= 30000; t += STEP_MS) {
        host.classify(RACE1, t, {
            { .num = LEAD, .laps = lapsOf(LEAD, t), .gap = 0 },
            { .num = ME, .laps = lapsOf(ME, t), .gap = 1500 },
            { .num = CLOSE, .laps = lapsOf(CLOSE, t), .gap = 900 },
        });
        host.raceTrackPosition({ { LEAD, posOf(LEAD, t) }, { ME, posOf(ME, t) }, { CLOSE, posOf(CLOSE, t) } });
    }
    host.draw();
    REQUIRE(rowGapMs(host, CLOSE, &shown));
    CHECK(std::abs(shown - 150) <= TOLERANCE_MS);

    // The held gaps are the player's: asked from another rider (the display
    // rider changed, spectating) there is none, not the player's under a new name
    int held = 0;
    REQUIRE(host.splitGapBetween(ME, CLOSE, &held));
    CHECK(std::abs(held - 150) <= TOLERANCE_MS);
    CHECK_FALSE(host.splitGapBetween(CLOSE, ME, &held));
    CHECK_FALSE(host.splitGapBetween(CLOSE, LEAD, &held));
    CHECK_FALSE(host.splitGapBetween(LEAD, CLOSE, &held));

    // The camera moves to another rider (spectating) and a rider crosses a
    // timing point: the gaps held from the player are gone, not kept under the
    // new rider. ME is ahead of CLOSE, so this crossing holds nothing itself.
    REQUIRE(host.splitGapBetween(ME, LEAD, &held));
    host.spectateVehicles({ { ME, "Bob" }, { LEAD, "Alice" }, { CLOSE, "Carl" } }, /*curSelectionIndex=*/2);
    host.raceSplit(RACE1, ME, lapsOf(ME, 30000), 1, 20000);
    CHECK_FALSE(host.splitGapBetween(CLOSE, LEAD, &held));
    CHECK_FALSE(host.splitGapBetween(CLOSE, ME, &held));

    host.shutdown();
}

// Live updates on, gaps from the player, Freeze 3 s. CLOSE rides 0.15 s
// behind the player: as he crosses the split the gap between them is exact,
// and his row shows it in full for the Freeze, then ticks again in tenths. The
// figures do not move: the tenths are drawn where the thousandths end, less
// the two left off. Freeze Off never holds a row.
TEST_CASE("a live gap ticks in tenths and freezes on the exact gap at a timing point") {
    const char* save = "Z:\\tmp\\mxbmrp3-tests\\gap_truth_freeze\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasStringRows());
    REQUIRE(host.startup(save) >= 0);
    const auto settings = [&](int freezeMs) {
        host.writeSettingsFile(save, "[Settings]\nversion=10\n\n[General]\nliveUpdates=1\ndefaultFreeze=" +
                                     std::to_string(freezeMs) + "\n\n"
                                     "[StandingsHud]\nvisible=1\ngapMode=ALL\ngapReferenceMode=PLAYER\n");
        host.loadSettings(save);
    };
    settings(3000);

    host.eventInit("TestTrack", "Bob");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(ME, "Bob");   // the first entry is the player
    host.addEntry(LEAD, "Alice");
    host.addEntry(CLOSE, "Carl");

    // A split half a lap after the gate: the leader reaches it at 12 s, the
    // player at 13.5 s, CLOSE at 13.65 s
    const auto throughSplit = [](int num, double t) {
        return static_cast<int>(std::floor(ridden(t - delay(num, t)) + 0.5));
    };
    int t = 0;
    int closeCrossed = -1;
    const auto rideTo = [&](int to) {
        for (; t <= to; t += STEP_MS) {
            host.classify(RACE1, t, {
                { .num = LEAD, .laps = lapsOf(LEAD, t), .gap = 0 },
                { .num = ME, .laps = lapsOf(ME, t), .gap = 1500 },
                { .num = CLOSE, .laps = lapsOf(CLOSE, t), .gap = 1650 },
            });
            host.raceTrackPosition({ { LEAD, posOf(LEAD, t) }, { ME, posOf(ME, t) }, { CLOSE, posOf(CLOSE, t) } });
            for (int num : { LEAD, ME, CLOSE }) {
                if (t > 0 && throughSplit(num, t) != throughSplit(num, t - STEP_MS)) {
                    host.raceSplit(RACE1, num, lapsOf(num, t), 0, 10000);
                    if (num == CLOSE) closeCrossed = t;
                }
            }
        }
        host.draw();
        host.draw();
    };
    std::string text;
    double liveX = 0.0, frozenX = 0.0, x = 0.0;

    // Before the split: live, in tenths (0.15 s, cut)
    rideTo(13000);
    REQUIRE(rowGapCell(host, CLOSE, &text, &liveX));
    INFO("before the split: " << text);
    CHECK(text == "+0.1");

    // Through it: the gap held there, in full, in the official colour's style
    rideTo(14500);
    REQUIRE(closeCrossed > 13000);
    REQUIRE(rowGapCell(host, CLOSE, &text, &frozenX));
    INFO("frozen: " << text);
    CHECK(decimals(text) == 3);
    CHECK(std::abs(std::atof(text.c_str()) * 1000.0 - 150.0) <= TOLERANCE_MS);
    int held = 0;
    REQUIRE(host.splitGapBetween(ME, CLOSE, &held));
    CHECK(std::abs(std::atof(text.c_str()) * 1000.0 - held) <= 1.0);
    // The tenths end two figures short of where the full gap ends: the
    // figures shown stay put
    CHECK(liveX < frozenX);
    CHECK(frozenX - liveX < 0.05);
    // ...and the leader's row too, held as the player crossed (1.5 s ahead)
    REQUIRE(rowGapCell(host, LEAD, &text, &x));
    CHECK(decimals(text) == 3);

    // Still held near the end of the Freeze, live again after it
    rideTo(closeCrossed + 2900);
    REQUIRE(rowGapCell(host, CLOSE, &text, &x));
    CHECK(decimals(text) == 3);
    rideTo(closeCrossed + 3200);
    REQUIRE(rowGapCell(host, CLOSE, &text, &x));
    INFO("thawed: " << text);
    CHECK(decimals(text) == 1);
    CHECK(x == doctest::Approx(liveX));

    // Freeze Off: the next crossing holds nothing on the rows
    settings(0);
    const int before = closeCrossed;
    while (closeCrossed == before && t < 60000) rideTo(t + 200);
    REQUIRE(closeCrossed != before);
    REQUIRE(rowGapCell(host, CLOSE, &text, &x));
    INFO("Freeze Off, just after the crossing: " << text);
    CHECK(decimals(text) == 1);

    host.shutdown();
}

// Gaps from the leader: the exact gap is the game's own. When a new one comes
// in (the player's, 1.5 s -> 1.52 s at a split) that row shows it in full for
// the Freeze, then goes live again in tenths. A restart's clock running from
// 0 again never sees an old run's gap as fresh.
TEST_CASE("from the leader, a row freezes on each new official gap") {
    const char* save = "Z:\\tmp\\mxbmrp3-tests\\gap_truth_freeze_leader\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasStringRows());
    REQUIRE(host.startup(save) >= 0);
    host.writeSettingsFile(save, "[Settings]\nversion=10\n\n[General]\nliveUpdates=1\ndefaultFreeze=3000\n\n"
                                 "[StandingsHud]\nvisible=1\ngapMode=ALL\ngapReferenceMode=LEADER\n");
    host.loadSettings(save);

    host.eventInit("TestTrack", "Bob");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(ME, "Bob");
    host.addEntry(LEAD, "Alice");

    int t = 0;
    const auto rideTo = [&](int to, int myGap) {
        for (; t <= to; t += STEP_MS) {
            host.classify(RACE1, t, {
                { .num = LEAD, .laps = lapsOf(LEAD, t), .gap = 0 },
                { .num = ME, .laps = lapsOf(ME, t), .gap = myGap },
            });
            host.raceTrackPosition({ { LEAD, posOf(LEAD, t) }, { ME, posOf(ME, t) } });
        }
        host.draw();
        host.draw();
    };
    std::string text;
    double x = 0.0;
    rideTo(19990, 1500);   // long past the first gap's Freeze
    REQUIRE(rowGapCell(host, ME, &text, &x));
    INFO("live: " << text);
    CHECK(decimals(text) == 1);   // the live 1.5 s from the track, in tenths
    CHECK(std::abs(std::atof(text.c_str()) * 1000.0 - 1500.0) <= ROW_TOLERANCE_MS);

    rideTo(21000, 1520);
    REQUIRE(rowGapCell(host, ME, &text, &x));
    INFO("frozen: " << text);
    CHECK(text == "+1.520");

    rideTo(23500, 1520);   // the Freeze is over
    REQUIRE(rowGapCell(host, ME, &text, &x));
    INFO("thawed: " << text);
    CHECK(decimals(text) == 1);

    // The race restarts and the clock runs from 0 again: a gap stamped late
    // in the old run is "ahead" of the clock now and must not count as fresh
    // (it would freeze the row until the clock caught up with it)
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    t = 0;
    rideTo(6000, 1520);
    REQUIRE(rowGapCell(host, ME, &text, &x));
    INFO("after the restart: " << text);
    CHECK(decimals(text) == 1);

    host.shutdown();
}

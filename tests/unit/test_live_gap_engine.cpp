// ============================================================================
// tests/unit/test_live_gap_engine.cpp
// The live gap core (core/live_gap_engine.h): every rider's trail, and the gap
// between two riders read from them. Each case is a fault the old
// leader-stamp store had, found on Thomas's race tapes (5 Dec 2026 audit):
//   - gaps read SHORT by up to a slot and sawed back (the slot kept the time
//     the leader LEFT it): here a steady gap reads steady, to a few ms
//   - two riders in one slot had no gap ("+0.000" / a placeholder)
//   - a rider AHEAD of the reference had none (a lead pass froze the passer)
//   - a whole lap flashed as the gap at the line, as the lap count and the
//     wrap of trackPos do not move together: nothing here counts laps
//   - one missed batch dropped a rider to the official gap: staleness is by
//     the clock (FRESH_MS)
// and what a trail must forget: going back, a jump, a hole in the samples.
// The wiring (who has a live gap at all, penalties, the notification) is
// pinned by tests/integration/tests/livegaps_test.cpp and gap_truth_test.cpp.
// ============================================================================
#include "doctest.h"

#include "core/live_gap_engine.h"
#include "core/plugin_data_types.h"

#include <cmath>
#include <cstdlib>

using namespace LiveGap;

namespace {

constexpr int LAP_MS = 100000;

// A rider lapping at a steady pace, `behindMs` behind the rider who was at the
// line at t = 0. Speed varies round the lap (a slow half and a fast half), so a
// reading that assumed constant speed would be caught.
float posAt(int t, int behindMs) {
    const double lap = static_cast<double>(t - behindMs) / LAP_MS;
    double f = lap - std::floor(lap);
    // First half of the lap takes 60% of the time
    f = f < 0.6 ? f / 0.6 * 0.5 : 0.5 + (f - 0.6) / 0.4 * 0.5;
    return static_cast<float>(f);
}

// Run both riders from `from` to `to` in steps of `stepMs`
void run(Track& a, Track& b, int bBehindMs, int from, int to, int stepMs = 5) {
    for (int t = from; t <= to; t += stepMs) {
        sample(a, posAt(t, 0), t);
        sample(b, posAt(t, bBehindMs), t);
    }
}

}  // namespace

TEST_CASE("a steady gap reads steady, wherever the two are on the lap") {
    Track a, b;
    int worst = 0;
    for (int t = 0; t <= 3 * LAP_MS; t += 5) {
        sample(a, posAt(t, 0), t);
        if (t >= 3000) sample(b, posAt(t, 3000), t);
        if (t < 6000) continue;
        int gap = 0;
        REQUIRE(gapBehind(a, b, t, 3000, LAP_MS, &gap));
        worst = std::max(worst, std::abs(gap - 3000));
    }
    // The old store read this 3.000 s gap anywhere from 2.0 to 3.0
    CHECK(worst <= 15);
}

TEST_CASE("two riders in one slot have a gap") {
    Track a, b;
    run(a, b, 150, 0, 20000);   // 0.15 s apart: well inside half a percent of the lap
    int gap = 0;
    REQUIRE(gapBehind(a, b, 20000, 0, LAP_MS, &gap));
    CHECK(std::abs(gap - 150) <= 15);
}

TEST_CASE("a rider ahead of the reference reads negative") {
    Track a, b;
    run(a, b, 800, 0, 30000);
    int gap = 0;
    // b is behind a by 0.8 s, so a is AHEAD of b by 0.8 s
    REQUIRE(gapBehind(b, a, 30000, -800, LAP_MS, &gap));
    CHECK(std::abs(gap + 800) <= 15);
    // The hint is only a rough "which way round": a stale one still lands right
    REQUIRE(gapBehind(b, a, 30000, 5000, LAP_MS, &gap));
    CHECK(std::abs(gap + 800) <= 15);
}

TEST_CASE("the line is not special: no lap-sized gap as either rider crosses it") {
    Track a, b;
    // b crosses the line 1.2 s after a, on every lap
    for (int t = 0; t <= 3 * LAP_MS; t += 5) {
        sample(a, posAt(t, 0), t);
        sample(b, posAt(t, 1200), t);
        if (t < 5000) continue;
        int gap = 0;
        if (!gapBehind(a, b, t, 1200, LAP_MS, &gap)) continue;
        INFO("t=" << t);
        REQUIRE(std::abs(gap - 1200) <= 15);
    }
}

TEST_CASE("the hint picks between behind-by-x and ahead-by-y") {
    Track a, b;
    run(a, b, 30000, 0, 2 * LAP_MS + 50000);
    const int now = 2 * LAP_MS + 50000;
    int gap = 0;
    REQUIRE(gapBehind(a, b, now, 30000, LAP_MS, &gap));
    CHECK(std::abs(gap - 30000) <= 30);
    // Told that b is the one in front (by 70 s), the same trails read that
    REQUIRE(gapBehind(a, b, now, -70000, LAP_MS, &gap));
    CHECK(std::abs(gap + 70000) <= 30);
}

TEST_CASE("from the start only one reading exists, and it is taken") {
    // Both riders leave the same spot; b reaches where a has been 2 s later.
    // b has never been where a is now, so "a ahead of b" is the only trail.
    Track a, b;
    run(a, b, 2000, 0, 9000);
    int gap = 0;
    REQUIRE(gapBehind(a, b, 9000, 0, /*lapMs=*/0, &gap));
    CHECK(std::abs(gap - 2000) <= 15);
    // With a lap known, a lone reading more than half a lap off the hint is
    // the other way round and unknown: no gap rather than a wrong one
    CHECK_FALSE(gapBehind(a, b, 9000, -60000, LAP_MS, &gap));
}

TEST_CASE("a rider not sampled for longer than FRESH_MS has no live gap") {
    Track a, b;
    run(a, b, 1000, 0, 20000);
    int gap = 0;
    // One missed batch is not stale
    sample(a, posAt(20005, 0), 20005);
    CHECK(gapBehind(a, b, 20005, 1000, LAP_MS, &gap));
    for (int t = 20010; t <= 20000 + FRESH_MS + 100; t += 5) sample(a, posAt(t, 0), t);
    CHECK_FALSE(gapBehind(a, b, 20000 + FRESH_MS + 100, 1000, LAP_MS, &gap));
    CHECK_FALSE(gapBehind(b, a, 20000 + FRESH_MS + 100, -1000, LAP_MS, &gap));
}

TEST_CASE("a rider who stops falls back by the clock") {
    Track a, b;
    run(a, b, 1000, 0, 20000);
    const float stopped = posAt(20000, 1000);
    for (int t = 20005; t <= 24000; t += 5) {
        sample(a, posAt(t, 0), t);
        sample(b, stopped, t);
    }
    int gap = 0;
    REQUIRE(gapBehind(a, b, 24000, 1000, LAP_MS, &gap));
    CHECK(std::abs(gap - 5000) <= 15);
}

TEST_CASE("going back forgets the points ahead: no gap to a pass that was undone") {
    Track a, b;
    run(a, b, 2000, 0, 40000);
    // a is put back 10% of the lap (a reset to a marker), behind b now
    const float back = posAt(40000, 0) - 0.10f;
    for (int t = 40005; t <= 40100; t += 5) {
        sample(a, back, t);
        sample(b, posAt(t, 2000), t);
    }
    int at = 0;
    // a's trail no longer says a was where b is: that pass was undone
    CHECK_FALSE(passTime(a, b.pos, &at));
    int gap = 0;
    REQUIRE(gapBehind(b, a, 40100, 0, LAP_MS, &gap));
    CHECK(gap > 0);   // a is behind b now
}

TEST_CASE("a jump ahead leaves no points where the rider never rode") {
    Track a;
    for (int t = 0; t <= 10000; t += 5) sample(a, posAt(t, 0), t);
    const float before = a.pos;
    sample(a, before + 0.20f, 10005);   // 20% of the lap in 5 ms
    int at = 0;
    CHECK_FALSE(passTime(a, before + 0.10f, &at));
    // Where it rode is still there
    CHECK(passTime(a, before - 0.02f, &at));
}

TEST_CASE("a rider missing for a few batches is bridged, a long hole is not") {
    Track a;
    for (int t = 0; t <= 10000; t += 5) sample(a, posAt(t, 0), t);
    // 1.5 s without a sample, then on as before: the slots stepped over are
    // filled in along the way
    for (int t = 11500; t <= 12000; t += 5) sample(a, posAt(t, 0), t);
    int at = 0;
    REQUIRE(passTime(a, posAt(10750, 0), &at));
    CHECK(std::abs(at - 10750) <= 60);
    // A hole longer than BREAK_MS starts the trail over
    sample(a, posAt(12000 + BREAK_MS + 1000, 0), 12000 + BREAK_MS + 1000);
    CHECK_FALSE(passTime(a, posAt(9000, 0), &at));
}

TEST_CASE("a clock that runs back starts the trail over") {
    Track a;
    for (int t = 50000; t <= 60000; t += 5) sample(a, posAt(t, 0), t);
    sample(a, 0.10f, 100);   // a new session's clock
    int at = 0;
    CHECK_FALSE(passTime(a, posAt(55000, 0), &at));
    CHECK(a.time == 100);
}

TEST_CASE("positionIndex bounds every float") {
    CHECK(positionIndex(0.0f) == 0);
    CHECK(positionIndex(1.0f) == static_cast<int>(NUM_TIMING_POINTS) - 1);
    CHECK(positionIndex(-3.0f) == 0);
    CHECK(positionIndex(1e30f) == static_cast<int>(NUM_TIMING_POINTS) - 1);
    CHECK(positionIndex(std::nanf("")) == 0);
    CHECK(positionIndex(0.5f) == static_cast<int>(NUM_TIMING_POINTS) / 2);
    // A garbage position is not sampled at all
    Track a;
    sample(a, std::nanf(""), 10);
    CHECK_FALSE(a.seen);
}

// ---------------------------------------------------------------------------
// LiveGapClock: the clock the trails are stamped with (plugin_data_types.h).
// The session time only moves with a classification, so between two of them the
// clock runs on with the wall clock.
// ---------------------------------------------------------------------------
TEST_CASE("the clock runs on with the wall clock between classifications") {
    LiveGapClock clock;
    CHECK(clock.read(10000, 5000) == 10000);
    CHECK(clock.read(10000, 5040) == 10040);   // same session time, 40 ms later
    CHECK(clock.read(10000, 5100) == 10100);
    CHECK(clock.read(10120, 5120) == 10120);   // the next classification takes over
    CHECK(clock.read(10120, 5150) == 10150);
}

TEST_CASE("the run-on stops at its cap when classifications stop") {
    LiveGapClock clock;
    CHECK(clock.read(10000, 5000) == 10000);
    CHECK(clock.read(10000, 5000 + LiveGapClock::MAX_RUN_ON_MS) == 10000 + LiveGapClock::MAX_RUN_ON_MS);
    CHECK(clock.read(10000, 9000) == 10000 + LiveGapClock::MAX_RUN_ON_MS);   // paused, menu, lost server
}

TEST_CASE("a classification a little behind the run-on holds the clock, never turns it back") {
    LiveGapClock clock;
    CHECK(clock.read(10000, 5000) == 10000);
    CHECK(clock.read(10000, 5100) == 10100);
    CHECK(clock.read(10060, 5101) == 10100);   // the server says 10060: hold
    CHECK(clock.read(10060, 5130) == 10100);   // 10089 is still behind
    CHECK(clock.read(10060, 5160) == 10119);   // and on from there
}

TEST_CASE("a session time far back is a new clock") {
    LiveGapClock clock;
    CHECK(clock.read(60000, 5000) == 60000);
    CHECK(clock.read(0, 5010) == 0);           // a new session
    CHECK(clock.read(0, 5030) == 20);
}

TEST_CASE("with the wall clock off the clock is the session time") {
    LiveGapClock clock;
    clock.wall = false;
    CHECK(clock.read(10000, 5000) == 10000);
    CHECK(clock.read(10000, 5200) == 10000);
    CHECK(clock.read(10050, 5300) == 10050);
}

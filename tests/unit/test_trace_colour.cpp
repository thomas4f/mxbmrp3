// ============================================================================
// tests/unit/test_trace_colour.cpp
// The Map Trace's colours (hud/trace_colour.h). Pins:
//   - speedRange(): the 5th to the 95th percentile of the speeds ridden, so a
//     top-speed blip or a pit crawl does not flatten the rest; unknown speeds
//     (0) do not count; too few samples give no range
//   - bySpeed(): slow end Negative, middle Neutral, fast end Positive,
//     clamped outside the range; unknown speed Muted
//   - byDelta(): an even pace Muted, gaining toward Positive, losing toward
//     Negative, stronger with the rate and full from FULL_DELTA_MS_PER_PERCENT;
//     no reference Muted
//   - mixColor() blends RGB and keeps the base colour's alpha
// ============================================================================
#include "doctest.h"
#include "hud/trace_colour.h"

namespace {
const TraceColours::Palette P{
    PluginUtils::makeColor(100, 100, 100, 255),   // muted
    PluginUtils::makeColor(255, 0, 0, 255),       // slow / losing
    PluginUtils::makeColor(255, 255, 0, 255),     // middle
    PluginUtils::makeColor(0, 255, 0, 255),       // fast / gaining
};
int red(unsigned long c) { return static_cast<int>(c & 0xFF); }
int green(unsigned long c) { return static_cast<int>((c >> 8) & 0xFF); }
}  // namespace

TEST_CASE("speedRange: the 5th to the 95th percentile of the speeds ridden") {
    uint32_t hist[256] = {};
    int lo = 0, hi = 0;
    CHECK_FALSE(TraceColours::speedRange(hist, lo, hi));
    hist[0] = 1000;   // unknown speeds do not count
    CHECK_FALSE(TraceColours::speedRange(hist, lo, hi));
    for (int s = 20; s < 40; ++s) hist[s] = 50;   // 40-80 km/h, evenly
    hist[2] = 10;                                  // a pit crawl
    hist[200] = 10;                                // a top-speed blip
    REQUIRE(TraceColours::speedRange(hist, lo, hi));
    CHECK(lo >= 20);
    CHECK(lo <= 22);
    CHECK(hi >= 37);
    CHECK(hi <= 39);

    // A short ride (three points) still gets a scale, and an even pace a span
    // wide enough that it reads as the middle colour, not as all slow.
    uint32_t few[256] = {};
    few[30] = 2;
    few[31] = 1;
    REQUIRE(TraceColours::speedRange(few, lo, hi));
    CHECK(hi - lo == TraceColours::MIN_SPEED_SPAN);
    CHECK(lo <= 30);
    CHECK(hi >= 31);
    const TraceColours::Palette p{ 1, 2, 3, 4 };
    CHECK(TraceColours::bySpeed(30, lo, hi, p) != p.muted);
    // Near zero the span stays above "unknown".
    uint32_t crawl[256] = {};
    crawl[1] = 5;
    REQUIRE(TraceColours::speedRange(crawl, lo, hi));
    CHECK(lo >= 1);
}

TEST_CASE("bySpeed: Negative slow, Neutral middle, Positive fast, Muted unknown") {
    CHECK(TraceColours::bySpeed(20, 20, 40, P) == P.slow);
    CHECK(TraceColours::bySpeed(30, 20, 40, P) == P.middle);
    CHECK(TraceColours::bySpeed(40, 20, 40, P) == P.fast);
    CHECK(TraceColours::bySpeed(5, 20, 40, P) == P.slow);       // clamped
    CHECK(TraceColours::bySpeed(250, 20, 40, P) == P.fast);
    CHECK(TraceColours::bySpeed(0, 20, 40, P) == P.muted);
    CHECK(TraceColours::bySpeed(30, 20, 20, P) == P.muted);     // no range
    // In between, it blends: greener with speed.
    CHECK(green(TraceColours::bySpeed(25, 20, 40, P)) > green(P.slow));
    CHECK(red(TraceColours::bySpeed(35, 20, 40, P)) < red(P.middle));
}

TEST_CASE("byDelta: Muted at an even pace, Positive gaining, Negative losing, stronger with the rate") {
    CHECK(TraceColours::byDelta(0, P) == P.muted);
    CHECK(TraceColours::byDelta(TracePool::NO_DELTA, P) == P.muted);
    const int full = static_cast<int>(TraceColours::FULL_DELTA_MS_PER_PERCENT / TracePool::DELTA_UNIT);
    CHECK(TraceColours::byDelta(static_cast<int8_t>(full), P) == P.slow);
    CHECK(TraceColours::byDelta(static_cast<int8_t>(-full), P) == P.fast);
    CHECK(TraceColours::byDelta(63, P) == P.slow);              // past full: held
    const unsigned long a = TraceColours::byDelta(2, P), b = TraceColours::byDelta(8, P);
    CHECK(red(a) > red(P.muted));
    CHECK(red(b) > red(a));
    CHECK(green(TraceColours::byDelta(-4, P)) > green(P.muted));
}

TEST_CASE("ColourFollower: speed over the clock, the gap's rate along the lap") {
    using TraceColours::ColourFollower;
    ColourFollower f;
    // 10 m every 400 ms = 90 km/h; the gap grows 20 ms per 1% of the lap.
    TracePool::Colour c{};
    for (int i = 0; i < 20; ++i) {
        c = f.next(10.0f * static_cast<float>(i), 0.0f, 1000 + 400 * i, 0.01f * static_cast<float>(i), true, 20 * i);
    }
    CHECK(c.speed == TracePool::packSpeed(90.0f));
    CHECK(c.delta == TracePool::packDelta(20.0f));

    // Too soon to measure (same batch twice): the speed holds.
    CHECK(f.next(190.0f, 0.0f, 1000 + 400 * 19 + 10, 0.19f, true, 380).speed == c.speed);

    // Over the line the gap starts again near zero: the rate carries on.
    ColourFollower w;
    for (int i = 0; i < 20; ++i) {
        w.next(0.0f, 10.0f * static_cast<float>(i), 400 * i, 0.80f + 0.01f * static_cast<float>(i), true, 20 * i);
    }
    CHECK(w.next(0.0f, 200.0f, 400 * 20, 0.0f, true, 0).delta == TracePool::packDelta(20.0f));
    const TracePool::Colour wrapped = w.next(0.0f, 210.0f, 400 * 21, 0.01f, true, -60);
    CHECK(wrapped.delta < 0);   // gaining now (smoothed toward it)
    // Riding back along the lap: no rate until it is measured afresh.
    CHECK(w.next(0.0f, 200.0f, 400 * 22, 0.005f, true, -60).delta == TracePool::NO_DELTA);

    // No gap (no reference): no delta. A warp (500 m in 400 ms): no speed.
    CHECK(f.next(220.0f, 0.0f, 1000 + 400 * 22, 0.02f, false, 0).delta == TracePool::NO_DELTA);
    CHECK(f.next(720.0f, 0.0f, 1000 + 400 * 23, 0.03f, true, 0).speed == 0);
    // A long pause starts the speed again rather than averaging across it.
    CHECK(f.next(730.0f, 0.0f, 1000 + 400 * 23 + 5000, 0.04f, true, 0).speed == 0);

    f.reset();
    CHECK(f.next(0.0f, 0.0f, 0, 0.5f, true, 0).delta == TracePool::NO_DELTA);
}

TEST_CASE("mixColor blends RGB and keeps the base alpha") {
    const unsigned long from = PluginUtils::makeColor(0, 0, 0, 200);
    const unsigned long to = PluginUtils::makeColor(255, 100, 50, 255);
    CHECK(PluginUtils::mixColor(from, to, 0.0f) == from);
    CHECK(PluginUtils::mixColor(from, to, 1.0f) == PluginUtils::makeColor(255, 100, 50, 200));
    CHECK(PluginUtils::mixColor(from, to, 0.5f) == PluginUtils::makeColor(128, 50, 25, 200));
}

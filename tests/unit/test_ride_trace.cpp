// ============================================================================
// tests/unit/test_ride_trace.cpp
// RideTrace + TracePool (core/ride_trace.h): the Map Trace's bounded point lists.
//
// What has to hold is the bound: a session of any length fits the fixed pool,
// a straight costs two points, a corner stays within the tolerance of where the
// rider actually went, a warp never joins two places nobody rode between, and
// one long trace cannot starve the others sharing the pool.
// ============================================================================
#include "doctest.h"

#include "core/ride_trace.h"

#include <cmath>
#include <algorithm>
#include <memory>

namespace {
// The pool is ~200 KB: on the heap, not the test's stack.
struct Fixture {
    std::unique_ptr<TracePool> pool = std::make_unique<TracePool>();
    RideTrace t;
    Fixture() { t.bind(*pool); }
};

// Feed a path sampled every `step` metres, as a frame-rate sampler would.
template <typename F>
void ride(RideTrace& t, float lengthM, float step, F at) {
    for (float s = 0.0f; s <= lengthM; s += step) {
        float x, y;
        at(s, x, y);
        t.add(x, y);
    }
}

// Distance from (px,py) to the trace's polyline, over joined pieces only.
float distanceToTrace(const RideTrace& t, float px, float py) {
    float best = 1e9f;
    for (int i = 1; i < t.size(); ++i) {
        if (t[i].strokeStart) continue;
        const float ax = t[i - 1].x, ay = t[i - 1].y, bx = t[i].x, by = t[i].y;
        const float vx = bx - ax, vy = by - ay;
        const float len2 = vx * vx + vy * vy;
        float u = len2 > 0.0f ? ((px - ax) * vx + (py - ay) * vy) / len2 : 0.0f;
        u = u < 0.0f ? 0.0f : (u > 1.0f ? 1.0f : u);
        const float ex = ax + vx * u - px, ey = ay + vy * u - py;
        best = std::fmin(best, std::sqrt(ex * ex + ey * ey));
    }
    return best;
}
}  // namespace

TEST_CASE("RideTrace: a straight is two points however long") {
    Fixture f;
    RideTrace& t = f.t;
    ride(t, 500.0f, 0.05f, [](float s, float& x, float& y) { x = s; y = 0.0f; });
    CHECK(t.size() == 2);
    CHECK(t[0].strokeStart);
    CHECK_FALSE(t[1].strokeStart);
    CHECK(t[1].x == doctest::Approx(500.0f).epsilon(0.01));
}

TEST_CASE("RideTrace: standing still adds nothing") {
    Fixture f;
    RideTrace& t = f.t;
    for (int i = 0; i < 10000; ++i) t.add(3.0f, 4.0f);
    CHECK(t.size() == 1);
}

TEST_CASE("RideTrace: a circle stays within tolerance of the ridden line") {
    Fixture f;
    RideTrace& t = f.t;
    constexpr float R = 30.0f;
    ride(t, 2.0f * 3.14159265f * R, 0.05f, [&](float s, float& x, float& y) {
        x = R * std::cos(s / R);
        y = R * std::sin(s / R);
    });
    CHECK(t.size() > 8);
    CHECK(t.size() < 120);   // far fewer than the 188 raw 1 m steps
    for (float a = 0.0f; a < 6.0f; a += 0.1f) {
        CHECK(distanceToTrace(t, R * std::cos(a), R * std::sin(a)) <= RideTrace::TOLERANCE + 0.05f);
    }
}

TEST_CASE("RideTrace: a warp starts a new stroke instead of joining") {
    Fixture f;
    RideTrace& t = f.t;
    ride(t, 50.0f, 0.05f, [](float s, float& x, float& y) { x = s; y = 0.0f; });
    ride(t, 50.0f, 0.05f, [](float s, float& x, float& y) { x = s; y = 200.0f; });
    int strokes = 0;
    for (int i = 0; i < t.size(); ++i) strokes += t[i].strokeStart ? 1 : 0;
    CHECK(strokes == 2);
    // Nothing near the gap between the two lines.
    CHECK(distanceToTrace(t, 25.0f, 100.0f) > 90.0f);
}

TEST_CASE("RideTrace: a whole session fits, newest riding at full detail") {
    Fixture f;
    RideTrace& t = f.t;
    // 300 km of wandering: far more corners than the buffer holds at full detail.
    float lastX = 0.0f, lastY = 0.0f;
    ride(t, 300000.0f, 0.5f, [&](float s, float& x, float& y) {
        x = s * 0.001f + 40.0f * std::sin(s * 0.05f);
        y = 40.0f * std::cos(s * 0.031f);
        lastX = x;
        lastY = y;
    });
    CHECK(t.size() <= RideTrace::MAX_BLOCKS * RideTrace::BLOCK);
    CHECK(t.size() > (RideTrace::MAX_BLOCKS - 1) * RideTrace::BLOCK);
    CHECK(t.blockCount() == RideTrace::MAX_BLOCKS);
    CHECK(t[0].strokeStart);   // the first point left starts the line
    CHECK(t.tolerance() == RideTrace::TOLERANCE);
    // The start of the session went; the newest riding is there.
    CHECK(t[0].x > 1.0f);
    CHECK(std::hypot(t[t.size() - 1].x - lastX, t[t.size() - 1].y - lastY) < RideTrace::MIN_STEP + 0.5f);
    // ... and as detailed as a fresh trace: the last wiggle stays within the
    // tolerance of where it was ridden.
    for (float s = 299000.0f; s < 300000.0f; s += 7.0f) {
        const float x = s * 0.001f + 40.0f * std::sin(s * 0.05f);
        const float y = 40.0f * std::cos(s * 0.031f);
        CHECK(distanceToTrace(t, x, y) <= RideTrace::TOLERANCE + 0.05f);
    }
}

TEST_CASE("RideTrace: a trace limited to one block keeps its newer half") {
    auto pool = std::make_unique<TracePool>();
    RideTrace t;
    t.bind(*pool, RideTrace::MIN_STEP, RideTrace::TOLERANCE, 1);
    float s = 0.0f, lastX = 0.0f, lastY = 0.0f;
    for (int i = 0; i < 20000; ++i) {
        s += 0.5f;
        lastX = s;                                  // always onward, so x tells the age
        lastY = 40.0f * std::sin(s * 0.05f);
        t.add(lastX, lastY);
    }
    CHECK(t.blockCount() == 1);
    // The newest riding is what stays: the last point is within a step of the
    // last sample, and the first is from the last few hundred metres of 10 km.
    CHECK(std::hypot(t[t.size() - 1].x - lastX, t[t.size() - 1].y - lastY) < RideTrace::MIN_STEP + 0.5f);
    CHECK(t[0].x > lastX - 500.0f);
    CHECK(t.size() > RideTrace::BLOCK / 2);
    CHECK(t[0].strokeStart);
    CHECK(t.tolerance() == RideTrace::TOLERANCE);
    // The box still holds every point (it was rebuilt after the shift).
    const auto& box = t.box(0);
    for (int i = 0; i < t.size(); ++i) {
        CHECK(t[i].x >= box.minX);
        CHECK(t[i].x <= box.maxX);
        CHECK(t[i].y >= box.minY);
        CHECK(t[i].y <= box.maxY);
    }
}

TEST_CASE("RideTrace: non-finite samples are ignored") {
    Fixture f;
    RideTrace& t = f.t;
    t.add(1.0f, 1.0f);
    t.add(std::nanf(""), 2.0f);
    t.add(INFINITY, 2.0f);
    CHECK(t.size() == 1);
    float hx, hy, hh;
    REQUIRE(t.head(hx, hy, hh));
    CHECK(hx == 1.0f);
}

TEST_CASE("TracePool: a long trace gives blocks back before it starves another") {
    auto pool = std::make_unique<TracePool>();
    // Many traces, each wandering far, so together they want far more than the pool.
    constexpr int N = 12;
    RideTrace traces[N];
    for (auto& tr : traces) tr.bind(*pool);
    for (int lap = 0; lap < 40; ++lap) {
        for (int k = 0; k < N; ++k) {
            ride(traces[k], 2000.0f, 0.5f, [&](float s, float& x, float& y) {
                const float u = s + 2000.0f * static_cast<float>(lap);
                x = 1000.0f * static_cast<float>(k) + u * 0.01f + 40.0f * std::sin(u * 0.05f);
                y = 40.0f * std::cos(u * 0.031f + static_cast<float>(k));
            });
        }
    }
    int blocks = 0;
    for (auto& tr : traces) {
        blocks += tr.blockCount();
        CHECK(tr.size() > 0);
        CHECK(tr[0].strokeStart);
    }
    CHECK(blocks + pool->freeBlocks() == TracePool::BLOCKS);   // nothing leaked
    // Shared about evenly: no trace holds more than twice another's blocks.
    int lo = 1 << 30, hi = 0;
    for (auto& tr : traces) { lo = std::min(lo, tr.blockCount()); hi = std::max(hi, tr.blockCount()); }
    CHECK(hi <= 2 * lo + 1);
}

TEST_CASE("TracePool: a cleared trace gives its blocks back") {
    auto pool = std::make_unique<TracePool>();
    RideTrace a, b;
    a.bind(*pool);
    b.bind(*pool);
    ride(a, 30000.0f, 0.5f, [](float s, float& x, float& y) { x = s * 0.01f; y = 40.0f * std::sin(s * 0.05f); });
    CHECK(pool->freeBlocks() < TracePool::BLOCKS);
    a.clear();
    CHECK(pool->freeBlocks() == TracePool::BLOCKS);
    CHECK(a.size() == 0);
}

namespace {
// Wiggle a trace forward until it holds `blocks` blocks (or the pool is dry).
void fillTo(RideTrace& t, const TracePool& pool, int blocks, float& s, float lane) {
    while (t.blockCount() < blocks && !(pool.freeBlocks() == 0 && t.size() == t.blockCount() * RideTrace::BLOCK)) {
        s += 0.5f;
        t.add(lane + s * 0.01f + 40.0f * std::sin(s * 0.05f), 40.0f * std::cos(s * 0.031f));
    }
}
}  // namespace

TEST_CASE("TracePool: a full pool still makes room for a newcomer") {
    auto pool = std::make_unique<TracePool>();
    constexpr int FULL = TracePool::BLOCKS / RideTrace::MAX_BLOCKS;
    RideTrace full[FULL], late;
    float s = 0.0f;
    for (int k = 0; k < FULL; ++k) {
        full[k].bind(*pool);
        fillTo(full[k], *pool, RideTrace::MAX_BLOCKS, s, 1000.0f * static_cast<float>(k));
    }
    REQUIRE(pool->freeBlocks() == 0);
    late.bind(*pool);
    float s2 = 0.0f;
    for (int i = 0; i < 4000; ++i) {
        s2 += 0.5f;
        late.add(-5000.0f + 40.0f * std::sin(s2 * 0.05f), 40.0f * std::cos(s2 * 0.031f) + s2 * 0.01f);
    }
    CHECK(late.size() > RideTrace::BLOCK);   // it got more than one block's worth
    CHECK(late.blockCount() > 1);
    int blocks = late.blockCount();
    for (auto& tr : full) blocks += tr.blockCount();
    CHECK(blocks + pool->freeBlocks() == TracePool::BLOCKS);
}

TEST_CASE("TracePool: a trace the pool takes a block from to make room keeps no spare block") {
    // Five traces capped at 40 blocks, then one under its own cap of 64 that
    // ends up the biggest when the pool runs dry: its next point takes ITS
    // oldest block, which it is then handed back.
    auto pool = std::make_unique<TracePool>();
    RideTrace small[5], big;
    float s = 0.0f;
    for (int k = 0; k < 5; ++k) {
        small[k].bind(*pool, RideTrace::MIN_STEP, RideTrace::TOLERANCE, 40);
        fillTo(small[k], *pool, 40, s, 1000.0f * static_cast<float>(k));
    }
    big.bind(*pool);
    fillTo(big, *pool, RideTrace::MAX_BLOCKS, s, -3000.0f);
    REQUIRE(pool->freeBlocks() == 0);
    REQUIRE(big.blockCount() < RideTrace::MAX_BLOCKS);
    const int before = big.blockCount();
    for (int i = 0; i < 4000; ++i) {
        s += 0.5f;
        big.add(-3000.0f + s * 0.01f + 40.0f * std::sin(s * 0.05f), 40.0f * std::cos(s * 0.031f));
    }
    CHECK(big.blockCount() == before);   // it took from itself, not from the others
    int blocks = big.blockCount();
    for (auto& tr : small) {
        blocks += tr.blockCount();
        CHECK(tr.blockCount() == 40);
    }
    CHECK(blocks + pool->freeBlocks() == TracePool::BLOCKS);   // nothing leaked
    // Every block a trace holds has points in it.
    CHECK(big.size() > (big.blockCount() - 1) * RideTrace::BLOCK);
    CHECK(big[0].strokeStart);
}

TEST_CASE("RideTrace: out and back along the same line keeps the far end") {
    Fixture f;
    RideTrace& t = f.t;
    ride(t, 100.0f, 0.05f, [](float s, float& x, float& y) { x = s; y = 0.0f; });
    ride(t, 100.0f, 0.05f, [](float s, float& x, float& y) { x = 100.0f - s; y = 0.0f; });
    REQUIRE(t.size() >= 3);
    float far = 0.0f;
    for (int i = 0; i < t.size(); ++i) far = std::max(far, t[i].x);
    CHECK(far == doctest::Approx(100.0f).epsilon(0.02));
    CHECK(distanceToTrace(t, 100.0f, 0.0f) < RideTrace::MIN_STEP);   // within one step of the turn
}

TEST_CASE("RideTrace: a straight over a hill keeps the hill") {
    // Straight across the ground, so the plan alone would fold it into two
    // points and the Map's Relief would draw the line through the hill.
    Fixture f;
    auto hill = [](float s) { return 10.0f - 10.0f * std::cos(2.0f * 3.14159265f * s / 400.0f); };
    for (float s = 0.0f; s <= 400.0f; s += 0.5f) f.t.add(s, 0.0f, hill(s));
    CHECK(f.t.size() > 8);
    // The kept line stays within the tolerance (plus the stored step) of the
    // ground's height everywhere along it.
    float worst = 0.0f;
    for (int i = 1; i < f.t.size(); ++i) {
        const auto& a = f.t[i - 1];
        const auto& b = f.t[i];
        for (float x = a.x; x <= b.x; x += 0.5f) {
            const float u = b.x > a.x ? (x - a.x) / (b.x - a.x) : 0.0f;
            const float h = TracePool::heightOf(a) + (TracePool::heightOf(b) - TracePool::heightOf(a)) * u;
            worst = std::fmax(worst, std::fabs(h - hill(x)));
        }
    }
    INFO("worst height error " << worst << " m over " << f.t.size() << " points");
    CHECK(worst <= RideTrace::TOLERANCE + 2.0f * TracePool::HEIGHT_UNIT);

    // A steady climb is as straight as flat ground: still two points.
    Fixture g;
    for (float s = 0.0f; s <= 400.0f; s += 0.5f) g.t.add(s, 0.0f, s * 0.05f);
    CHECK(g.t.size() == 2);
    CHECK(TracePool::heightOf(g.t[1]) == doctest::Approx(20.0f).epsilon(0.01));
    float hx, hy, hh;
    REQUIRE(g.t.head(hx, hy, hh));
    CHECK(hh == doctest::Approx(20.0f));
}

TEST_CASE("TracePool: a height past what a point holds is held at the limit, and costs no room") {
    CHECK(sizeof(TracePool::Point) == 12);
    CHECK(TracePool::packHeight(1e9f) == 32767);
    CHECK(TracePool::packHeight(-1e9f) == -32768);
    CHECK(TracePool::packHeight(std::nanf("")) == 0);
    TracePool::Point p{};
    p.h = TracePool::packHeight(12.34f);
    CHECK(TracePool::heightOf(p) == doctest::Approx(12.3f));
}

TEST_CASE("TracePool: speed and lap delta ride in the point, held at their limits") {
    CHECK(TracePool::packSpeed(0.0f) == 0);              // unknown
    CHECK(TracePool::packSpeed(0.4f) == 1);              // moving, however slowly
    CHECK(TracePool::packSpeed(100.0f) == 50);
    CHECK(TracePool::packSpeed(1e9f) == 255);
    CHECK(TracePool::packSpeed(std::nanf("")) == 0);
    CHECK(TracePool::packDelta(40.0f) == 10);
    CHECK(TracePool::packDelta(-1e9f) == -63);
    CHECK(TracePool::packDelta(1e9f) == 63);
    CHECK(TracePool::packDelta(std::nanf("")) == TracePool::NO_DELTA);
    TracePool::Point p{};
    CHECK(p.delta() == TracePool::NO_DELTA);             // a zeroed point has none
    for (int d : { -63, -1, 0, 1, 63, static_cast<int>(TracePool::NO_DELTA) }) {
        p.setColour({ 200, static_cast<int8_t>(d) });
        p.strokeStart = 1;
        CHECK(p.delta() == d);
        CHECK(p.speed == 200);
        CHECK(p.strokeStart == 1);                       // the flag shares the byte
    }
}

TEST_CASE("RideTrace: a straight keeps a point where the speed changes") {
    TracePool pool;
    RideTrace t;
    t.bind(pool);
    // 200 m dead straight: one piece at one speed ...
    for (int i = 0; i <= 400; ++i) t.add(static_cast<float>(i) * 0.5f, 0.0f, 0.0f, { 30, 0 });
    CHECK(t.size() == 2);
    // ... while speeding up from 60 to 140 km/h keeps one about every 6 km/h.
    RideTrace u;
    u.bind(pool);
    for (int i = 0; i <= 400; ++i) {
        u.add(static_cast<float>(i) * 0.5f, 0.0f, 0.0f, { TracePool::packSpeed(60.0f + 0.2f * static_cast<float>(i)), 0 });
    }
    CHECK(u.size() >= 10);
    CHECK(u.size() <= 20);
    for (int i = 1; i < u.size(); ++i) CHECK(u[i].speed >= u[i - 1].speed);
    // Gaining turning to losing does the same.
    RideTrace v;
    v.bind(pool);
    for (int i = 0; i <= 400; ++i) v.add(static_cast<float>(i) * 0.5f, 0.0f, 0.0f, { 30, static_cast<int8_t>(i < 200 ? -10 : 10) });
    CHECK(v.size() >= 3);
    CHECK(v[v.size() - 1].delta() == 10);
    CHECK(v[1].delta() == -10);
}

TEST_CASE("RideTrace: dropped() names a point for the trace's life, and a lap copies out whole") {
    auto pool = std::make_unique<TracePool>();
    RideTrace t, lap;
    t.bind(*pool, RideTrace::MIN_STEP, RideTrace::TOLERANCE, 2);
    lap.bind(*pool);
    // A wiggle that keeps every sample a point, so the numbering is easy to follow.
    float s = 0.0f;
    auto step = [&]() { s += 2.0f; t.add(s, (static_cast<int>(s) % 4 == 0) ? 1.0f : -1.0f); };
    for (int i = 0; i < 80; ++i) step();
    CHECK(t.dropped() == 0);
    const long long mark = t.dropped() + t.size();   // where the next lap begins
    const float markX = s + 2.0f;
    for (int i = 0; i < 70; ++i) step();
    // Two blocks at most: the oldest went, and the count says how many points.
    CHECK(t.dropped() > 0);
    CHECK(t.dropped() % RideTrace::BLOCK == 0);
    const int at = static_cast<int>(mark - t.dropped());
    REQUIRE(at >= 0);
    CHECK(t[at].x == doctest::Approx(markX));

    lap.copyFrom(t, at, at + 20);
    REQUIRE(lap.size() == 20);
    CHECK(lap[0].strokeStart);
    for (int i = 0; i < 20; ++i) CHECK(lap[i].x == t[at + i].x);
    float hx, hy, hh;
    CHECK_FALSE(lap.head(hx, hy, hh));   // a copy has no rider at its end

    t.clear();
    CHECK(t.dropped() == 0);
}

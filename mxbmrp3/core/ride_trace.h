// ============================================================================
// core/ride_trace.h
// RideTrace: where one rider has been this session, in world metres, as a
// bounded list of points for the Map's Trace to draw. TracePool: the one fixed
// block of memory every rider's trace takes its points from.
//
// BOUNDED BY CONSTRUCTION, whatever the session length:
//   - a point is only taken after the rider has moved the step (1 m), so a
//     rider standing still adds nothing;
//   - a new point that keeps the line it extends within the tolerance of
//     every raw sample since the last kept point REPLACES the last point
//     instead of adding one (an incremental line simplification): a straight is
//     two points however long it is, and a corner gets what it needs to look
//     round at map scale;
//   - a trace that reaches its own limit, or finds the pool empty, gives back
//     its OLDEST block of points, so new riding keeps the full step and
//     tolerance however long the session: the Map draws newest first and stops
//     at a quad cap, so the oldest riding is what it would leave out anyway.
//     (Thinning the whole trace instead doubled the step for good at every
//     pass, coarsening the laps the map does draw.) When the pool runs dry, the
//     trace holding the most blocks is the one that gives one back, so one long
//     trace cannot starve the others.
// Memory is the pool's fixed arrays plus a small block list per trace; nothing
// is allocated after construction.
//
// HEIGHT. Each point also holds the height of the ground there (the track's,
// at the rider's place along it), so the Map's Relief lifts the line with the
// track it was ridden on. It takes the room the point's padding left (tenths
// of a metre in 16 bits, +-3.2 km), so the pool is no larger for it, and the
// line simplification counts it: a straight over a hill keeps the hill.
//
// SPEED AND LAP DELTA. Each point also holds what the Map's Trace colour can
// show there (TracePool::Colour): the rider's speed and how fast they were
// gaining or losing on the reference lap. Both take the point's last spare
// bits (the stroke flag shares a byte with the delta), and the simplification
// keeps a point where either changes, so a straight the rider accelerates down
// is several pieces, not one of the speed it ended at.
//
// LAPS. dropped() counts the points forgotten from the front, so dropped() +
// i names point i for as long as the trace lives: the Map marks where each lap
// began that way, and copyFrom() keeps a lap (a rider's best) as a trace of
// its own, which the pool's dropping of old riding does not touch while it
// stays small.
//
// A STROKE is a run of points drawn joined. A warp (reset to the track, a
// respawn) starts a new one, so the trace never draws a line across ground
// nobody rode.
// ============================================================================
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

class RideTrace;

class TracePool {
public:
    // Points are kept in blocks of BLOCK with their bounding box, so a view that
    // shows a corner of the ground skips the blocks outside it without reading them.
    static constexpr int BLOCK = 64;
    static constexpr int BLOCKS = 256;          // 16,384 points, ~200 KB
    static constexpr int MAX_TRACES = 160;      // traces that can draw from one pool

    // What a point can be coloured by. speed: km/h / SPEED_UNIT, 0 = unknown.
    // delta: the gap's rate against the reference lap, ms per 1% of the lap /
    // DELTA_UNIT, + losing, - gaining; NO_DELTA = none (no reference, no live gap).
    struct Colour {
        uint8_t speed = 0;
        int8_t delta = NO_DELTA;
    };
    static constexpr float SPEED_UNIT = 2.0f;          // km/h per step (up to 508 km/h)
    static constexpr float DELTA_UNIT = 4.0f;          // ms per 1% of the lap, per step (+-252)
    static constexpr int8_t NO_DELTA = -64;            // outside the stored range
    static constexpr int SPEED_TOLERANCE = 3;          // steps a simplified run may span (6 km/h)
    static constexpr int DELTA_TOLERANCE = 3;          // steps (12 ms per 1%)
    static uint8_t packSpeed(float kmh) {
        if (!std::isfinite(kmh) || kmh <= 0.0f) return 0;
        const float steps = std::round(kmh / SPEED_UNIT);
        return static_cast<uint8_t>(steps < 1.0f ? 1.0f : (steps > 255.0f ? 255.0f : steps));
    }
    static int8_t packDelta(float msPerPercent) {
        if (!std::isfinite(msPerPercent)) return NO_DELTA;
        const float steps = std::round(msPerPercent / DELTA_UNIT);
        return static_cast<int8_t>(steps < -63.0f ? -63.0f : (steps > 63.0f ? 63.0f : steps));
    }

    struct Point {
        float x, y;
        uint8_t strokeStart : 1;   // not joined to the point before it
        uint8_t deltaCode : 7;     // Colour::delta + 64
        uint8_t speed;             // Colour::speed
        int16_t h;                 // ground height, tenths of a metre (heightOf())
        int8_t delta() const { return static_cast<int8_t>(static_cast<int>(deltaCode) - 64); }
        Colour colour() const { return { speed, delta() }; }
        void setColour(const Colour& c) {
            speed = c.speed;
            deltaCode = static_cast<uint8_t>(static_cast<int>(c.delta) + 64) & 0x7F;
        }
    };
    static_assert(sizeof(Point) == 12, "the height and colour ride in the point's padding");
    static constexpr float HEIGHT_UNIT = 0.1f;   // metres per step of Point::h
    static float heightOf(const Point& p) { return static_cast<float>(p.h) * HEIGHT_UNIT; }
    static int16_t packHeight(float metres) {
        if (!std::isfinite(metres)) return 0;
        const float steps = std::round(metres / HEIGHT_UNIT);
        return static_cast<int16_t>(steps < -32768.0f ? -32768.0f : (steps > 32767.0f ? 32767.0f : steps));
    }
    struct Box { float minX, minY, maxX, maxY; };

    TracePool() { reset(); }
    TracePool(const TracePool&) = delete;
    TracePool& operator=(const TracePool&) = delete;

    int freeBlocks() const { return m_free; }
    // Bumped by any change to any trace's points: a cache of drawn quads keys on it.
    unsigned version() const { return m_version; }

private:
    friend class RideTrace;

    void reset() {
        m_free = BLOCKS;
        for (int i = 0; i < BLOCKS; ++i) m_freeList[i] = static_cast<uint16_t>(BLOCKS - 1 - i);
    }
    void attach(RideTrace* t) {
        for (auto& slot : m_traces) {
            if (slot == nullptr) { slot = t; return; }
        }
    }
    void detach(RideTrace* t) {
        for (auto& slot : m_traces) {
            if (slot == t) slot = nullptr;
        }
    }
    // A free block, taking the oldest block of the largest trace when none is
    // free; -1 when even that frees nothing (every trace down to a block).
    inline int alloc();
    void release(int block) { m_freeList[m_free++] = static_cast<uint16_t>(block); }

    std::array<std::array<Point, BLOCK>, BLOCKS> m_points{};
    std::array<Box, BLOCKS> m_boxes{};
    std::array<uint16_t, BLOCKS> m_freeList{};
    int m_free = 0;
    std::array<RideTrace*, MAX_TRACES> m_traces{};
    unsigned m_version = 0;
};

class RideTrace {
public:
    static constexpr int BLOCK = TracePool::BLOCK;
    static constexpr float MIN_STEP = 1.0f;        // m between raw samples taken (default)
    static constexpr float TOLERANCE = 0.3f;       // m the simplified line may stray (default)
    static constexpr float TELEPORT = 25.0f;       // m in one sample = a warp, not riding
    static constexpr int RUN_MAX = 64;             // raw samples kept to check a run against
    static constexpr int MAX_BLOCKS = 64;          // one trace's limit: 4,096 points
    using Point = TracePool::Point;
    using Box = TracePool::Box;

    RideTrace() = default;
    RideTrace(const RideTrace&) = delete;
    RideTrace& operator=(const RideTrace&) = delete;
    ~RideTrace() { if (m_pool) { clear(); m_pool->detach(this); } }

    // Draw points from `pool`, at this step and tolerance (a coarser trace for a
    // zoomed-out view uses larger ones), holding at most maxBlocks blocks.
    void bind(TracePool& pool, float minStep = MIN_STEP, float tolerance = TOLERANCE,
              int maxBlocks = MAX_BLOCKS) {
        if (m_pool) { clear(); m_pool->detach(this); }
        m_pool = &pool;
        m_pool->attach(this);
        m_step = minStep;
        m_tol = tolerance;
        m_maxBlocks = maxBlocks < 1 ? 1 : (maxBlocks > MAX_BLOCKS ? MAX_BLOCKS : maxBlocks);
        clear();
    }

    void clear() {
        if (m_pool) {
            for (int b = 0; b < m_blockCount; ++b) m_pool->release(m_blocks[b]);
            ++m_pool->m_version;
        }
        m_blockCount = 0;
        m_count = 0;
        m_dropped = 0;
        m_runCount = 0;
        m_breakNext = true;
        m_hasHead = false;
    }

    // This trace becomes src's points [from, to) as they are (no simplifying
    // again), the first starting a stroke. It takes no samples after: a copy.
    void copyFrom(const RideTrace& src, int from, int to) {
        clear();
        if (!m_pool) return;
        from = from < 0 ? 0 : from;
        to = to > src.size() ? src.size() : to;
        for (int i = from; i < to; ++i) {
            const Point& p = src[i];
            if (!push(p.x, p.y, p.h, i == from || p.strokeStart, p.colour())) break;
        }
    }

    // The next sample starts a new stroke.
    void breakStroke() { m_breakNext = true; m_runCount = 0; }

    // One position sample, every frame, with the ground's height there (metres)
    // and what the trace can be coloured by. Cheap when the rider has not moved far.
    void add(float x, float y, float height = 0.0f, TracePool::Colour colour = {}) {
        if (!m_pool || !std::isfinite(x) || !std::isfinite(y)) return;
        if (m_hasHead) {
            const float hx = x - m_headX, hy = y - m_headY;
            if (hx * hx + hy * hy > TELEPORT * TELEPORT) breakStroke();
        }
        m_headX = x;
        m_headY = y;
        m_headH = height;
        m_headColour = colour;
        m_hasHead = true;

        if (m_breakNext || m_count == 0) {
            if (push(x, y, TracePool::packHeight(height), true, colour)) m_breakNext = false;
            m_runCount = 0;
            return;
        }
        const Point last = (*this)[m_count - 1];
        const float dx = x - last.x, dy = y - last.y;
        if (dx * dx + dy * dy < m_step * m_step) return;
        const int16_t h = TracePool::packHeight(height);

        // Can the last point move here instead? Only while it is a free point
        // (not a stroke's first), its colour is still this one's, and every raw
        // sample since the point before it stays near the longer line (a long
        // run is checked on every other one).
        if (!last.strokeStart && m_count >= 2 && sameColour(last.colour(), colour)) {   // the run's colour
            const Point anchor = (*this)[m_count - 2];
            if (m_runCount == RUN_MAX) thinRun();
            m_run[m_runCount] = last;
            if (fitsLine(anchor, x, y, h, m_runCount + 1)) {
                ++m_runCount;
                Point& p = at(m_count - 1);
                p.x = x;
                p.y = y;
                p.h = h;   // the colour stays the run's first, so drift cannot creep
                grow(m_count - 1, x, y);
                ++m_pool->m_version;
                return;
            }
        }
        m_runCount = 0;
        push(x, y, h, false, colour);
    }

    int size() const { return m_count; }
    long long dropped() const { return m_dropped; }   // points forgotten from the front (LAPS)
    const Point& operator[](int i) const {
        return m_pool->m_points[m_blocks[i / BLOCK]][i % BLOCK];
    }
    // The bounding box of block b (points b*BLOCK .. b*BLOCK+BLOCK-1, up to size()).
    const Box& box(int b) const { return m_pool->m_boxes[m_blocks[b]]; }
    int blockCount() const { return m_blockCount; }
    // The rider's latest sample, drawn from the last point so the line reaches
    // the rider rather than stopping up to a step short.
    bool head(float& x, float& y, float& height, TracePool::Colour* colour = nullptr) const {
        if (!m_hasHead || m_breakNext) return false;
        x = m_headX;
        y = m_headY;
        height = m_headH;
        if (colour) *colour = m_headColour;
        return true;
    }
    float tolerance() const { return m_tol; }

private:
    friend class TracePool;

    Point& at(int i) { return m_pool->m_points[m_blocks[i / BLOCK]][i % BLOCK]; }

    // False only when no room could be made at all (a trace holding no block
    // while the pool is dry): the sample is dropped.
    static bool sameColour(const TracePool::Colour& a, const TracePool::Colour& b) {
        if ((a.speed == 0) != (b.speed == 0)) return false;
        if ((a.delta == TracePool::NO_DELTA) != (b.delta == TracePool::NO_DELTA)) return false;
        return std::abs(a.speed - b.speed) <= TracePool::SPEED_TOLERANCE
            && std::abs(a.delta - b.delta) <= TracePool::DELTA_TOLERANCE;
    }

    bool push(float x, float y, int16_t h, bool strokeStart, const TracePool::Colour& colour) {
        if (m_count == m_blockCount * BLOCK) {
            if (m_blockCount == m_maxBlocks) dropOldest();
            if (m_count == m_blockCount * BLOCK) {
                // The pool may take THIS trace's oldest block to free one: the
                // count drops with it, so the trace is still full and takes it.
                const int b = m_pool->alloc();
                if (b >= 0) {
                    m_blocks[m_blockCount++] = static_cast<uint16_t>(b);
                } else {
                    dropOldest();   // every trace down to a block: halve its own
                    if (m_count == m_blockCount * BLOCK) return false;
                }
            }
        }
        if (m_count % BLOCK == 0) m_pool->m_boxes[m_blocks[m_count / BLOCK]] = { x, y, x, y };
        Point& p = at(m_count);
        p.x = x;
        p.y = y;
        p.strokeStart = strokeStart ? 1 : 0;
        p.h = h;
        p.setColour(colour);
        ++m_count;
        grow(m_count - 1, x, y);
        ++m_pool->m_version;
        return true;
    }

    void grow(int i, float x, float y) {
        Box& b = m_pool->m_boxes[m_blocks[i / BLOCK]];
        b.minX = std::fmin(b.minX, x); b.minY = std::fmin(b.minY, y);
        b.maxX = std::fmax(b.maxX, x); b.maxY = std::fmax(b.maxY, y);
    }

    // Every raw sample in m_run[0..n) within m_tol of the segment a-b, across
    // the ground and in height (each on its own: the map draws height larger).
    bool fitsLine(const Point& a, float bx, float by, int16_t bh, int n) const {
        const float ax = a.x, ay = a.y;
        const float vx = bx - ax, vy = by - ay;
        const float vh = static_cast<float>(bh - a.h);
        const float tolH = m_tol / TracePool::HEIGHT_UNIT;
        const float len2 = vx * vx + vy * vy;
        if (len2 <= 0.0f) return false;
        const float tol2 = m_tol * m_tol;
        for (int i = 0; i < n; ++i) {
            const float px = m_run[i].x - ax, py = m_run[i].y - ay;
            float t = (px * vx + py * vy) / len2;
            if (t < 0.0f || t > 1.0f) return false;   // the line doubled back
            const float ex = px - vx * t, ey = py - vy * t;
            if (ex * ex + ey * ey > tol2) return false;
            if (std::fabs(static_cast<float>(m_run[i].h - a.h) - vh * t) > tolH) return false;
        }
        return true;
    }

    // A run past RUN_MAX samples keeps every other one, so a long straight stays
    // one piece and each add still checks at most RUN_MAX samples.
    void thinRun() {
        int out = 0;
        for (int i = 1; i < m_runCount; i += 2) m_run[out++] = m_run[i];
        m_runCount = out;
    }

    // Make room by forgetting the oldest riding: the oldest block goes back to
    // the pool, or, for a trace down to one block, its older half goes. The
    // first point left starts a stroke, as nothing before it is kept. Box
    // bounds belong to blocks, so a dropped block moves no point.
    void dropOldest() {
        if (m_blockCount == 0) return;
        if (m_blockCount == 1) {
            const int keep = m_count / 2;
            m_dropped += m_count - keep;
            for (int i = 0; i < keep; ++i) at(i) = (*this)[m_count - keep + i];
            m_count = keep;
            if (m_count > 0) {
                const Point& p = (*this)[0];
                m_pool->m_boxes[m_blocks[0]] = { p.x, p.y, p.x, p.y };
                for (int i = 1; i < m_count; ++i) grow(i, (*this)[i].x, (*this)[i].y);
            }
        } else {
            m_pool->release(m_blocks[0]);
            for (int b = 1; b < m_blockCount; ++b) m_blocks[b - 1] = m_blocks[b];
            --m_blockCount;
            m_count -= BLOCK;
            m_dropped += BLOCK;
        }
        if (m_count > 0) at(0).strokeStart = true;
        m_runCount = 0;
        ++m_pool->m_version;
    }

    TracePool* m_pool = nullptr;
    std::array<uint16_t, MAX_BLOCKS> m_blocks{};
    std::array<Point, RUN_MAX> m_run{};
    int m_blockCount = 0;
    int m_maxBlocks = MAX_BLOCKS;
    int m_count = 0;
    long long m_dropped = 0;
    int m_runCount = 0;
    float m_step = MIN_STEP, m_tol = TOLERANCE;   // as bound; fixed for the trace's life
    bool m_breakNext = true;
    bool m_hasHead = false;
    float m_headX = 0.0f, m_headY = 0.0f, m_headH = 0.0f;
    TracePool::Colour m_headColour;
};

inline int TracePool::alloc() {
    if (m_free == 0) {
        RideTrace* largest = nullptr;
        for (RideTrace* t : m_traces) {
            if (t && t->m_blockCount > 1 && (!largest || t->m_blockCount > largest->m_blockCount)) largest = t;
        }
        if (largest) largest->dropOldest();
    }
    if (m_free == 0) return -1;
    return m_freeList[--m_free];
}

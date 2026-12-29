// ============================================================================
// hud/trace_colour.h
// What colour a piece of the Map's Trace takes under Map > Trace colour
// (MapHud::TraceColour), from what its point holds (TracePool::Colour):
//   - SPEED: slow -> middle -> fast across the speeds the traced riders rode
//     (speedRange(): the 5th to the 95th percentile, so one top-speed blip or a
//     pit crawl does not flatten the rest, never narrower than MIN_SPEED_SPAN,
//     so an even pace reads as the middle colour, not as all slow), in the
//     palette's Negative -> Neutral -> Positive colours. One scale for every
//     traced rider, so their lines compare. A short ride, a handful of points,
//     still gets a scale: no point it knows the speed of is drawn Muted (the
//     1.40 review saw a whole short demo ride in grey under a minimum of 8).
//   - LAP_DELTA: the palette's Muted colour at an even pace, blended toward
//     Positive where the rider was gaining on the reference lap and Negative
//     where losing, full at FULL_DELTA_MS_PER_PERCENT. The square root lifts small swings
//     so they stay visible (as the old track tint did). A fixed scale, not the
//     lap's largest swing: points are coloured as they are ridden, laps apart.
// A point with nothing to show (speed unknown, no reference) takes Muted.
// ColourFollower works out what a rider's next point holds as they ride: the
// speed from the distance covered over the lap timer's clock (so a clocked
// tape replay reads true speeds), the delta from how the gap changed over the
// last stretch of lap.
// Pure (no plugin state): tests/unit/test_trace_colour.cpp.
// ============================================================================
#pragma once

#include "../core/plugin_utils.h"
#include "../core/ride_trace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace TraceColours {

// Gaining or losing this fast (ms per 1% of the lap) is the full colour.
constexpr float FULL_DELTA_MS_PER_PERCENT = 80.0f;

struct Palette {
    unsigned long muted, slow, middle, fast;   // fast = gaining, slow = losing
};

// The narrowest scale, in TracePool::Colour::speed steps (20 km/h).
constexpr int MIN_SPEED_SPAN = 10;

// The 5th and the 95th percentile of the speeds counted in `hist` (by
// TracePool::Colour::speed, 0 = unknown, not counted), widened about its
// middle to MIN_SPEED_SPAN. False with no known speed at all.
inline bool speedRange(const uint32_t (&hist)[256], int& lo, int& hi) {
    uint32_t total = 0;
    for (int i = 1; i < 256; ++i) total += hist[i];
    if (total == 0) return false;
    const uint32_t loAt = total / 20, hiAt = total - total / 20;
    uint32_t seen = 0;
    lo = -1;
    hi = 255;
    for (int i = 1; i < 256; ++i) {
        seen += hist[i];
        if (lo < 0 && seen > loAt) lo = i;
        if (seen >= hiAt) { hi = i; break; }
    }
    if (lo < 0) lo = 1;
    if (hi - lo < MIN_SPEED_SPAN) {
        const int mid2 = lo + hi;   // twice the middle, kept whole
        lo = std::max(1, (mid2 - MIN_SPEED_SPAN) / 2);
        hi = lo + MIN_SPEED_SPAN;
    }
    return true;
}

inline unsigned long bySpeed(uint8_t speed, int lo, int hi, const Palette& p) {
    if (speed == 0 || hi <= lo) return p.muted;
    const float t = std::clamp(static_cast<float>(speed - lo) / static_cast<float>(hi - lo), 0.0f, 1.0f);
    return t < 0.5f ? PluginUtils::mixColor(p.slow, p.middle, t * 2.0f)
                    : PluginUtils::mixColor(p.middle, p.fast, t * 2.0f - 1.0f);
}

inline unsigned long byDelta(int8_t delta, const Palette& p) {
    if (delta == TracePool::NO_DELTA) return p.muted;
    const float r = static_cast<float>(delta) * TracePool::DELTA_UNIT / FULL_DELTA_MS_PER_PERCENT;
    const float w = std::sqrt(std::min(1.0f, std::fabs(r)));
    return PluginUtils::mixColor(p.muted, r > 0.0f ? p.slow : p.fast, w);
}

// One rider's speed and gap rate, sample by sample (one per position batch).
class ColourFollower {
public:
    static constexpr long long MIN_SPEED_MS = 100;      // speed measured over at least this long
    static constexpr long long MAX_SPEED_MS = 2000;     // a longer pause starts again
    static constexpr float MAX_KMH = 400.0f;            // faster = a warp (reset, pit, respawn)
    static constexpr float MIN_RATE_LAP = 0.005f;       // the gap's rate over at least 0.5% of the lap
    static constexpr float MAX_RATE_LAP = 0.05f;        // a longer leap along the lap starts again
    static constexpr float SMOOTH = 0.5f;               // weight of the newest sample

    // x, z: world position; nowMs: the lap timer's clock; trackPos: 0..1 along
    // the lap; gapMs: the gap to the reference now, when `hasGap`.
    TracePool::Colour next(float x, float z, long long nowMs, float trackPos, bool hasGap, int gapMs) {
        followSpeed(x, z, nowMs);
        followGap(trackPos, hasGap, gapMs);
        TracePool::Colour c;
        c.speed = TracePool::packSpeed(m_kmh);
        c.delta = m_haveRate ? TracePool::packDelta(m_rate) : TracePool::NO_DELTA;
        return c;
    }
    void reset() { *this = ColourFollower(); }

private:
    void followSpeed(float x, float z, long long nowMs) {
        const long long dt = nowMs - m_atMs;
        if (m_atMs < 0 || dt < 0 || dt > MAX_SPEED_MS) {
            m_kmh = 0.0f;
        } else if (dt < MIN_SPEED_MS) {
            return;   // too soon to measure: the speed holds
        } else {
            const float dx = x - m_x, dz = z - m_z;
            const float kmh = std::sqrt(dx * dx + dz * dz) / static_cast<float>(dt) * 3600.0f;
            if (kmh > MAX_KMH) m_kmh = 0.0f;
            else m_kmh = m_kmh > 0.0f ? m_kmh + (kmh - m_kmh) * SMOOTH : kmh;
        }
        m_x = x;
        m_z = z;
        m_atMs = nowMs;
    }
    void followGap(float trackPos, bool hasGap, int gapMs) {
        if (!hasGap) {
            m_pos = -1.0f;
            m_haveRate = false;
            return;
        }
        const float dp = trackPos - m_pos;
        if (m_pos < 0.0f || dp > MAX_RATE_LAP || (dp < 0.0f && dp > -0.5f)) {
            m_haveRate = false;   // a first sample, a leap along the lap, or riding back
        } else if (dp <= -0.5f) {
            // Over the line: the new lap's gap starts afresh; the rate carries on.
        } else if (dp < MIN_RATE_LAP) {
            return;
        } else {
            const float rate = static_cast<float>(gapMs - m_gapMs) / (dp * 100.0f);
            m_rate = m_haveRate ? m_rate + (rate - m_rate) * SMOOTH : rate;
            m_haveRate = true;
        }
        m_pos = trackPos;
        m_gapMs = gapMs;
    }

    float m_x = 0.0f, m_z = 0.0f;
    long long m_atMs = -1;
    float m_kmh = 0.0f;
    float m_pos = -1.0f;
    int m_gapMs = 0;
    float m_rate = 0.0f;
    bool m_haveRate = false;
};

}  // namespace TraceColours

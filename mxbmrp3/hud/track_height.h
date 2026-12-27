// ============================================================================
// hud/track_height.h
// The track's height along its centerline, from the heights the game sends with
// the centerline segments (the plugin API's only height data: one value per
// segment, so hills show and a single jump inside a segment does not).
//
// WHICH END A HEIGHT BELONGS TO: the API documents a segment's height as its
// START height, but the value is the height where the segment ENDS, which is
// the next segment's start. Measured on MX Bikes (Forest Raceway Short): every
// value matched the terrain, and riders' recorded bike heights, at the next
// segment's start and missed its own by up to 6 m. So boundary k+1 takes
// segment k's value, and the data start takes the last segment's on a closed
// lap. Not measured on GP Bikes or Kart Racing Pro. Pinned by
// test_track_height.cpp.
//
// Header-only and free of HUD types (plugin_utils.h is pure too), so the unit
// test compiles it as is.
// ============================================================================
#pragma once

#include "../core/plugin_utils.h"

#include <algorithm>
#include <cmath>
#include <vector>

// Height color's shade at the track's highest point; the lowest keeps the
// track's own fill colour. A tint of the palette's Muted colour (the one
// Shaded sides' walls are drawn in), taken away from the fill: lighter over a
// dark fill, darker over a light one (a light theme's). Lighter than the
// walls, so a hilltop does not run into the wall under it, and held short of
// white and of black whatever Muted is, since the outline is drawn in the
// colour at that end and the track would run into it. (Thomas's pick, 26 Dec:
// a lighter Muted over Muted itself, which halved the range of shades on the
// default palette, and over the fixed grey this was.)
constexpr unsigned long trackHeightHighColor(unsigned long fill, unsigned long muted) {
    constexpr float LIGHTEN = 0.55f;   // toward white, over a dark fill
    constexpr float DARKEN = 0.45f;    // of the colour kept, over a light fill
    constexpr unsigned long CEILING = 0xDC, FLOOR = 0x24;
    const bool up = PluginUtils::isColorDark(fill);
    const unsigned long tint = up ? PluginUtils::lightenColor(muted, LIGHTEN) : PluginUtils::darkenColor(muted, DARKEN);
    unsigned long out = 0xFF000000ul;
    for (int shift = 0; shift < 24; shift += 8) {
        unsigned long ch = (tint >> shift) & 0xFF;
        if (up && ch > CEILING) ch = CEILING;
        if (!up && ch < FLOOR) ch = FLOOR;
        out |= ch << shift;
    }
    return out;
}

class TrackHeightProfile {
public:
    // Less height than this between the lowest and highest point reads as a
    // flat track: nothing to colour or lift.
    static constexpr float MIN_RELIEF_METRES = 1.0f;

    void clear() {
        m_meters.clear();
        m_heights.clear();
        m_low = m_high = 0.0f;
        m_closed = false;
    }

    // Seg needs .length and .height. `closed`: the last segment ends where the
    // first starts, so the data start's height is the last segment's value.
    template <class Seg>
    void build(const Seg* segments, int count, bool closed) {
        clear();
        if (segments == nullptr || count <= 0) return;
        m_closed = closed;
        m_meters.reserve(static_cast<size_t>(count) + 1);
        m_heights.reserve(static_cast<size_t>(count) + 1);
        const float first = finiteOrZero(closed ? segments[count - 1].height : segments[0].height);
        m_meters.push_back(0.0f);
        m_heights.push_back(first);
        float meters = 0.0f;
        for (int i = 0; i < count; ++i) {
            const float length = finiteOrZero(segments[i].length);
            meters += length > 0.0f ? length : 0.0f;
            m_meters.push_back(meters);
            m_heights.push_back(finiteOrZero(segments[i].height));
        }
        m_low = *std::min_element(m_heights.begin(), m_heights.end());
        m_high = *std::max_element(m_heights.begin(), m_heights.end());
    }

    bool empty() const { return m_meters.size() < 2; }
    float total() const { return empty() ? 0.0f : m_meters.back(); }
    float low() const { return m_low; }
    float high() const { return m_high; }
    bool hasRelief() const { return m_high - m_low >= MIN_RELIEF_METRES; }

    // Height at `meters` from the data start, straight between the boundaries.
    // Past either end it wraps on a closed lap and holds the end value otherwise.
    float at(float meters) const {
        if (empty()) return 0.0f;
        const float length = m_meters.back();
        if (length <= 0.0f || !std::isfinite(meters)) return m_heights.front();
        if (m_closed) {
            meters = std::fmod(meters, length);
            if (meters < 0.0f) meters += length;
        } else {
            meters = std::clamp(meters, 0.0f, length);
        }
        // First boundary past `meters`; the segment before it holds the point.
        auto it = std::upper_bound(m_meters.begin(), m_meters.end(), meters);
        if (it == m_meters.begin()) return m_heights.front();
        if (it == m_meters.end()) return m_heights.back();
        const size_t hi = static_cast<size_t>(it - m_meters.begin());
        const size_t lo = hi - 1;
        const float span = m_meters[hi] - m_meters[lo];
        if (span <= 0.0f) return m_heights[hi];
        const float t = (meters - m_meters[lo]) / span;
        return m_heights[lo] + (m_heights[hi] - m_heights[lo]) * t;
    }

    // Where a height sits between the track's lowest (0) and highest (1) point;
    // 0 on a flat track.
    float fraction(float height) const {
        if (!hasRelief()) return 0.0f;
        return std::clamp((height - m_low) / (m_high - m_low), 0.0f, 1.0f);
    }

private:
    static float finiteOrZero(float v) { return std::isfinite(v) ? v : 0.0f; }

    std::vector<float> m_meters;    // boundary k: metres from the data start
    std::vector<float> m_heights;   // boundary k: height there
    float m_low = 0.0f;
    float m_high = 0.0f;
    bool m_closed = false;
};

// The height a rider's Trace point takes: the track's at the rider's place
// along it, as the rider's marker stands, but without the jumps that place
// makes off the centreline. The game reports the place along the track as the
// nearest centreline point, so a rider off it (behind the start gate, in the
// field between two parts of the track) can have it leap hundreds of metres
// without moving, and the track's height leaps with it. Measured on the
// owner's race tapes (5 and 12 Nov): 63 such leaps in 3.1 million samples,
// most at the start gate, up to 729 m along and 9.6 m of height while the
// rider moved 0.1 m. A Trace keeps every point, so each leap would stay on
// the map as a spike.
//
// A leap is a change along the track much larger than the ground covered. At
// one, the height carries on from where it was (an offset over the track's),
// and the offset then fades with the riding, to about a third every
// FADE_METRES, so the line meets the track again without a step. Pinned by test_track_height.cpp.
class TrackHeightFollower {
public:
    static constexpr float LEAP_SLACK_METRES = 10.0f;   // along-track change past what was ridden
    static constexpr float FADE_METRES = 20.0f;         // riding that fades an offset to ~1/3
    static constexpr float WARP_METRES = 25.0f;         // one sample this far is a reset: start afresh

    void reset() { m_has = false; m_offset = 0.0f; }

    // One sample: ground position (x, y), metres along the track, the track's
    // height there, and the track's length (along wraps on a lap).
    float next(float x, float y, float along, float trackHeight, float trackLength) {
        if (m_has) {
            const float moved = std::hypot(x - m_x, y - m_y);
            float leap = std::fabs(along - m_along);
            if (trackLength > 0.0f) leap = std::min(leap, std::fabs(trackLength - leap));   // across the S/F line
            if (!(moved <= WARP_METRES)) {
                m_offset = 0.0f;
            } else if (leap > 2.0f * moved + LEAP_SLACK_METRES) {
                m_offset = m_height - trackHeight;
            } else {
                m_offset *= std::max(0.0f, 1.0f - moved / FADE_METRES);
            }
        }
        m_has = true;
        m_x = x;
        m_y = y;
        m_along = along;
        m_height = trackHeight + m_offset;
        return m_height;
    }

private:
    bool m_has = false;
    float m_x = 0.0f, m_y = 0.0f, m_along = 0.0f, m_height = 0.0f;
    float m_offset = 0.0f;
};

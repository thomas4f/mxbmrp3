// ============================================================================
// core/live_gap_engine.h
// Real-time gaps between any two riders - the pure timing core.
//
// WHAT THIS IS. Every rider leaves a trail: when they were last at each point
// of the lap. The gap between two riders is then read the way a stopwatch at
// the trackside would read it: how long after the rider ahead did the rider
// behind reach the spot the rider behind is at now. That is the live gap the
// Standings, the decks, the Dash and the overlay show between the game's
// official classification updates.
//
// WHY EVERY RIDER HAS A TRAIL, and not the leader alone (as before). The gap
// the player reads most is to the riders around them. From the leader's trail
// alone that is a difference of two readings taken at two places, the leader
// has no reading at all (so the leader's own row never went live from the
// player's side), and a rider who passes the leader on track has none until
// the game makes the pass official.
//
// WHY THE TRAIL HOLDS POSITIONS, and not just a time per slot. The old store
// kept one time per 1% of the lap, overwritten on every sample while the
// leader was in the slot: the time they LEFT it. A rider entering the slot was
// compared with that, so gaps read short by up to a slot (0.35-0.53 s on
// average over three recorded races) and sawed back as the rider moved
// through it, and two riders in one slot had no gap. Here a slot keeps the
// FIRST sample taken in it, position and time, and a pass time is
// interpolated between two neighbouring samples (or the last one and where
// the rider is now), so it is good to a few hundredths wherever both are.
//
// WHY NO LAP COUNTS. The game's lap count and the wrap of trackPos at the
// line do not move together (the first crossing after a gate start is not
// counted at all), so a store keyed by lap showed a whole lap as the gap for
// a few frames at the line. Two riders on the same lap are either "B behind A
// by x" or "B ahead of A by y", and x + y is a lap: the caller says which one
// it expects (`hintMs`, from the official gaps) and the nearer one is the gap.
//
// WHAT A TRAIL FORGETS. Going back (a crash, a reset to a marker) drops the
// points between where the rider is and where they were: they are no longer
// the rider's latest pass there. A jump ahead in one step (a reset, the pits)
// drops the points jumped over. A hole of more than BREAK_MS in the samples,
// or a clock running back (a new session), starts the trail over.
//
// PERFORMANCE CONTRACT. sample() runs once per rider on every
// RaceTrackPosition batch (about one a frame) and writes at most a slot or
// two; gapBehind() is two interpolations. Nothing here allocates: a Track is
// a fixed array, owned by the caller (PluginData, one per rider).
//
// Pinned by tests/unit/test_live_gap_engine.cpp; the wiring (which riders
// have a live gap at all, penalties, the Standings notification) is
// plugin_data_livegaps.cpp, pinned by tests/integration/tests/livegaps_test.cpp
// and gap_truth_test.cpp.
// ============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>

namespace LiveGap {

    // Half a percent of a lap per timing point, about half a second: a pass
    // time is interpolated across at most one of them. Finer costs memory per
    // rider (8 bytes a point) and buys nothing the samples do not already have.
    constexpr size_t NUM_TIMING_POINTS = 200;
    // A rider not sampled for this long has no live gap (a batch often misses
    // one to four riders for a frame or two: that is not stale)
    constexpr int FRESH_MS = 500;
    // A hole in a rider's samples longer than this is not bridged
    constexpr int BREAK_MS = 2000;
    // This far ahead in one step, within JUMP_MS, is not riding (as
    // RiderTrackState::TELEPORT_THRESHOLD)
    constexpr float JUMP = 0.05f;
    constexpr int JUMP_MS = 500;

    struct TimingPoint {
        int time = 0;       // ms, counting up
        float pos = -1.0f;  // where in the lap the sample was taken; <0 = none
    };

    // One rider's trail
    struct Track {
        std::array<TimingPoint, NUM_TIMING_POINTS> points{};
        float pos = 0.0f;   // the latest sample
        int time = 0;
        bool seen = false;
    };

    // Maps a game-supplied trackPos float onto [0, NUM_TIMING_POINTS-1].
    // tests/asan/memory_safety_fuzz.cpp fuzzes THIS function over adversarial
    // floats (NaN/Inf/huge/negative) and uses the result to index a real timing
    // array under ASan - the whole safety of the points[idx] write rests on
    // this clamp holding for every float.
    inline int positionIndex(float trackPos) {
        if (!(trackPos > 0.0f)) return 0;   // negative, zero, NaN
        const float scaled = trackPos * static_cast<float>(NUM_TIMING_POINTS);
        // Compared as floats first: a huge or infinite value cast to int is undefined
        if (!(scaled < static_cast<float>(NUM_TIMING_POINTS))) return static_cast<int>(NUM_TIMING_POINTS) - 1;
        return static_cast<int>(scaled);
    }

    // The way round the lap from `from` to `to`, [0, 1)
    inline float ahead(float from, float to) {
        const float d = to - from;
        return d < 0.0f ? d + 1.0f : d;
    }

    inline void restart(Track& t) {
        t = Track{};
    }

    // Take a rider's position at `now` (ms, counting up).
    inline void sample(Track& t, float trackPos, int now) {
        if (!std::isfinite(trackPos)) return;
        static constexpr int N = static_cast<int>(NUM_TIMING_POINTS);
        const float pos = std::max(0.0f, std::min(trackPos, 0.999999f));
        const int idx = positionIndex(pos);
        if (t.seen && (now < t.time || now - t.time > BREAK_MS)) restart(t);
        if (!t.seen) {
            t.points[static_cast<size_t>(idx)] = TimingPoint{ now, pos };
            t.pos = pos;
            t.time = now;
            t.seen = true;
            return;
        }

        const int from = positionIndex(t.pos);
        float moved = pos - t.pos;
        if (moved < -0.5f) moved += 1.0f;
        else if (moved > 0.5f) moved -= 1.0f;
        if (moved < 0.0f) {
            // Went back: what lies from here up to where the rider was is no
            // longer their latest pass
            for (int k = idx;; k = (k + 1) % N) {
                TimingPoint& p = t.points[static_cast<size_t>(k)];
                if (k != idx || p.pos > pos) p.pos = -1.0f;
                if (k == from) break;
            }
        } else if (idx != from) {
            const bool jumped = moved > JUMP && now - t.time < JUMP_MS;
            for (int k = (from + 1) % N; k != idx; k = (k + 1) % N) {
                TimingPoint& p = t.points[static_cast<size_t>(k)];
                if (jumped) {
                    p.pos = -1.0f;
                    continue;
                }
                // Stepped over a whole slot (a rider missing from a few
                // batches): its point is where the step crossed into it
                const float edge = static_cast<float>(k) / static_cast<float>(N);
                const float part = ahead(t.pos, edge) / moved;
                p.pos = edge;
                p.time = t.time + static_cast<int>(static_cast<float>(now - t.time) * std::min(part, 1.0f));
            }
            t.points[static_cast<size_t>(idx)].pos = -1.0f;   // entered: the first sample here is this one
        }
        TimingPoint& here = t.points[static_cast<size_t>(idx)];
        if (here.pos < 0.0f) here = TimingPoint{ now, pos };
        t.pos = pos;
        t.time = now;
    }

    // When the rider was last at `pos`. False when the trail does not say:
    // never there, not there since going back or jumping, or about to come
    // round to it again (the pass a lap ago is being written over).
    inline bool passTime(const Track& t, float pos, int* time) {
        if (!t.seen || !std::isfinite(pos)) return false;
        static constexpr int N = static_cast<int>(NUM_TIMING_POINTS);
        const float at = std::max(0.0f, std::min(pos, 0.999999f));
        const int k = positionIndex(at);
        const int current = positionIndex(t.pos);
        const TimingPoint& here = t.points[static_cast<size_t>(k)];
        if (here.pos < 0.0f) return false;

        TimingPoint lo, hi;
        if (here.pos <= at) {
            lo = here;
            if (k == current) {
                if (t.pos < at) return false;   // not there yet this time round
                hi = TimingPoint{ t.time, t.pos };
            } else {
                hi = t.points[static_cast<size_t>((k + 1) % N)];
            }
        } else {
            lo = t.points[static_cast<size_t>((k + N - 1) % N)];
            hi = here;
        }
        if (lo.pos < 0.0f || hi.pos < 0.0f || hi.time < lo.time) return false;
        const float span = ahead(lo.pos, hi.pos);
        // Neighbours only: anything wider is two passes, not one
        if (span > 2.5f / static_cast<float>(N)) return false;
        const float part = ahead(lo.pos, at);
        if (span <= 0.0f || part >= span) {
            *time = hi.time;
            return true;
        }
        *time = lo.time + static_cast<int>(static_cast<float>(hi.time - lo.time) * (part / span));
        return true;
    }

    inline bool fresh(const Track& t, int now) {
        return t.seen && now >= t.time && now - t.time <= FRESH_MS;
    }

    // How far rider `b` is behind rider `a` on the track right now, in ms;
    // negative when ahead. The two are taken to be within a lap of each other
    // and `hintMs` says roughly where (the official gap between them): of
    // "behind by x" and "ahead by y" the nearer one is the answer. With only
    // one of the two on the trails it is taken when no further than half of
    // `lapMs` from the hint (lapMs <= 0: no lap known yet, taken as it is).
    // False when either rider is stale or the trails do not meet.
    inline bool gapBehind(const Track& a, const Track& b, int now, int hintMs, int lapMs, int* gapMs) {
        if (!fresh(a, now) || !fresh(b, now)) return false;
        int at = 0;
        const bool hasBehind = passTime(a, b.pos, &at);
        const int behind = b.time - at;
        const bool hasAhead = passTime(b, a.pos, &at);
        const int inFront = at - a.time;
        if (!hasBehind && !hasAhead) return false;
        int pick;
        if (hasBehind && hasAhead) {
            pick = std::abs(behind - hintMs) <= std::abs(inFront - hintMs) ? behind : inFront;
        } else {
            pick = hasBehind ? behind : inFront;
            if (lapMs > 0 && std::abs(pick - hintMs) > lapMs / 2) return false;
        }
        *gapMs = pick;
        return true;
    }

}  // namespace LiveGap

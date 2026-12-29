// ============================================================================
// core/lap_delta_profile.h
// The display rider's gap to a reference lap, sampled across the lap: what the
// Delta Trace HUD (hud/delta_trace_hud.h) plots.
//
// Read-only over PluginData's PbGapTracker. Two laps: the lap in progress, as
// far as it has been ridden (while the gap is live, or up to a reset that put the
// rider ahead - drawn, with no live gap after it), and the lap last completed
// (PbGapTracker::lastLapGaps). The new lap draws over the old one like a sweep:
// ahead of the rider, past a short gap, the previous lap is still there to
// compare with; in the pits, or anywhere the gap is not live, all of it is.
// ============================================================================
#pragma once

#include "pb_gap_tracker.h"

#include <algorithm>
#include <cmath>

struct LapDeltaProfile {
    // Every STEP-th tracker slot: 201 points across the lap.
    static constexpr int STEP = 5;
    static constexpr int POINTS = PbGapTracker::NUM_POINTS / STEP + 1;

    // Kept clear ahead of the rider so the sweep reads as one: 3% of the lap.
    static constexpr int OVERWRITE_GAP = 6;

    // The lap in progress, every point it has sampled.
    float gapMs[POINTS] = {};
    bool has[POINTS] = {};
    int last = -1;           // highest point sampled, -1 = nothing
    // The lap last completed, shown from prevFrom on.
    float prevGapMs[POINTS] = {};
    bool prevHas[POINTS] = {};
    int prevFrom = 0;        // first point of it to show: past the furthest point and the gap
    bool anyPrev = false;
    int maxAbsMs = 0;        // largest |gap| sampled, either lap
    bool live = false;       // the gap is live (else only the previous lap shows)
    bool current = false;    // the lap in progress is drawn: live, or abandoned by a reset ahead

    // Refill from the tracker against `ref`; returns whether anything is shown.
    bool sample(PbGapTracker::Ref ref);

    // Track position (0..1, S/F-relative) of a point.
    static float pointPos(int p) { return static_cast<float>(p * STEP) / PbGapTracker::NUM_POINTS; }
};

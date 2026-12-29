// ============================================================================
// core/test_hooks_lap_delta.cpp
// The MXBMRP3_Test_* exports for the lap delta displays: the Map Trace's
// colours (its mode, reference and how its quads lean) and the Delta Trace HUD
// (points plotted, the previous lap, quad winding, the rider's marker and the
// peak markers).
//
// SPLIT OUT OF core/test_hooks.cpp, which is at its file budget.
// Same rules as its parent: the whole file is gated on MXBMRP3_TEST_BUILD and
// mxbmrp3/CMakeLists.txt removes it from every shipping target's source list,
// so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "color_config.h"
#include "hud_manager.h"
#include "plugin_constants.h"
#include "../hud/delta_trace_hud.h"
#include "../hud/map_hud.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

// The Map Trace's colours: the trace quads leaning toward Positive (gaining,
// or fast) and Negative (losing, or slow) against Muted, and how many distinct
// colours they use.
extern long long g_mapWorldRibbonBuilds;   // map_hud_track.cpp

int MXBMRP3_Test_MapTraceTonesImpl(int* positive, int* negative, int* distinct) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    const ColorConfig& cc = ColorConfig::getInstance();
    const unsigned long muted = cc.getColor(ColorSlot::MUTED);
    const unsigned long pos = cc.getColor(ColorSlot::POSITIVE);
    const unsigned long neg = cc.getColor(ColorSlot::NEGATIVE);
    auto dist = [](unsigned long a, unsigned long b) {
        int d = 0;
        for (int sh = 0; sh < 24; sh += 8) d += std::abs(static_cast<int>((a >> sh) & 0xFF) - static_cast<int>((b >> sh) & 0xFF));
        return d;
    };
    std::vector<unsigned long> seen;
    int p = 0, n = 0;
    for (const auto& q : map.m_traceQuads) {
        const unsigned long c = q.m_ulColor & 0x00FFFFFFul;   // the fade is in the alpha
        const int dp = dist(c, pos), dn = dist(c, neg), dm = dist(c, muted);
        if (dp < dm && dp < dn) ++p;
        else if (dn < dm && dn < dp) ++n;
        if (std::find(seen.begin(), seen.end(), c) == seen.end()) seen.push_back(c);
    }
    if (positive) *positive = p;
    if (negative) *negative = n;
    if (distinct) *distinct = static_cast<int>(seen.size());
    return static_cast<int>(map.m_traceQuads.size());
}

// A traced rider's laps: how many lap starts the Map has seen, and the own
// best it holds (ms); returns the points of that best lap's copy, -1 = no slot.
int MXBMRP3_Test_MapTraceLapsImpl(int raceNum, int* lapsSeen, int* bestMs) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    for (int k = 0; k < map.m_traceActiveCount; ++k) {
        const MapHud::TraceSlot& slot = map.m_traceSlots[static_cast<size_t>(map.m_traceActive[static_cast<size_t>(k)])];
        if (slot.raceNum != raceNum) continue;
        if (lapsSeen) *lapsSeen = slot.lapsSeen;
        if (bestMs) *bestMs = slot.bestMs;
        return slot.best.size();
    }
    return -1;
}

// Map > Trace color, Laps and Gap reference as held (the reference as stored),
// for the save/load pin in map_trace_colour_test.
void MXBMRP3_Test_MapTraceSettingsImpl(int* colour, int* laps, int* reference) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (colour) *colour = static_cast<int>(map.getTraceColour());
    if (laps) *laps = static_cast<int>(map.getTraceLaps());
    if (reference) *reference = HudDefaults::storeReference(map.m_referenceDefault, map.m_reference);
}

extern "C" {

// Map > Trace colour (0 Rider, 1 Speed, 2 Lap delta) and Map > Gap reference
// as stored (HudDefaults::storeReference: REFERENCE_FOLLOW = Default).
__declspec(dllexport) void MXBMRP3_Test_MapSetTraceColour(int colour) {
    HudManager::getInstance().getMapHud().setTraceColour(static_cast<MapHud::TraceColour>(colour));
}
__declspec(dllexport) void MXBMRP3_Test_MapSetReference(int ref) {
    bool followDefault = true;
    PbGapTracker::Ref r = PbGapTracker::Ref::SESSION_PB;
    HudDefaults::loadReference(ref, &followDefault, &r);
    HudManager::getInstance().getMapHud().setGapReference(followDefault, r);
}
// The trace quads of the last rebuild, and how they lean (see the Impl above).
__declspec(dllexport) int MXBMRP3_Test_MapTraceLaps(int raceNum, int* lapsSeen, int* bestMs) {
    return MXBMRP3_Test_MapTraceLapsImpl(raceNum, lapsSeen, bestMs);
}
__declspec(dllexport) void MXBMRP3_Test_MapTraceSettings(int* colour, int* laps, int* reference) {
    MXBMRP3_Test_MapTraceSettingsImpl(colour, laps, reference);
}
// Map > Laps (0 All, 1 Latest, 2 Best).
__declspec(dllexport) void MXBMRP3_Test_MapSetTraceLaps(int laps) {
    HudManager::getInstance().getMapHud().setTraceLaps(static_cast<MapHud::TraceLaps>(laps));
}
__declspec(dllexport) int MXBMRP3_Test_MapTraceTones(int* positive, int* negative, int* distinct) {
    return MXBMRP3_Test_MapTraceTonesImpl(positive, negative, distinct);
}
// How many times the Map has re-walked its world ribbon (map_trace_colour_test).
__declspec(dllexport) long long MXBMRP3_Test_MapWorldRibbonBuilds() {
    return g_mapWorldRibbonBuilds;
}
// The Delta Trace's plotted points at its last rebuild (delta_trace_test).
__declspec(dllexport) int MXBMRP3_Test_DeltaTracePoints() {
    return HudManager::getInstance().getDeltaTraceHud().plottedPoints();
}
// The previous lap's points drawn ahead of the rider, and how many of the HUD's
// quads are wound against the game's order (it culls those; the companion
// window does not, so only this sees them).
// Also whether the rider's marker is drawn, its centre x (the last quad), and
// how many rebuilds the HUD has done (a marker move in place is not one).
__declspec(dllexport) void MXBMRP3_Test_DeltaTraceShape(int* previousPoints, int* reversedQuads, int* marker,
                                                        float* markerX, int* rebuilds) {
    const DeltaTraceHud& hud = HudManager::getInstance().getDeltaTraceHud();
    if (previousPoints) *previousPoints = hud.previousPoints();
    if (rebuilds) *rebuilds = hud.rebuildCount();
    if (marker) *marker = hud.markerShown() ? 1 : 0;
    if (markerX) {
        const auto& quads = hud.getQuads();
        *markerX = (hud.markerShown() && !quads.empty())
            ? (quads.back().m_aafPos[0][0] + quads.back().m_aafPos[2][0]) * 0.5f : -1.0f;
    }
    if (reversedQuads) {
        int reversed = 0;
        for (const SPluginQuad_t& q : hud.getQuads()) {
            // Shoelace sum; the game's order (TL, BL, BR, TR with y down) is negative.
            float area = 0.0f;
            for (int i = 0; i < 4; ++i) {
                const int j = (i + 1) % 4;
                area += q.m_aafPos[i][0] * q.m_aafPos[j][1] - q.m_aafPos[j][0] * q.m_aafPos[i][1];
            }
            if (area > 1e-9f) ++reversed;
        }
        *reversedQuads = reversed;
    }
}

// The Delta Trace's peak markers (delta_trace_test): switch them on or off,
// then how many the last rebuild drew and the gap at each (0 = that side has none).
__declspec(dllexport) void MXBMRP3_Test_DeltaTraceSetPeaks(int on) {
    HudManager::getInstance().getDeltaTraceHud().setShowPeaks(on != 0);
}
__declspec(dllexport) int MXBMRP3_Test_DeltaTracePeaks(int* aheadMs, int* behindMs) {
    const DeltaTraceHud& hud = HudManager::getInstance().getDeltaTraceHud();
    if (aheadMs) *aheadMs = hud.peakAheadMs();
    if (behindMs) *behindMs = hud.peakBehindMs();
    return hud.peaksShown();
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD

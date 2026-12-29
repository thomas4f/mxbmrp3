// ============================================================================
// core/test_hooks_map_view.cpp
// The MXBMRP3_Test_* exports for the Map's views (map_view_test): set the
// View, and read back the track ribbon - how many quads are faded, how many
// sit outside the map's clip rect, and how wide the ribbon is in the map's top
// and bottom thirds (the tilt makes the far track narrower). Also the angle
// the rotated Map and the Radar turn by (core/travel_heading.h). And the Trace
// (map_hud_trace.cpp): switch it, and read what it drew. And Height (colour,
// relief, shaded sides): switch them, and read what the ribbon did.
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "hud_manager.h"
#include "plugin_constants.h"
#include "plugin_data.h"
#include "tracked_riders_manager.h"
#include "../hud/map_hud.h"
#include "../hud/radar_hud.h"

#include <algorithm>
#include <cmath>
#include <vector>

// The ribbon cache's quads, against the clip rect of the last rebuild. A quad
// is faded when its opacity is below the most opaque ribbon quad's; outside
// when its centre lies past the clip rect (by more than float noise). width[0]
// and width[1] are the mean quad width (corner 0 to corner 3, across the
// ribbon) in the top and bottom thirds of the clip rect.
int MXBMRP3_Test_MapViewQuadsImpl(float* clip, int* faded, int* outside, float* width) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    const float cl = map.m_fadeClip[0], ct = map.m_fadeClip[1];
    const float cr = map.m_fadeClip[2], cb = map.m_fadeClip[3];
    if (clip) { clip[0] = cl; clip[1] = ct; clip[2] = cr; clip[3] = cb; }
    unsigned long maxA = 0;
    for (const auto& q : map.m_ribbonQuads) maxA = std::max(maxA, (q.m_ulColor >> 24) & 0xFF);
    constexpr float EPS = 1e-4f;
    const float third = (cb - ct) / 3.0f;
    int f = 0, o = 0, n[2] = { 0, 0 };
    double w[2] = { 0.0, 0.0 };
    for (const auto& q : map.m_ribbonQuads) {
        if (((q.m_ulColor >> 24) & 0xFF) < maxA) ++f;
        float mx = 0.0f, my = 0.0f;
        for (int c = 0; c < 4; ++c) { mx += q.m_aafPos[c][0] * 0.25f; my += q.m_aafPos[c][1] * 0.25f; }
        if (mx < cl - EPS || mx > cr + EPS || my < ct - EPS || my > cb + EPS) ++o;
        const int band = my < ct + third ? 0 : (my > cb - third ? 1 : -1);
        if (band >= 0) {
            const float dx = (q.m_aafPos[0][0] - q.m_aafPos[3][0]) * PluginConstants::UI_ASPECT_RATIO;
            const float dy = q.m_aafPos[0][1] - q.m_aafPos[3][1];
            w[band] += std::sqrt(dx * dx + dy * dy);
            ++n[band];
        }
    }
    if (faded) *faded = f;
    if (outside) *outside = o;
    if (width) {
        width[0] = n[0] ? static_cast<float>(w[0] / n[0]) : 0.0f;
        width[1] = n[1] ? static_cast<float>(w[1] / n[1]) : 0.0f;
    }
    return static_cast<int>(map.m_ribbonQuads.size());
}

// What the Map would rotate by on its next rebuild, and the Radar's forward
// (degrees, compass-style): the direction of travel, not the chassis yaw.
float MXBMRP3_Test_MapRotationAngleImpl() {
    return HudManager::getInstance().getMapHud().calculateRotationAngle();
}
float MXBMRP3_Test_RadarHeadingImpl() {
    const RadarHud& radar = HudManager::getInstance().getRadarHud();
    return radar.findPlayerFrame(PluginData::getInstance().getDisplayRaceNum()).headingDeg;
}

// The Trace (map_hud_trace.cpp) since the last call: rebuilds that drew it,
// those that rebuilt its quads (the rest copied the cache), quads drawn, points
// walked, microseconds spent. Returns the points of every traced rider's (fine)
// trace together. Resets the sums.
extern long long g_mapTraceQuads, g_mapTracePoints, g_mapTraceDraws, g_mapTraceBuilds;
extern double g_mapTraceUs;
int MXBMRP3_Test_MapTraceStatsImpl(long long* draws, long long* builds, long long* quads,
                                   long long* points, double* us) {
    if (draws) *draws = g_mapTraceDraws;
    if (builds) *builds = g_mapTraceBuilds;
    if (quads) *quads = g_mapTraceQuads;
    if (points) *points = g_mapTracePoints;
    if (us) *us = g_mapTraceUs;
    g_mapTraceDraws = g_mapTraceBuilds = g_mapTraceQuads = g_mapTracePoints = 0;
    g_mapTraceUs = 0.0;
    const MapHud& map = HudManager::getInstance().getMapHud();
    int total = 0;
    for (int k = 0; k < map.m_traceActiveCount; ++k) {
        total += map.m_traceSlots[static_cast<size_t>(map.m_traceActive[static_cast<size_t>(k)])].fine.size();
    }
    return total;
}

extern int g_mapTraceDrawn[8192];
extern int g_mapTraceDrawnCount;

// Riders whose line is DRAWN in the current mode (the Player records in every mode).
int MXBMRP3_Test_MapTracedRidersImpl() {
    const MapHud& map = HudManager::getInstance().getMapHud();
    int n = 0;
    for (int k = 0; k < map.m_traceActiveCount; ++k) {
        if (map.traceShows(map.m_traceSlots[static_cast<size_t>(map.m_traceActive[static_cast<size_t>(k)])])) ++n;
    }
    return n;
}

// Height: the track's lowest and highest point, the mean screen y of the cached
// ribbon's fill quads (0 with none; the edge cut keeps the ribbon's extent the
// same whatever Relief does, the mean moves),
// how many of the cached quads are Shaded sides' walls and how many
// different colours the fill is drawn in (alpha apart: the edge fade changes it).
int MXBMRP3_Test_MapHeightStatsImpl(float* low, float* high, float* meanY, int* sideQuads, int* fillColors) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (low) *low = map.m_heights.low();
    if (high) *high = map.m_heights.high();
    if (meanY) {
        double sum = 0.0;
        size_t n = 0;
        for (size_t i = map.m_ribbonOutlineQuads; i < map.m_ribbonQuads.size(); ++i) {
            for (int c = 0; c < 4; ++c, ++n) sum += map.m_ribbonQuads[i].m_aafPos[c][1];
        }
        *meanY = n ? static_cast<float>(sum / static_cast<double>(n)) : 0.0f;
    }
    if (sideQuads) *sideQuads = map.m_reliefSideQuads;
    if (fillColors) {
        std::vector<unsigned long> seen;
        for (size_t i = map.m_ribbonOutlineQuads; i < map.m_ribbonQuads.size(); ++i) {
            const unsigned long rgb = map.m_ribbonQuads[i].m_ulColor & 0x00FFFFFFul;
            if (std::find(seen.begin(), seen.end(), rgb) == seen.end()) seen.push_back(rgb);
        }
        *fillColors = static_cast<int>(seen.size());
    }
    return map.m_heights.hasRelief() ? 1 : 0;
}

// How far up the screen (negative: y runs down) a point at the map's centre
// moves when lifted by `lift` map half-heights, on a map tilted `degrees`.
float MXBMRP3_Test_MapLiftYImpl(int degrees, float lift) {
    MapHud& map = HudManager::getInstance().getMapHud();
    const int was = map.m_tiltMode;
    map.setTiltMode(degrees);
    const float cx = map.m_fBaseMapWidth * map.m_fScale * 0.5f, cy = map.m_fBaseMapHeight * map.m_fScale * 0.5f;
    float flatX = cx, flatY = cy, liftedX = cx, liftedY = cy;
    map.tiltPoint(flatX, flatY);
    map.tiltPoint(liftedX, liftedY, lift);
    map.setTiltMode(was);
    return liftedY - flatY;
}

// Where the last rebuild drew rider `raceNum` (screen y) and the track height
// it stood them on. 0 when that rider was not drawn.
int MXBMRP3_Test_MapReliefRiderImpl(int raceNum, float* y, float* height) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    for (int i = 0; i < map.m_testRiderCount; ++i) {
        if (map.m_testRiders[i].raceNum != raceNum) continue;
        if (y) *y = map.m_testRiders[i].y;
        if (height) *height = map.m_testRiders[i].height;
        return 1;
    }
    return 0;
}

// Where the last rebuild drew the ghost (screen x, y) and its colour, and where
// it drew the display rider. 0 when no ghost was drawn.
int MXBMRP3_Test_MapGhostImpl(float* x, float* y, float* riderX, float* riderY, unsigned long* color) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (!map.m_testGhostDrawn) return 0;
    if (x) *x = map.m_testGhostX;
    if (y) *y = map.m_testGhostY;
    if (color) *color = map.m_testGhostColor;
    const int displayRaceNum = PluginData::getInstance().getDisplayRaceNum();
    for (int i = 0; i < map.m_testRiderCount; ++i) {
        if (map.m_testRiders[i].raceNum != displayRaceNum) continue;
        if (riderX) *riderX = map.m_testRiders[i].x;
        if (riderY) *riderY = map.m_testRiders[i].y;
    }
    return 1;
}

// The track height the last rebuild stood the ghost on, and its turn along the
// track on screen (cos, sin; a directional icon is drawn turned by it). 0 when
// no ghost was drawn.
int MXBMRP3_Test_MapGhostPoseImpl(float* height, float* cosYaw, float* sinYaw) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (!map.m_testGhostDrawn) return 0;
    if (height) *height = map.m_testGhostHeight;
    if (cosYaw) *cosYaw = map.m_testGhostCos;
    if (sinYaw) *sinYaw = map.m_testGhostSin;
    return 1;
}

// The "this way" trail of the last rebuild: whether it is on (the hint's own
// state), how many chevrons were drawn, their colour, and how many quads were
// drawn after them (renderRiders draws the trail first: these are the riders),
// the anchor it starts from, in centre-line metres (-1 with none), and the
// nearest and farthest chevron drawn, in metres along the track past it,
// then the run they move along (aheadM holds 3: where they sit depends on
// the clock, so bound them by the run, not a number).
int MXBMRP3_Test_MapTrackWayImpl(int* chevrons, unsigned long* color, int* iconsAfter, float* anchorM,
                                 float* aheadM) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (aheadM) for (int i = 0; i < 3; ++i) aheadM[i] = map.m_testTrackWayAheadM[i];
    if (anchorM) *anchorM = map.m_trackWay.hasAnchor() ? map.m_trackWay.anchorM() : -1.0f;
    if (chevrons) *chevrons = map.m_testTrackWayChevrons;
    if (color) *color = map.m_testTrackWayColor;
    if (iconsAfter) {
        const size_t total = map.getQuads().size();
        *iconsAfter = (map.m_testTrackWayChevrons > 0 && total >= map.m_testTrackWayEnd)
                    ? static_cast<int>(total - map.m_testTrackWayEnd) : 0;
    }
    return map.m_trackWay.active() ? 1 : 0;
}

// The crash marks the last rebuild drew: how many (the return), the first
// max/2 screen centres into xy, their colour, their size over the rider
// marker's, how many quads were drawn after them (the riders on top), and
// where the display rider was drawn (riderXY holds 2).
int MXBMRP3_Test_MapCrashMarksImpl(float* xy, int max, unsigned long* color, float* size, int* quadsAfter,
                                   float* riderXY) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    const int n = std::min(map.m_testCrashMarks, 4);
    for (int i = 0; i < n * 2 && i < max; ++i) xy[i] = map.m_testCrashMarkXY[i];
    if (color) *color = map.m_testCrashMarkColor;
    if (size) *size = map.m_testCrashMarkSize;
    if (quadsAfter) {
        const size_t total = map.getQuads().size();
        *quadsAfter = (map.m_testCrashMarks > 0 && total >= map.m_testCrashMarkEnd)
                    ? static_cast<int>(total - map.m_testCrashMarkEnd) : 0;
    }
    const int displayRaceNum = PluginData::getInstance().getDisplayRaceNum();
    for (int i = 0; riderXY && i < map.m_testRiderCount; ++i) {
        if (map.m_testRiders[i].raceNum != displayRaceNum) continue;
        riderXY[0] = map.m_testRiders[i].x;
        riderXY[1] = map.m_testRiders[i].y;
    }
    return map.m_testCrashMarks;
}

// The same for the start/finish marker's centre.
int MXBMRP3_Test_MapReliefSfImpl(float* y, float* height) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (!map.m_testSfDrawn) return 0;
    if (y) *y = map.m_testSfY;
    if (height) *height = map.m_testSfHeight;
    return 1;
}

// The mean screen y of the fill quads drawn in *rgb (alpha apart) and how many
// there are. With *rgb 0 on entry it picks the lightest fill colour and writes
// it back, so a second frame can ask for the same stretch of track: with
// Height color on, a quad's shade names its height.
int MXBMRP3_Test_MapFillYImpl(unsigned long* rgb, float* y) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (!rgb) return 0;
    unsigned long want = *rgb & 0x00FFFFFFul;
    if (want == 0) {
        unsigned long best = 0;
        for (size_t i = map.m_ribbonOutlineQuads; i < map.m_ribbonQuads.size(); ++i) {
            const unsigned long c = map.m_ribbonQuads[i].m_ulColor & 0x00FFFFFFul;
            if ((c & 0xFF) > (best & 0xFF)) best = c;
        }
        want = best;
        *rgb = best;
    }
    double sum = 0.0;
    int n = 0;
    for (size_t i = map.m_ribbonOutlineQuads; i < map.m_ribbonQuads.size(); ++i) {
        const SPluginQuad_t& q = map.m_ribbonQuads[i];
        if ((q.m_ulColor & 0x00FFFFFFul) != want) continue;
        for (int c = 0; c < 4; ++c) sum += q.m_aafPos[c][1] * 0.25;
        ++n;
    }
    if (y) *y = n ? static_cast<float>(sum / n) : 0.0f;
    return n;
}

// Shaded sides' walls with a corner outside the map's clip rect. *footCut: the
// walls the last ribbon build dropped for their foot alone, the top being on
// the map - the case a scene has to contain for the count to mean anything.
int MXBMRP3_Test_MapWallsOutsideImpl(int* footCut) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (footCut) *footCut = map.m_reliefSidesFootCut;
    constexpr float EPS = 1e-4f;
    int outside = 0;
    const size_t walls = std::min(static_cast<size_t>(map.m_reliefSideQuads), map.m_ribbonQuads.size());
    for (size_t i = 0; i < walls; ++i) {
        const SPluginQuad_t& q = map.m_ribbonQuads[i];
        for (int c = 0; c < 4; ++c) {
            const float x = q.m_aafPos[c][0], y = q.m_aafPos[c][1];
            if (x < map.m_fadeClip[0] - EPS || x > map.m_fadeClip[2] + EPS ||
                y < map.m_fadeClip[1] - EPS || y > map.m_fadeClip[3] + EPS) {
                ++outside;
                break;
            }
        }
    }
    return outside;
}

// The Trace's cached pieces whose middle lies on none of the ribbon's cached
// quads: a line ridden on the track but drawn beside it. *pieces: how many
// there are in all. *headPieces / *headOff: the same for the riders' last
// stretches (newest point to the rider), which are drawn apart from the cache.
extern int g_mapTraceHeadFirst;
extern int g_mapTraceHeadCount;
int MXBMRP3_Test_MapTraceOffRibbonImpl(int* pieces, int* headPieces, int* headOff) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    if (pieces) *pieces = static_cast<int>(map.m_traceQuads.size());
    auto inside = [](const SPluginQuad_t& q, float x, float y) {
        bool pos = false, neg = false;
        for (int c = 0; c < 4; ++c) {
            const int d = (c + 1) % 4;
            const float cross = (q.m_aafPos[d][0] - q.m_aafPos[c][0]) * (y - q.m_aafPos[c][1])
                              - (q.m_aafPos[d][1] - q.m_aafPos[c][1]) * (x - q.m_aafPos[c][0]);
            if (cross > 0.0f) pos = true;
            if (cross < 0.0f) neg = true;
        }
        return !(pos && neg);
    };
    auto offRibbon = [&](const SPluginQuad_t& t) {
        float x = 0.0f, y = 0.0f;
        for (int c = 0; c < 4; ++c) { x += t.m_aafPos[c][0] * 0.25f; y += t.m_aafPos[c][1] * 0.25f; }
        for (const SPluginQuad_t& r : map.m_ribbonQuads) {
            if (inside(r, x, y)) return false;
        }
        return true;
    };
    int off = 0;
    for (const SPluginQuad_t& t : map.m_traceQuads) {
        if (offRibbon(t)) ++off;
    }
    const auto& quads = map.getQuads();
    int heads = 0, headsOff = 0;
    for (int i = 0; i < g_mapTraceHeadCount; ++i) {
        const size_t at = static_cast<size_t>(g_mapTraceHeadFirst + i);
        if (at >= quads.size()) break;
        ++heads;
        if (offRibbon(quads[at])) ++headsOff;
    }
    if (headPieces) *headPieces = heads;
    if (headOff) *headOff = headsOff;
    return off;
}

// One traced rider's fine trace heights: the lowest and highest kept point
// and the latest sample's (the line's head). Returns its point count, -1 when
// the rider has no trace slot.
int MXBMRP3_Test_MapTraceHeightsImpl(int raceNum, float* low, float* high, float* head) {
    const MapHud& map = HudManager::getInstance().getMapHud();
    for (int k = 0; k < map.m_traceActiveCount; ++k) {
        const auto& slot = map.m_traceSlots[static_cast<size_t>(map.m_traceActive[static_cast<size_t>(k)])];
        if (slot.raceNum != raceNum) continue;
        const RideTrace& t = slot.fine;
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < t.size(); ++i) {
            lo = std::min(lo, TracePool::heightOf(t[i]));
            hi = std::max(hi, TracePool::heightOf(t[i]));
        }
        float hx = 0.0f, hy = 0.0f, hh = 0.0f;
        t.head(hx, hy, hh);
        if (low) *low = lo;
        if (high) *high = hi;
        if (head) *head = hh;
        return t.size();
    }
    return -1;
}

extern "C" {

__declspec(dllexport) int MXBMRP3_Test_MapTraceStats(long long* draws, long long* builds, long long* quads,
                                                     long long* points, double* us) {
    return MXBMRP3_Test_MapTraceStatsImpl(draws, builds, quads, points, us);
}
__declspec(dllexport) int MXBMRP3_Test_MapTraceHeights(int raceNum, float* low, float* high, float* head) {
    return MXBMRP3_Test_MapTraceHeightsImpl(raceNum, low, high, head);
}
__declspec(dllexport) float MXBMRP3_Test_MapRotationAngle() { return MXBMRP3_Test_MapRotationAngleImpl(); }
__declspec(dllexport) float MXBMRP3_Test_RadarHeading() { return MXBMRP3_Test_RadarHeadingImpl(); }

// The Map's tilt in degrees (0 flat).
__declspec(dllexport) void MXBMRP3_Test_MapSetTilt(int degrees) {
    HudManager::getInstance().getMapHud().setTilt(degrees);
}
// Map > Trace (MapHud::TraceMode: 0 Off, 1 Player, 2 Tracked, 3 Player + Tracked).
__declspec(dllexport) void MXBMRP3_Test_MapSetTrace(int mode) {
    if (mode < 0 || mode >= static_cast<int>(MapHud::TraceMode::COUNT)) return;
    HudManager::getInstance().getMapHud().setTraceMode(static_cast<MapHud::TraceMode>(mode));
}
// Recolour a tracked rider (MXBMRP3_Test_TrackRider tracks one), as the Riders tab does.
__declspec(dllexport) void MXBMRP3_Test_SetTrackedRiderColor(const char* name, unsigned long color) {
    TrackedRidersManager::getInstance().setTrackedRiderColor(name ? name : "", color);
}
// Take a rider off the tracked list, as the Riders tab does.
__declspec(dllexport) int MXBMRP3_Test_UntrackRider(const char* name) {
    return TrackedRidersManager::getInstance().removeTrackedRider(name ? name : "") ? 1 : 0;
}
// The Map's quads of the last frame drawn in this colour (alpha ignored).
__declspec(dllexport) int MXBMRP3_Test_MapQuadsOfColor(unsigned long color) {
    int n = 0;
    for (const SPluginQuad_t& q : HudManager::getInstance().getMapHud().getQuads()) {
        if ((q.m_ulColor & 0x00FFFFFFul) == (color & 0x00FFFFFFul)) ++n;
    }
    return n;
}
// The trace points that ended a drawn piece at the last rebuild of the trace's
// quads (up to max into out). Returns how many.
__declspec(dllexport) int MXBMRP3_Test_MapTraceDrawn(int* out, int max) {
    const int n = std::min(g_mapTraceDrawnCount, max);
    for (int i = 0; i < n; ++i) out[i] = g_mapTraceDrawn[i];
    return n;
}
// How many riders the Trace follows now.
__declspec(dllexport) int MXBMRP3_Test_MapTracedRiders() {
    return MXBMRP3_Test_MapTracedRidersImpl();
}
// Map > Height color, Relief, Shaded sides (0 off, 1 on each).
__declspec(dllexport) void MXBMRP3_Test_MapSetHeight(int color, int relief, int sides) {
    MapHud& map = HudManager::getInstance().getMapHud();
    map.setHeightColor(color != 0);
    map.setRelief(relief != 0);
    map.setReliefSides(sides != 0);
}
// Returns 1 when the track has height to show (see the Impl above).
__declspec(dllexport) int MXBMRP3_Test_MapHeightStats(float* low, float* high, float* meanY, int* sideQuads, int* fillColors) {
    return MXBMRP3_Test_MapHeightStatsImpl(low, high, meanY, sideQuads, fillColors);
}
__declspec(dllexport) float MXBMRP3_Test_MapLiftY(int degrees, float lift) {
    return MXBMRP3_Test_MapLiftYImpl(degrees, lift);
}
__declspec(dllexport) int MXBMRP3_Test_MapReliefRider(int raceNum, float* y, float* height) {
    return MXBMRP3_Test_MapReliefRiderImpl(raceNum, y, height);
}
__declspec(dllexport) int MXBMRP3_Test_MapGhost(float* x, float* y, float* riderX, float* riderY,
                                               unsigned long* color) {
    return MXBMRP3_Test_MapGhostImpl(x, y, riderX, riderY, color);
}
__declspec(dllexport) int MXBMRP3_Test_MapGhostPose(float* height, float* cosYaw, float* sinYaw) {
    return MXBMRP3_Test_MapGhostPoseImpl(height, cosYaw, sinYaw);
}
__declspec(dllexport) int MXBMRP3_Test_MapTrackWay(int* chevrons, unsigned long* color, int* iconsAfter,
                                                   float* anchorM, float* aheadM) {
    return MXBMRP3_Test_MapTrackWayImpl(chevrons, color, iconsAfter, anchorM, aheadM);
}
// Map > Track markers (0 off, 1 on).
__declspec(dllexport) void MXBMRP3_Test_MapSetTrackMarkers(int on) {
    HudManager::getInstance().getMapHud().setShowTrackMarkers(on != 0);
}
__declspec(dllexport) int MXBMRP3_Test_MapCrashMarks(float* xy, int max, unsigned long* color, float* size,
                                                    int* quadsAfter, float* riderXY) {
    return MXBMRP3_Test_MapCrashMarksImpl(xy, max, color, size, quadsAfter, riderXY);
}
// Map's INI-only crashMarks (0 off, 1 on).
__declspec(dllexport) void MXBMRP3_Test_MapSetCrashMarks(int on) {
    HudManager::getInstance().getMapHud().setShowCrashMarks(on != 0);
}
__declspec(dllexport) void MXBMRP3_Test_MapSetGhost(int on) {
    HudManager::getInstance().getMapHud().setShowGhost(on != 0);
}
__declspec(dllexport) int MXBMRP3_Test_MapReliefSf(float* y, float* height) {
    return MXBMRP3_Test_MapReliefSfImpl(y, height);
}
__declspec(dllexport) int MXBMRP3_Test_MapFillY(unsigned long* rgb, float* y) {
    return MXBMRP3_Test_MapFillYImpl(rgb, y);
}
__declspec(dllexport) int MXBMRP3_Test_MapWallsOutside(int* footCut) {
    return MXBMRP3_Test_MapWallsOutsideImpl(footCut);
}
__declspec(dllexport) int MXBMRP3_Test_MapTraceOffRibbon(int* pieces, int* headPieces, int* headOff) {
    return MXBMRP3_Test_MapTraceOffRibbonImpl(pieces, headPieces, headOff);
}
// Map > Adaptive range (0 off, 1 on).
__declspec(dllexport) void MXBMRP3_Test_MapSetAdaptiveRange(int on) {
    HudManager::getInstance().getMapHud().setAdaptiveRange(on != 0);
}
__declspec(dllexport) int MXBMRP3_Test_MapViewQuads(float* clip, int* faded, int* outside, float* width) {
    return MXBMRP3_Test_MapViewQuadsImpl(clip, faded, outside, width);
}
// How many of the Map's quads are wound against the game's order. The game culls
// those and our renderers draw them, so only this sees a piece go missing in game
// (the marker arrows did, once). Shoelace sum; the game's order (TL, BL, BR, TR
// with y down) is negative, a triangle's repeated corner adds nothing.
__declspec(dllexport) int MXBMRP3_Test_MapReversedQuads() {
    int reversed = 0;
    for (const SPluginQuad_t& q : HudManager::getInstance().getMapHud().getQuads()) {
        float area = 0.0f;
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            area += q.m_aafPos[i][0] * q.m_aafPos[j][1] - q.m_aafPos[j][0] * q.m_aafPos[i][1];
        }
        if (area > 1e-9f) ++reversed;
    }
    return reversed;
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD

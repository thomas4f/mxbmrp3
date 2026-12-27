// ============================================================================
// mxbmrp3/hud/map_hud_track.cpp
// Track ribbon + start/direction/race/segment marker rendering
// (extracted verbatim from map_hud.cpp; no behavior change)
// ============================================================================

#include "map_hud.h"
#include "map_hud_internal.h"
#include "../core/plugin_data.h"
#include "../core/plugin_manager.h"
#include "../core/plugin_constants.h"
#include "../core/plugin_utils.h"
#include "../core/color_config.h"
#include "../core/ui_config.h"
#include "../core/asset_manager.h"
#include "../core/tracked_riders_manager.h"
#include "../diagnostics/logger.h"
#include <cmath>
#include <algorithm>
#include <unordered_map>

#if defined(MXBMRP3_TEST_BUILD)
// map_render_test draws the same frame with the straight runs off, to pin that
// they change the quad count and nothing else (MXBMRP3_Test_MapStraightRuns).
bool g_mapStraightRunsOff = false;
#endif

using namespace PluginConstants;
using namespace PluginConstants::Math;

using namespace map_hud_detail;

#if defined(MXBMRP3_TEST_BUILD)
// World-ribbon rebuilds (the arc walk), read by MXBMRP3_Test_MapWorldRibbonBuilds:
// the outline and fill passes must share one key, or each rebuild walks twice.
long long g_mapWorldRibbonBuilds = 0;
#endif

// The world ribbon for this rebuild's view: resolves the detail settings to a
// sample spacing and (re)builds m_worldRibbon when its inputs changed. Every
// pass over the ribbon in one rebuild (walls, outline, fill) calls it with the
// same lapDelta, so only the first can rebuild.
void MapHud::prepareWorldRibbon(bool lapDelta) {
    // Resolve detail scale/adaptive/baseline to ribbon subdivision spacing
    // (meters per quad). Quad density scales linearly with the 20-200% detail
    // scale (200% emits ~10x the quads of 20%), anchored by the INI-only
    // baseline multiplier.
    //
    // Adaptive ON: density is a target step in NORMALIZED SCREEN units.
    //   m_fTrackScale converts world meters to normalized screen units and is
    //   already zoom-aware (overridden in zoom mode), so this normalizes quad
    //   count across track lengths AND zoom levels: a long/windy track gets the
    //   same on-screen density — and roughly the same quad count — as a short
    //   one. 100% at baseline 1.0 == the old AUTO preset (0.002 ≈ 3-4 px
    //   between quads at 1080p).
    // Adaptive OFF: fixed meters-per-quad, predictable in world units. 100%
    //   = 2.0m; 200% = 1.0m (the old HIGH), 60% ≈ 3.3m (≈ old LOW 4.0m).
    //   Zoom mode reduces the spacing proportionally so close zoom stays smooth.
    const float density = m_fDetailScale * m_fDetailBaseline;
    float lodSpacing;
    if (m_bAdaptiveDetail) {
        constexpr float BASE_NORM_STEP = 0.002f;   // 100%, baseline 1.0
        lodSpacing = (BASE_NORM_STEP / density) / std::max(m_fTrackScale, 1e-6f);
    } else {
        constexpr float BASE_METERS = 2.0f;        // 100%, baseline 1.0
        lodSpacing = BASE_METERS / density;
        if (m_bZoomEnabled) {
            lodSpacing = lodSpacing * (m_fZoomDistance / MAX_ZOOM_DISTANCE);
        }
    }
    // Clamp so degenerate scales / extreme scale+baseline combinations don't
    // produce absurd values (0.25m floor ~= 4 quads per meter ceiling).
    lodSpacing = std::clamp(lodSpacing, 0.25f, 64.0f);
    // Subdivision floor: adaptive allows tiny segments to collapse to 1 quad
    // (they're sub-pixel anyway). Fixed mode keeps min=3 for consistency.
    const int curveMinSteps = m_bAdaptiveDetail ? 1 : 3;

    // (Re)build the view-independent world-space centerline for this LOD. This is
    // the expensive arc walk; it's cached across the per-frame rebuilds that
    // rotate/zoom trigger (see WorldRibbonPoint in the header) so those modes only
    // pay the cheap transform below, not a full re-tessellation.
    // Height (colour or relief) changes along a straight too, so it subdivides
    // them as the lap delta does. Both passes ask with the same value.
    const bool heightDetail = heightColorDraws() || m_reliefScale != 0.0f;
    ensureWorldRibbon(lodSpacing, curveMinSteps, lapDelta, heightDetail);
}

void MapHud::renderTrack(const RotationCache& rotation, unsigned long trackColor, float widthMultiplier,
                         float clipLeft, float clipTop, float clipRight, float clipBottom,
                         bool lapDelta, bool tint) {
    if (m_trackSegments.empty()) {
        return;
    }


    // Calculate base track width from track dimensions
    float trackWidth = m_maxX - m_minX;
    float trackHeight = m_maxY - m_minY;
    float baseWidthMeters = std::min(trackWidth, trackHeight) * TRACK_WIDTH_BASE_RATIO;
    // Apply user scale and clamp to reasonable bounds (1m - 30m)
    float effectiveWidthMeters = std::clamp(baseWidthMeters * m_fTrackWidthScale, 1.0f, 30.0f);

    // Track half-width in world coordinates (ribbon edge offset from centerline)
    float halfWidth = effectiveWidthMeters * 0.5f * widthMultiplier;

    // --- Spatial culling setup ---
    // Expand bounds by track width + some margin to ensure we don't clip visible track
    float cullMinX, cullMinY, cullMaxX, cullMaxY;
    viewCullRect(rotation, effectiveWidthMeters * 2.0f, cullMinX, cullMinY, cullMaxX, cullMaxY);

    // (Re)build the view-independent world-space centerline for this LOD.
    prepareWorldRibbon(lapDelta);
    // Zoomed, the outline fades out a little ahead of the fill (the square of
    // its fade), so it does not show through the fading fill as a lighter band.
    const bool outlinePass = widthMultiplier > 1.0f;

    // Lambda to check if a point is within culling bounds
    auto isPointInBounds = [&](float x, float y) -> bool {
        return x >= cullMinX && x <= cullMaxX && y >= cullMinY && y <= cullMaxY;
    };

    // Lambda to check if a point is inside the clip region
    auto isPointInClip = [&](float x, float y) -> bool {
        return x >= clipLeft && x <= clipRight && y >= clipTop && y <= clipBottom;
    };

    // Lambda to check if quad centerline is inside clip region
    // Using centerline (not vertices) ensures outline and track clip at same position
    auto isQuadCenterlineInside = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) -> bool {
        // Centerline points: midpoint of each edge pair (left-right)
        // Quad vertices: 0=prevLeft, 1=currLeft, 2=currRight, 3=prevRight
        float prevCenterX = (x0 + x3) * 0.5f;
        float prevCenterY = (y0 + y3) * 0.5f;
        float currCenterX = (x1 + x2) * 0.5f;
        float currCenterY = (y1 + y2) * 0.5f;
        return isPointInClip(prevCenterX, prevCenterY) && isPointInClip(currCenterX, currCenterY);
    };

    // Transform the cached world centerline into screen-space ribbon quads. The
    // per-frame work is: world-space cull (cheap bounds test) -> apply the pass
    // half-width to the cached unit perpendicular -> worldToScreen + HUD offset ->
    // clip -> emit. The world cull + clip reproduce the previous behavior exactly:
    // a point outside the (world) cull bounds breaks ribbon continuity (as the old
    // per-segment cull did), and a quad whose centerline falls outside the (screen)
    // clip rect is skipped while continuity is preserved (as createRibbonQuad did).
    float prevLeftX = 0.0f, prevLeftY = 0.0f, prevRightX = 0.0f, prevRightY = 0.0f;
    bool hasPrevPoint = false;

    // LAP DELTA: each quad takes the rate at its two ends, averaged, and blends
    // the fill toward green (gaining) or red (losing) by it. The ribbon's samples
    // are a few meters apart and the rate is interpolated between profile points,
    // so the colour fades along the track rather than stepping.
    const bool tintByDelta = lapDelta && tint;
    const unsigned long gainColor = tintByDelta ? this->getColor(ColorSlot::POSITIVE) : 0;
    const unsigned long lossColor = tintByDelta ? this->getColor(ColorSlot::NEGATIVE) : 0;
    float prevRate = 0.0f;
    bool prevHasRate = false;
    // HEIGHT COLOUR: the fill shades from the track colour at the lowest point
    // to trackHeightHighColor at the highest, a quad taking the height at its two
    // ends, averaged. Lap delta does not tint while it is on (lapDeltaDraws).
    const bool tintByHeight = tint && heightColorDraws();
    const unsigned long highColor = tintByHeight ? trackHeightHighColor(trackColor, this->getColor(ColorSlot::MUTED)) : 0;
    float prevHeight = 0.0f;
    // STRAIGHT RUNS: the ribbon samples a straight every lodSpacing meters (the
    // zoom's clipping and the lap delta's per-quad colour need the cuts), so a
    // run of whole, same-coloured quads along one straight is one rectangle
    // drawn in pieces. It is drawn as that one rectangle instead: the quad is
    // stretched to the new edge rather than a new one emitted. On a straight
    // every sample carries the bit-identical perpendicular (the walk emits them
    // with one heading), which is what marks the run; a cut or faded part, a
    // colour change or a cull break ends it. The engine pays per quad.
    size_t runQuad = SIZE_MAX;            // m_quads index of the run's quad, if it ends at the previous point
    float runUpx = 0.0f, runUpy = 0.0f;  // the run's perpendicular
    float prevUpx = 0.0f, prevUpy = 0.0f;
    for (const auto& p : m_worldRibbon) {
        // World-space cull: outside bounds breaks the ribbon (matches the old
        // per-segment cull; anything culled here maps outside the clip rect anyway).
        if (!isPointInBounds(p.cx, p.cy)) {
            hasPrevPoint = false;
            runQuad = SIZE_MAX;
            continue;
        }

        // Edge points = centerline +/- unit perpendicular * half-width (per pass).
        float leftX = p.cx + p.upx * halfWidth;
        float leftY = p.cy + p.upy * halfWidth;
        float rightX = p.cx - p.upx * halfWidth;
        float rightY = p.cy - p.upy * halfWidth;

        float screenLeftX, screenLeftY, screenRightX, screenRightY;
        worldToScreenAt(leftX, leftY, p.h, screenLeftX, screenLeftY, rotation);
        worldToScreenAt(rightX, rightY, p.h, screenRightX, screenRightY, rotation);
        screenLeftX += m_fContentDX;  screenLeftY += m_fContentDY;
        screenRightX += m_fContentDX; screenRightY += m_fContentDY;
        applyOffset(screenLeftX, screenLeftY);
        applyOffset(screenRightX, screenRightY);

        float curRate = 0.0f;
        const bool curHasRate = tintByDelta && m_deltaRate.at(p.pos, curRate);

        if (hasPrevPoint) {
            // The quad's colour: the track's, or blended by the lap delta.
            unsigned long color = trackColor;
            if (tintByHeight) {
                color = PluginUtils::mixColor(trackColor, highColor,
                                              m_heights.fraction((prevHeight + p.h) * 0.5f));
            }
            if (prevHasRate || curHasRate) {
                const float r = (prevHasRate && curHasRate) ? (prevRate + curRate) * 0.5f
                              : (curHasRate ? curRate : prevRate);
                color = PluginUtils::mixColor(color, r > 0.0f ? lossColor : gainColor,
                                              LapDeltaRate::weight(r));
            }
            // A whole quad continuing the run's straight in its colour stretches the
            // run's quad instead of adding one (see STRAIGHT RUNS above).
            const bool onStraight = p.upx == prevUpx && p.upy == prevUpy;
            const size_t quadsBefore = m_quads.size();
            bool extended = false, whole = false;
            // The part of the quad from ta to tb along it (0 = previous edge, 1 =
            // current), counter-clockwise to match the engine.
            auto emitPart = [&](float ta, float tb, unsigned long c) {
                bool runs = true;
#if defined(MXBMRP3_TEST_BUILD)
                runs = !g_mapStraightRunsOff;
#endif
                if (runs && ta == 0.0f && tb == 1.0f && onStraight && runQuad == quadsBefore - 1 &&
                    runQuad < m_quads.size() && m_quads[runQuad].m_ulColor == c &&
                    p.upx == runUpx && p.upy == runUpy) {
                    SPluginQuad_t& run = m_quads[runQuad];
                    run.m_aafPos[1][0] = screenLeftX;  run.m_aafPos[1][1] = screenLeftY;
                    run.m_aafPos[2][0] = screenRightX; run.m_aafPos[2][1] = screenRightY;
                    extended = true;
                    return;
                }
                whole = ta == 0.0f && tb == 1.0f;
                SPluginQuad_t quad;
                quad.m_aafPos[0][0] = prevLeftX + (screenLeftX - prevLeftX) * ta;
                quad.m_aafPos[0][1] = prevLeftY + (screenLeftY - prevLeftY) * ta;
                quad.m_aafPos[1][0] = prevLeftX + (screenLeftX - prevLeftX) * tb;
                quad.m_aafPos[1][1] = prevLeftY + (screenLeftY - prevLeftY) * tb;
                quad.m_aafPos[2][0] = prevRightX + (screenRightX - prevRightX) * tb;
                quad.m_aafPos[2][1] = prevRightY + (screenRightY - prevRightY) * tb;
                quad.m_aafPos[3][0] = prevRightX + (screenRightX - prevRightX) * ta;
                quad.m_aafPos[3][1] = prevRightY + (screenRightY - prevRightY) * ta;
                quad.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;
                quad.m_ulColor = c;
                m_quads.push_back(quad);
            };
            if (m_fadeEdges) {
                // Zoomed: cut the quad where its centreline crosses the clip rect,
                // and fade it by how close it is to the edge - in slices where the
                // fade changes along it, so the fade has no visible steps.
                const float pcx = (prevLeftX + prevRightX) * 0.5f, pcy = (prevLeftY + prevRightY) * 0.5f;
                const float ccx = (screenLeftX + screenRightX) * 0.5f, ccy = (screenLeftY + screenRightY) * 0.5f;
                float t0, t1;
                if (clipSegment(pcx, pcy, ccx, ccy, clipLeft, clipTop, clipRight, clipBottom, t0, t1)) {
                    auto fadeAt = [&](float tt) {
                        const float f = edgeFade(pcx + (ccx - pcx) * tt, pcy + (ccy - pcy) * tt);
                        return outlinePass ? f * f : f;
                    };
                    const float f0 = fadeAt(t0), f1 = fadeAt(t1);
                    constexpr float FADE_STEP = 0.08f;   // the most the fade changes within one slice
                    const int slices = std::clamp(static_cast<int>(std::fabs(f1 - f0) / FADE_STEP) + 1, 1, 8);
                    float ta = t0, fa = f0;
                    for (int s = 1; s <= slices; ++s) {
                        const float tb = s == slices ? t1 : t0 + (t1 - t0) * static_cast<float>(s) / static_cast<float>(slices);
                        const float fb = s == slices ? f1 : fadeAt(tb);
                        const float fade = 0.5f * (fa + fb);
                        if (fade > 0.0f) emitPart(ta, tb, fadeAlpha(color, fade));
                        ta = tb;
                        fa = fb;
                    }
                }
            } else if (isQuadCenterlineInside(prevLeftX, prevLeftY, screenLeftX, screenLeftY,
                                              screenRightX, screenRightY, prevRightX, prevRightY)) {
                emitPart(0.0f, 1.0f, color);
            }
            // The run goes on from here only through a whole straight quad: one
            // that extended it, or a lone whole one that can start one.
            if (!extended) {
                const bool starts = onStraight && whole && m_quads.size() == quadsBefore + 1;
                runQuad = starts ? quadsBefore : SIZE_MAX;
                runUpx = p.upx; runUpy = p.upy;
            }
        }
        prevRate = curRate;
        prevHasRate = curHasRate;
        prevHeight = p.h;
        prevUpx = p.upx; prevUpy = p.upy;

        // Continuity is preserved even when the quad was clipped (matches old behavior).
        prevLeftX = screenLeftX; prevLeftY = screenLeftY;
        prevRightX = screenRightX; prevRightY = screenRightY;
        hasPrevPoint = true;
    }
}

// Build the view-independent world-space ribbon centerline (center + unit
// perpendicular per sample) for the current track at the given LOD. This is the
// arc-walk half of the old renderTrack loop, lifted out and cached: it emits the
// SAME sequence of sample points the old loop generated (same subdivision, same
// exact advanceAlongArc positions, same per-point heading), but unconditionally
// (no view cull, no screen conversion) so the result depends only on the track
// shape and LOD. renderTrack() then culls + transforms these per frame.
void MapHud::ensureWorldRibbon(float lodSpacing, int curveMinSteps, bool lapDelta, bool height) {
    WorldRibbonKey key;
    key.adaptiveDetail = m_bAdaptiveDetail;   // scale/baseline are folded into lodSpacing
    key.zoomEnabled = m_bZoomEnabled;
    key.lapDelta = lapDelta;   // resolved (a reference to tint by), not the setting
    key.height = height;       // resolved too: something of Height draws on this track
    key.lodSpacing = lodSpacing;
    if (m_worldRibbonValid && key == m_worldRibbonKey) {
        return;  // Same track + LOD: reuse (the win in rotate/zoom)
    }
#if defined(MXBMRP3_TEST_BUILD)
    ++g_mapWorldRibbonBuilds;
#endif

    m_worldRibbon.clear();
    // The off-track pointer's hysteresis holds a ribbon INDEX, and an index means
    // nothing once the ribbon is re-tessellated at a different LOD -- it would pin
    // the arrow to whatever now happens to sit at that position. Dropped here, at
    // the one place the ribbon is rebuilt.
    m_pointerLastValid = false;
    if (m_trackSegments.empty()) {
        m_worldRibbonKey = key;
        m_worldRibbonValid = true;
        return;
    }
    m_worldRibbon.reserve(m_trackSegments.size() * 4);

    // Emit one centerline sample: store position + UNIT perpendicular (half-width is
    // applied per-frame per pass in renderTrack, so it isn't baked in here).
    // DEDUPE: the per-segment loops emit each segment joint twice (end of segment
    // k == start of segment k+1) — a degenerate zero-area quad per boundary that
    // the game still pays per-quad overhead for. Skip a sample identical to the
    // previous one (the perpendicular is continuous across a joint, so keeping
    // the first is exact).
    // `meters` is the distance along the centerline from the data start, stored
    // as an S/F-relative track position.
    float totalLength = 0.0f;
    for (const auto& s : m_trackSegments) totalLength += s.length;
    const float sfOffset = (m_sfMeters > 0.0f) ? m_sfMeters : 0.0f;
    auto emit = [&](float cx, float cy, float headingDeg, float meters) {
        if (!m_worldRibbon.empty()) {
            const auto& last = m_worldRibbon.back();
            if (last.cx == cx && last.cy == cy) return;
        }
        float perpRad = (headingDeg + 90.0f) * DEG_TO_RAD;
        float pos = 0.0f;
        if (totalLength > 0.0f) {
            pos = std::fmod(meters - sfOffset, totalLength);
            if (pos < 0.0f) pos += totalLength;
            pos /= totalLength;
        }
        m_worldRibbon.push_back({ cx, cy, std::sin(perpRad), std::cos(perpRad), pos, m_heights.at(meters) });
    };

    float currentX = m_trackSegments[0].startX;
    float currentY = m_trackSegments[0].startY;
    float currentAngle = m_trackSegments[0].angle;

    // SHORT-SEGMENT MERGE: a segment shorter than the sample spacing doesn't
    // deserve samples of its own — it only advances the walk (exact geometry;
    // the next emitted sample lands where it should). Without this, the ribbon
    // floors at ~2 samples per segment, so on segment-DENSE tracks (real tracks
    // carry 100-200+ segments, many of them tiny) the low end of the detail
    // dial stopped doing anything: 20% through 160% all emitted the same count.
    // `carry` accumulates the skipped length so a RUN of short segments still
    // gets a sample roughly every lodSpacing meters, not zero forever.
    float carry = 0.0f;
    float walked = 0.0f;   // meters from the data start to this segment's start
    for (const auto& segment : m_trackSegments) {
        float startX = currentX;
        float startY = currentY;
        const float startMeters = walked;
        walked += segment.length;

        if (segment.length + carry < lodSpacing) {
            // Too short for its own samples: advance exactly, emit nothing.
            float radius = (segment.type == TrackSegmentType::STRAIGHT) ? 0.0f : segment.radius;
            advanceAlongArc(currentX, currentY, currentAngle, radius, segment.length);
            carry += segment.length;
            continue;
        }
        carry = 0.0f;

        if (segment.type == TrackSegmentType::STRAIGHT) {
            float angleRad = currentAngle * DEG_TO_RAD;
            float dx = std::sin(angleRad) * segment.length;
            float dy = std::cos(angleRad) * segment.length;

            // 1 quad when not zoomed (optimal); subdivide with LOD when zoomed for
            // clean clipping at close range, and with the lap delta on, whose
            // colour is one per quad. Perpendicular is constant on a straight.
            int numSteps = 1;
            if (m_bZoomEnabled || key.lapDelta || key.height) {
                numSteps = std::max(1, static_cast<int>(segment.length / lodSpacing));
            }
            for (int i = 0; i <= numSteps; ++i) {
                float t = static_cast<float>(i) / numSteps;
                emit(startX + dx * t, startY + dy * t, currentAngle, startMeters + segment.length * t);
            }
            currentX += dx;
            currentY += dy;
        } else {
            // Curve: subdivide, placing each point with exact arc geometry so the
            // ribbon and the marker positions (centerlinePositionAt) agree.
            float segRadius = segment.radius;  // signed (positive = right, negative = left)
            float arcLength = segment.length;
            int numSteps = std::max(curveMinSteps, static_cast<int>(arcLength / lodSpacing));
            float stepLength = arcLength / numSteps;
            for (int i = 0; i <= numSteps; ++i) {
                float tempX = startX, tempY = startY, tempAngle = currentAngle;
                advanceAlongArc(tempX, tempY, tempAngle, segRadius, stepLength * i);
                emit(tempX, tempY, tempAngle, startMeters + stepLength * i);
            }
            advanceAlongArc(currentX, currentY, currentAngle, segRadius, arcLength);
        }
    }
    // Close the walk: if the track ended inside a merged run, the endpoint was
    // never emitted — the ribbon would stop short of the start/finish seam.
    // (emit() dedupes, so this is a no-op when the last segment emitted it.)
    emit(currentX, currentY, currentAngle, walked);

    m_worldRibbonKey = key;
    m_worldRibbonValid = true;
}

float MapHud::markerTrackWidth() const {
    // Same formula as renderTrack: the markers span the track FILL, not fill +
    // outline rim (the rim is user-scalable, and a marker sized to it looked like
    // it overflowed the track whenever the rim was slimmer than the classic 1.4x).
    const float trackWidth = m_maxX - m_minX;
    const float trackHeight = m_maxY - m_minY;
    const float baseWidthMeters = std::min(trackWidth, trackHeight) * TRACK_WIDTH_BASE_RATIO;
    return std::clamp(baseWidthMeters * m_fTrackWidthScale, 1.0f, 30.0f);
}

MapHud::MarkerFrame MapHud::markerFrame(const RaceMarker& marker) const {
    // Heading 0 = +Y; +across is heading + 90 degrees (the rider's right on the map).
    const float fwd = marker.angleDeg * DEG_TO_RAD;
    const float fx = std::sin(fwd), fy = std::cos(fwd);
    return { marker.worldX, marker.worldY, fx, fy, fy, -fx, markerTrackWidth(), m_heights.at(marker.meters) };
}

void MapHud::markerToScreen(const MarkerFrame& f, float along, float across,
                            const RotationCache& rotation, float& sx, float& sy) const {
    const float wx = f.x + (f.fx * along + f.rx * across) * f.width;
    const float wy = f.y + (f.fy * along + f.ry * across) * f.width;
    worldToScreenAt(wx, wy, f.h, sx, sy, rotation);
    sx += m_fContentDX; sy += m_fContentDY;
    applyOffset(sx, sy);
}

// RELIEF'S SIDES: under each edge of the lifted ribbon, a wall down to the
// track's lowest point, so the track reads as standing on the ground rather
// than floating over it. Drawn before the ribbon: the view looks ahead from
// behind the rider, so a wall hangs toward the viewer, away from the track
// beyond it, and the ribbon passes then cover the walls of the track nearer.
// A wall is kept whole or dropped (every corner inside the map), and fades
// toward the map's edge with the ribbon. Corners are ordered for the game's
// winding whichever way the wall faces, so the game's renderer would draw
// them too (it is the per-quad cost that keeps them to Direct GL).
void MapHud::renderReliefSides(const RotationCache& rotation, unsigned long color, float widthMultiplier,
                               float clipLeft, float clipTop, float clipRight, float clipBottom) {
    if (m_worldRibbon.empty()) return;
    const float halfWidth = markerTrackWidth() * 0.5f * widthMultiplier;
    float cullMinX, cullMinY, cullMaxX, cullMaxY;
    viewCullRect(rotation, markerTrackWidth() * 2.0f, cullMinX, cullMinY, cullMaxX, cullMaxY);
    const float base = m_heights.low();

    struct Edge { float topX, topY, baseX, baseY; };
    auto edgeAt = [&](const WorldRibbonPoint& p, float side) {
        Edge e;
        const float wx = p.cx + p.upx * halfWidth * side, wy = p.cy + p.upy * halfWidth * side;
        worldToScreenAt(wx, wy, p.h, e.topX, e.topY, rotation);
        worldToScreenAt(wx, wy, base, e.baseX, e.baseY, rotation);
        e.topX += m_fContentDX;  e.topY += m_fContentDY;
        e.baseX += m_fContentDX; e.baseY += m_fContentDY;
        applyOffset(e.topX, e.topY);
        applyOffset(e.baseX, e.baseY);
        return e;
    };
    auto inClip = [&](float x, float y) {
        return x >= clipLeft && x <= clipRight && y >= clipTop && y <= clipBottom;
    };
    auto emitWall = [&](const Edge& a, const Edge& b) {
        const bool topIn = inClip(a.topX, a.topY) && inClip(b.topX, b.topY);
        const bool footIn = inClip(a.baseX, a.baseY) && inClip(b.baseX, b.baseY);
#if defined(MXBMRP3_TEST_BUILD)
        if (topIn && !footIn) ++m_reliefSidesFootCut;
#endif
        if (!topIn || !footIn) return;
        // Cubed: the track above fades out at the map's edge too, and a wall
        // fading at the same rate would show through it there.
        const float edge = edgeFade((a.topX + b.topX) * 0.5f, (a.topY + b.topY) * 0.5f);
        const float fade = edge * edge * edge;
        if (fade <= 0.0f) return;
        SPluginQuad_t quad;
        quad.m_aafPos[0][0] = a.topX;  quad.m_aafPos[0][1] = a.topY;
        quad.m_aafPos[1][0] = b.topX;  quad.m_aafPos[1][1] = b.topY;
        quad.m_aafPos[2][0] = b.baseX; quad.m_aafPos[2][1] = b.baseY;
        quad.m_aafPos[3][0] = a.baseX; quad.m_aafPos[3][1] = a.baseY;
        // Shoelace sum: the game's order is negative with y down (see
        // MXBMRP3_Test_MapReversedQuads). A wall facing the other way is turned.
        float area = 0.0f;
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            area += quad.m_aafPos[i][0] * quad.m_aafPos[j][1] - quad.m_aafPos[j][0] * quad.m_aafPos[i][1];
        }
        if (area > 0.0f) {
            std::swap(quad.m_aafPos[1][0], quad.m_aafPos[3][0]);
            std::swap(quad.m_aafPos[1][1], quad.m_aafPos[3][1]);
        }
        quad.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;
        quad.m_ulColor = fadeAlpha(color, fade);
        m_quads.push_back(quad);
    };

    Edge prevLeft{}, prevRight{};
    bool hasPrev = false;
    for (const auto& p : m_worldRibbon) {
        if (p.cx < cullMinX || p.cx > cullMaxX || p.cy < cullMinY || p.cy > cullMaxY) {
            hasPrev = false;
            continue;
        }
        const Edge left = edgeAt(p, 1.0f), right = edgeAt(p, -1.0f);
        if (hasPrev) {
            emitWall(prevLeft, left);
            emitWall(prevRight, right);
        }
        prevLeft = left;
        prevRight = right;
        hasPrev = true;
    }
}

namespace {
// Every corner inside the clip, or the piece is dropped (clean cutoff, no distortion).
bool quadInClip(const SPluginQuad_t& q, float clipLeft, float clipTop, float clipRight, float clipBottom) {
    for (int i = 0; i < 4; ++i) {
        const float x = q.m_aafPos[i][0], y = q.m_aafPos[i][1];
        if (x < clipLeft || x > clipRight || y < clipTop || y > clipBottom) return false;
    }
    return true;
}
}  // namespace

bool MapHud::markerBoxQuad(const MarkerFrame& f, const TrackMarkerLayout::Box& box, const RotationCache& rotation,
                           float clipLeft, float clipTop, float clipRight, float clipBottom, SPluginQuad_t& quad) const {
    markerToScreen(f, box.along1, box.across0, rotation, quad.m_aafPos[0][0], quad.m_aafPos[0][1]);
    markerToScreen(f, box.along0, box.across0, rotation, quad.m_aafPos[1][0], quad.m_aafPos[1][1]);
    markerToScreen(f, box.along0, box.across1, rotation, quad.m_aafPos[2][0], quad.m_aafPos[2][1]);
    markerToScreen(f, box.along1, box.across1, rotation, quad.m_aafPos[3][0], quad.m_aafPos[3][1]);
    quad.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;
    return quadInClip(quad, clipLeft, clipTop, clipRight, clipBottom);
}

bool MapHud::markerArrowQuad(const MarkerFrame& f, const RotationCache& rotation,
                             float clipLeft, float clipTop, float clipRight, float clipBottom, SPluginQuad_t& quad) const {
    using namespace TrackMarkerLayout;
    markerToScreen(f, ARROW_LENGTH, 0.0f, rotation, quad.m_aafPos[0][0], quad.m_aafPos[0][1]);         // point
    // Point, left, right: the game's winding. It culls the other order and our
    // renderers don't (pinned by map_render_test's MapReversedQuads check).
    markerToScreen(f, 0.0f, -ARROW_HALF_WIDTH, rotation, quad.m_aafPos[1][0], quad.m_aafPos[1][1]);    // base left
    markerToScreen(f, 0.0f, ARROW_HALF_WIDTH, rotation, quad.m_aafPos[2][0], quad.m_aafPos[2][1]);     // base right
    quad.m_aafPos[3][0] = quad.m_aafPos[2][0];                                                         // twice, to close
    quad.m_aafPos[3][1] = quad.m_aafPos[2][1];
    quad.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;
    return quadInClip(quad, clipLeft, clipTop, clipRight, clipBottom);
}

void MapHud::renderStartMarker(const RotationCache& rotation,
                               float clipLeft, float clipTop, float clipRight, float clipBottom) {
    using namespace TrackMarkerLayout;
    if (m_trackSegments.empty()) {
        return;
    }

    // The actual S/F line from raceData (resolved on track update); segment[0] (the
    // data start) when the game gave none (older build, or N/A in raceData).
    RaceMarker sf = m_raceMarkers[MARKER_SF];
    if (!sf.valid) {
        sf.worldX = m_trackSegments[0].startX;
        sf.worldY = m_trackSegments[0].startY;
        sf.angleDeg = m_trackSegments[0].angle;
    }
    const MarkerFrame f = markerFrame(sf);

    float cullMinX, cullMinY, cullMaxX, cullMaxY;
    viewCullRect(rotation, f.width, cullMinX, cullMinY, cullMaxX, cullMaxY);
    if (sf.worldX < cullMinX || sf.worldX > cullMaxX || sf.worldY < cullMinY || sf.worldY > cullMaxY) {
        return;
    }

    // Strip + arrow are one piece: all of it fits the clip, or none of it draws.
    constexpr int SQUARES = CHECKER_ROWS * CHECKER_COLS;
    SPluginQuad_t pieces[SQUARES + 1];
    for (int row = 0; row < CHECKER_ROWS; ++row) {
        for (int col = 0; col < CHECKER_COLS; ++col) {
            if (!markerBoxQuad(f, checkerSquare(row, col), rotation, clipLeft, clipTop, clipRight, clipBottom,
                               pieces[row * CHECKER_COLS + col])) {
                return;
            }
        }
    }
    if (!markerArrowQuad(f, rotation, clipLeft, clipTop, clipRight, clipBottom, pieces[SQUARES])) {
        return;
    }

    // Light squares + arrow in the primary colour (the white S/F of old); dark
    // squares in the track fill colour, so the strip reads as a chequer on any theme.
    float cx, cy;
    markerToScreen(f, 0.0f, 0.0f, rotation, cx, cy);
#if defined(MXBMRP3_TEST_BUILD)
    m_testSfY = cy;
    m_testSfHeight = f.h;
    m_testSfDrawn = true;
#endif
    const float fade = edgeFade(cx, cy);
    const unsigned long light = fadeAlpha(this->getColor(ColorSlot::PRIMARY), fade);
    const unsigned long dark = fadeAlpha(this->getColor(ColorSlot::BACKGROUND), fade);
    for (int i = 0; i < SQUARES; ++i) {
        pieces[i].m_ulColor = checkerLight(i / CHECKER_COLS, i % CHECKER_COLS) ? light : dark;
        m_quads.push_back(pieces[i]);
    }
    pieces[SQUARES].m_ulColor = light;
    m_quads.push_back(pieces[SQUARES]);
}

void MapHud::drawDirectionMarker(const RaceMarker& marker, unsigned long color,
                                 const RotationCache& rotation,
                                 float clipLeft, float clipTop, float clipRight, float clipBottom) {
    if (!marker.valid) return;

    const MarkerFrame f = markerFrame(marker);
    float cullMinX, cullMinY, cullMaxX, cullMaxY;
    viewCullRect(rotation, f.width, cullMinX, cullMinY, cullMaxX, cullMaxY);
    if (marker.worldX < cullMinX || marker.worldX > cullMaxX ||
        marker.worldY < cullMinY || marker.worldY > cullMaxY) {
        return;
    }

    SPluginQuad_t triangle;
    if (!markerArrowQuad(f, rotation, clipLeft, clipTop, clipRight, clipBottom, triangle)) {
        return;
    }
    triangle.m_ulColor = fadeAlpha(color, edgeFade(triangle.m_aafPos[0][0], triangle.m_aafPos[0][1]));
    m_quads.push_back(triangle);
}

void MapHud::renderRaceMarkers(const RotationCache& rotation,
                               float clipLeft, float clipTop, float clipRight, float clipBottom) {
    using namespace TrackMarkerLayout;
    if (!m_bHasTrackData || m_trackSegments.empty()) {
        return;
    }

    unsigned long splitColor = this->getColor(ColorSlot::SECONDARY);  // as the Gap Bar's split ticks
    unsigned long holeshotColor = this->getColor(ColorSlot::NEUTRAL);  // yellow for holeshot
                                                                       // (accent is reserved for
                                                                       // the player's own segments)
    const unsigned long slotColor[SLOT_COUNT] = { 0, splitColor, splitColor, holeshotColor };

    drawDirectionMarker(m_raceMarkers[MARKER_SPLIT_1], splitColor, rotation, clipLeft, clipTop, clipRight, clipBottom);
    drawDirectionMarker(m_raceMarkers[MARKER_SPLIT_2], splitColor, rotation, clipLeft, clipTop, clipRight, clipBottom);
    drawDirectionMarker(m_raceMarkers[MARKER_HOLESHOT], holeshotColor, rotation, clipLeft, clipTop, clipRight, clipBottom);

    // Labels: which fit is decided from the four marker points (start/finish at its
    // drawn spot, the data start when the game gave none), then each kept label is
    // drawn in block letters, as one piece like the arrows: all in the clip or none.
    Point points[SLOT_COUNT];
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const RaceMarker& m = m_raceMarkers[i];
        points[i] = { m.valid, m.worldX, m.worldY, m.angleDeg };
    }
    if (!points[SLOT_SF].valid) {
        points[SLOT_SF] = { true, m_trackSegments[0].startX, m_trackSegments[0].startY, m_trackSegments[0].angle };
    }
    bool show[SLOT_COUNT];
    visibleLabels(points, markerTrackWidth(), show);

    float cullMinX, cullMinY, cullMaxX, cullMaxY;
    viewCullRect(rotation, markerTrackWidth(), cullMinX, cullMinY, cullMaxX, cullMaxY);
    for (int i = 0; i < SLOT_COUNT; ++i) {
        if (!show[i]) continue;
        const RaceMarker& m = m_raceMarkers[i];
        if (m.worldX < cullMinX || m.worldX > cullMaxX || m.worldY < cullMinY || m.worldY > cullMaxY) continue;

        const char* text = labelText(i);
        const int chars = textLength(text);
        const MarkerFrame f = markerFrame(m);
        // Two letters of 5x7 block glyphs: at most 2 x 5 x 7 runs.
        SPluginQuad_t runs[2 * PixelText::GLYPH_W * PixelText::CAP_H];
        constexpr int MAX_RUNS = static_cast<int>(sizeof(runs) / sizeof(runs[0]));
        int count = 0;
        bool fits = true;
        PixelText::forEachRun(text, [&](int glyph, int col, int row, int len) {
            if (!fits || count >= MAX_RUNS) { fits = false; return; }
            fits = markerBoxQuad(f, labelRunBox(chars, glyph, col, row, len), rotation,
                                 clipLeft, clipTop, clipRight, clipBottom, runs[count++]);
        });
        if (!fits) continue;

        float cx, cy;
        markerToScreen(f, 0.0f, 0.0f, rotation, cx, cy);
        const unsigned long color = fadeAlpha(slotColor[i], edgeFade(cx, cy));
        for (int r = 0; r < count; ++r) {
            runs[r].m_ulColor = color;
            m_quads.push_back(runs[r]);
        }
    }
}

void MapHud::renderSegmentMarkers(const RotationCache& rotation,
                                  float clipLeft, float clipTop, float clipRight, float clipBottom) {
    if (!m_bHasTrackData || m_trackSegments.empty()) {
        return;
    }

    // Custom segment-timer boundary points (training tool). Unlike the fixed race
    // markers, these are placed live via hotkey, so resolve them at render time.
    // Each point's trackPos (0-1) is S/F-relative (0 at start/finish), but
    // centerlinePositionAt measures meters from the centerline's data start. Map
    // back by adding the S/F offset (raceData[0]) and wrapping: meters =
    // (pos*totalLength + sfMeters) mod totalLength.
    const PluginData::SegmentTimerData& seg = PluginData::getInstance().getSegmentTimer();
    if (seg.points.empty()) {
        return;
    }

    float totalLength = 0.0f;
    for (const auto& s : m_trackSegments) totalLength += s.length;
    if (totalLength <= 0.0f) return;

    float sfOffset = (m_sfMeters > 0.0f) ? m_sfMeters : 0.0f;
    unsigned long segColor = this->getColor(ColorSlot::ACCENT);  // accent = the player's own segments
    for (float pos : seg.points) {
        float meters = std::fmod(pos * totalLength + sfOffset, totalLength);
        if (meters < 0.0f) meters += totalLength;
        RaceMarker m;
        m.meters = meters;
        if (centerlinePositionAt(meters, m.worldX, m.worldY, m.angleDeg)) {
            m.valid = true;
            drawDirectionMarker(m, segColor, rotation, clipLeft, clipTop, clipRight, clipBottom);
        }
    }
}

// Lap delta: rebuild m_deltaRate from the gap profile when the rider has reached
// the next profile point, the gap's validity flipped, the reference changed or
// a lap was committed - a few times a second at most, never per frame.
bool MapHud::refreshDeltaRate() {
    const PluginData& pd = PluginData::getInstance();
    const auto ref = lapDeltaReference();
    const bool live = pd.hasValidLiveGap(ref);
    const PbGapTracker& tracker = pd.getPbGapTracker();
    const int point = static_cast<int>(tracker.trackPos() * PbGapTracker::NUM_POINTS) / LapDeltaProfile::STEP;
    const unsigned lastLap = tracker.lastLapStamp();
    if (point == m_deltaPoint && live == m_deltaLive && static_cast<int>(ref) == m_deltaRef &&
        lastLap == m_deltaLastLap && m_deltaStamp != 0) {
        return m_deltaRate.any;
    }
    m_deltaPoint = point;
    m_deltaLastLap = lastLap;
    m_deltaLive = live;
    m_deltaRef = static_cast<int>(ref);
    ++m_deltaStamp;
    if (m_deltaProfile.sample(ref)) {
        m_deltaRate.build(m_deltaProfile);
    } else {
        m_deltaRate = LapDeltaRate{};
    }
    return m_deltaRate.any;
}

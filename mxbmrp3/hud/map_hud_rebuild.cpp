// ============================================================================
// hud/map_hud_rebuild.cpp
// MapHud::rebuildRenderData and its steps: the square map area, the panel, the
// zoomed view, the clip rect, the cached track ribbon, then markers and riders.
// ============================================================================
#include "map_hud.h"
#include "map_hud_internal.h"
#include "../core/plugin_constants.h"
#include "../diagnostics/logger.h"
#include <cmath>
#include <algorithm>

using namespace PluginConstants;

using namespace map_hud_detail;

#if defined(MXBMRP3_TEST_BUILD)
#include <chrono>
// Per-phase profiling for the headless map perf driver (test builds only). Times
// the four rebuild phases and counts ribbon-cache hits/misses, so the map's
// per-frame cost is attributed to layout/bounds vs ribbon tessellation vs markers
// vs riders — and so a regression that defeats the ribbon cache is visible as a
// miss-rate spike. Compiled out of every shipping DLL.
namespace {
    using ProfClock = std::chrono::steady_clock;
    double g_mapBoundsUs = 0.0, g_mapRibbonUs = 0.0, g_mapMarkersUs = 0.0, g_mapRidersUs = 0.0;
    long long g_mapProfCount = 0;
    long long g_mapRibbonHits = 0, g_mapRibbonMiss = 0;
    inline double usSince(ProfClock::time_point a) {
        return std::chrono::duration<double, std::micro>(ProfClock::now() - a).count();
    }
}
void mapHudReadProfile(double& boundsUs, double& ribbonUs, double& markersUs,
                       double& ridersUs, long long& count,
                       long long& ribbonHits, long long& ribbonMiss) {
    boundsUs = g_mapBoundsUs; ribbonUs = g_mapRibbonUs;
    markersUs = g_mapMarkersUs; ridersUs = g_mapRidersUs; count = g_mapProfCount;
    ribbonHits = g_mapRibbonHits; ribbonMiss = g_mapRibbonMiss;
    g_mapBoundsUs = g_mapRibbonUs = g_mapMarkersUs = g_mapRidersUs = 0.0;
    g_mapProfCount = 0; g_mapRibbonHits = 0; g_mapRibbonMiss = 0;
}
#endif

// The map area is a SQUARE big enough for the track at any rotation.
void MapHud::squareMapArea(float& squareWidth, float& squareHeight) const {
    // Calculate maximum bounds across all rotation angles to ensure container fits track at any angle
    float maxScreenWidth = 0.0f;
    float maxScreenHeight = 0.0f;

    float testAngles[] = {0.0f, 45.0f, 90.0f, 135.0f};
    for (float angle : testAngles) {
        float minX, maxX, minY, maxY;
        RotationCache testRotation = createRotationCache(angle);
        calculateTrackScreenBounds(testRotation, minX, maxX, minY, maxY);
        maxScreenWidth = std::max(maxScreenWidth, maxX - minX);
        maxScreenHeight = std::max(maxScreenHeight, maxY - minY);
    }

    // SQUARE CONTAINER: Account for UI_ASPECT_RATIO to make visually square
    // Convert screen coords to visual space, find max, convert back
    float visualWidth = maxScreenWidth * UI_ASPECT_RATIO;  // Expand X to visual space
    float visualHeight = maxScreenHeight;                   // Y is already in visual space
    float visualSquareSize = std::max(visualWidth, visualHeight);

    // Convert back to screen coordinates
    squareWidth = visualSquareSize / UI_ASPECT_RATIO;  // Screen X coord
    squareHeight = visualSquareSize;                    // Screen Y coord
}

MapHud::SavedView MapHud::saveView() const {
    return { m_minX, m_maxX, m_minY, m_maxY, m_fBaseMapWidth, m_fBaseMapHeight, m_fTrackScale };
}

void MapHud::restoreView(const SavedView& v) {
    m_minX = v.minX;
    m_maxX = v.maxX;
    m_minY = v.minY;
    m_maxY = v.maxY;
    m_fBaseMapWidth = v.baseMapWidth;
    m_fBaseMapHeight = v.baseMapHeight;
    m_fTrackScale = v.trackScale;
}

// ZOOM MODE: override the world bounds for rendering, AFTER the container size is
// calculated. Returns whether the view is zoomed; restoreView() undoes it.
bool MapHud::applyZoomView(float squareWidth, float squareHeight) {
    float zoomMinX, zoomMaxX, zoomMinY, zoomMaxY;
    if (!calculateZoomBounds(zoomMinX, zoomMaxX, zoomMinY, zoomMaxY)) return false;
    // Override world bounds with zoom bounds for rendering
    m_minX = zoomMinX;
    m_maxX = zoomMaxX;
    m_minY = zoomMinY;
    m_maxY = zoomMaxY;

    // Override base map dimensions to match the square container
    // This ensures worldToScreen produces correct aspect ratio for zoom
    // Divide by m_fScale because squareWidth/squareHeight already include scale
    // (they came from calculateTrackScreenBounds which uses worldToScreen)
    m_fBaseMapWidth = squareWidth / m_fScale;
    m_fBaseMapHeight = squareHeight / m_fScale;

    // Recalculate scale to fit zoom bounds into the container
    float zoomWidth = zoomMaxX - zoomMinX;
    float zoomHeight = zoomMaxY - zoomMinY;
    float scaleX = m_fBaseMapWidth / zoomWidth;
    float scaleY = m_fBaseMapHeight / zoomHeight;
    m_fTrackScale = std::min(scaleX, scaleY);

    // Keep same x/y as non-zoom mode so container doesn't jump
    // The zoom content will be centered because zoom bounds are square
    // and centered on the player
    return true;
}

// Bounds for dragging, keeping the anchored corner in place when the size changes.
void MapHud::placeMapPanel(float x, float y, float width, float height) {
    // Store previous bounds to detect dimension changes
    float prevWidth = m_fBoundsRight - m_fBoundsLeft;
    float prevHeight = m_fBoundsBottom - m_fBoundsTop;

    // Check if dimensions will change
    // Use epsilon tolerance to avoid spurious updates from floating-point precision issues
    constexpr float DIMENSION_CHANGE_EPSILON = 0.001f;  // ~1 pixel tolerance
    bool widthChanged = std::abs(prevWidth - width) > DIMENSION_CHANGE_EPSILON;
    bool heightChanged = std::abs(prevHeight - height) > DIMENSION_CHANGE_EPSILON;
    bool isFirstRebuild = (prevWidth == 0.0f && prevHeight == 0.0f);

    // If dimensions will change, update anchor from current position BEFORE changing bounds
    // This ensures anchor is calculated based on current position with OLD bounds
    // Skip on first rebuild - use saved anchor values instead
    if ((widthChanged || heightChanged) && !isFirstRebuild) {
        updateAnchorFromCurrentPosition();
    }

    // Set bounds for dragging
    setBounds(x, y, x + width, y + height);

    // If dimensions changed, update position to maintain anchor with new bounds
    // On first rebuild (prevWidth/prevHeight = 0), this applies the position from saved anchor
    if (widthChanged || heightChanged) {
        updatePositionFromAnchor();
    }
}

// User outline scale acts on the RIM (the extra width past the fill), so the
// classic 1.4x pass multiplier becomes 1 + 0.4*scale — 100% keeps the exact
// shipped look.
float MapHud::effectiveOutlineMultiplier() const {
    return 1.0f + (OUTLINE_WIDTH_MULTIPLIER - 1.0f) * m_fOutlineWidthScale;
}

// Clip bounds for track rendering (absolute screen coords): the map area below
// the title, inset by half the outline width since we clip on the centerline but
// the edges extend beyond it.
MapHud::MapClip MapHud::mapClipRect(float x, float y, float squareWidth, float squareHeight) const {
    // OUTLINE_WIDTH_MULTIPLIER lives in map_hud_internal.h (markers size to the
    // track fill width, so its consumers are the outline pass and this clip inset).
    // Calculate effective track width for clipping (same ratio as renderTrack)
    float clipTrackWidth = m_maxX - m_minX;
    float clipTrackHeight = m_maxY - m_minY;
    float clipBaseWidthMeters = std::min(clipTrackWidth, clipTrackHeight) * TRACK_WIDTH_BASE_RATIO;
    float clipEffectiveWidthMeters = std::clamp(clipBaseWidthMeters * m_fTrackWidthScale, 1.0f, 30.0f);
    // The clip inset follows the effective multiplier so a fat outline isn't cut
    // off at the map edge (outline OFF keeps the 1.4x inset rather than shrinking
    // the clip rect).
    float clipOutlineMult = m_bShowOutline ? effectiveOutlineMultiplier() : OUTLINE_WIDTH_MULTIPLIER;
    float outlineHalfWidth = clipEffectiveWidthMeters * 0.5f * clipOutlineMult * m_fTrackScale;
    // THE CARD, not the panel. Clipping to the panel means clipping to the OUTSIDE of
    // the theme's frame, so a rotating map draws over its own border and out into the
    // frame margin -- the track only stays inside while the panel has no frame to
    // spill past. contentClipRect() falls back to exactly this rect (panel interior,
    // below the title) when there is no card, so the unthemed map behaves the same.
    //
    // THE MAP AREA, from the plan -- not the panel rect, which counts the frame's
    // clearance as map.
    MapClip clip;
    clip.left = x + m_fContentDX + m_fOffsetX + outlineHalfWidth;
    clip.top = y + m_fContentDY + m_fOffsetY + outlineHalfWidth;
    clip.right = x + m_fContentDX + squareWidth + m_fOffsetX - outlineHalfWidth;
    clip.bottom = y + m_fContentDY + squareHeight + m_fOffsetY - outlineHalfWidth;
    {
        float cl, ct, cr, cb;
        if (contentClipRect(cl, ct, cr, cb)) {
            // max/min, so the outline inset above still applies on top of the card.
            clip.left   = std::max(clip.left,   cl + outlineHalfWidth);
            clip.top    = std::max(clip.top,    ct + outlineHalfWidth);
            clip.right  = std::min(clip.right,  cr - outlineHalfWidth);
            clip.bottom = std::min(clip.bottom, cb - outlineHalfWidth);
        }
    }
    return clip;
}

// The ribbon-cache key from the values renderTrack actually sees (captured AFTER
// the zoom overrides and offset adjustment). See TrackRibbonKey in the header for
// the caching rationale.
MapHud::TrackRibbonKey MapHud::makeRibbonKey(const RotationCache& rotation, const MapClip& clip,
                                             unsigned long outlineColor, unsigned long fillColor) {
    TrackRibbonKey ribbonKey;
    ribbonKey.angle = rotation.angle;
    ribbonKey.minX = m_minX;
    ribbonKey.maxX = m_maxX;
    ribbonKey.minY = m_minY;
    ribbonKey.maxY = m_maxY;
    ribbonKey.trackScale = m_fTrackScale;
    ribbonKey.baseMapWidth = m_fBaseMapWidth;
    ribbonKey.baseMapHeight = m_fBaseMapHeight;
    ribbonKey.scale = m_fScale;
    ribbonKey.contentDX = m_fContentDX;
    ribbonKey.contentDY = m_fContentDY;
    ribbonKey.offsetX = m_fOffsetX;
    ribbonKey.offsetY = m_fOffsetY;
    ribbonKey.clipLeft = clip.left;
    ribbonKey.clipTop = clip.top;
    ribbonKey.clipRight = clip.right;
    ribbonKey.clipBottom = clip.bottom;
    ribbonKey.trackWidthScale = m_fTrackWidthScale;
    ribbonKey.outlineWidthScale = m_fOutlineWidthScale;
    ribbonKey.zoomDistance = m_fRangeNow;
    ribbonKey.detailScale = m_fDetailScale;
    ribbonKey.adaptiveDetail = m_bAdaptiveDetail;
    ribbonKey.detailBaseline = m_fDetailBaseline;
    ribbonKey.zoomEnabled = m_bZoomEnabled;
    ribbonKey.showOutline = m_bShowOutline;
    ribbonKey.showTitle = m_bShowTitle;
    ribbonKey.outlineColor = outlineColor;
    ribbonKey.fillColor = fillColor;
    ribbonKey.lapDelta = lapDeltaDraws() && refreshDeltaRate();
    if (ribbonKey.lapDelta) {
        ribbonKey.deltaStamp = m_deltaStamp;
        ribbonKey.gainColor = this->getColor(ColorSlot::POSITIVE);
        ribbonKey.lossColor = this->getColor(ColorSlot::NEGATIVE);
    }
    ribbonKey.tilt = m_tiltMode;
    ribbonKey.heightColor = heightColorDraws();
    if (ribbonKey.heightColor) ribbonKey.highColor = trackHeightHighColor(fillColor, this->getColor(ColorSlot::MUTED));
    ribbonKey.reliefScale = m_reliefScale;
    if (m_reliefScale != 0.0f) {
        ribbonKey.reliefRef = m_reliefRef;
        ribbonKey.reliefSides = m_reliefSidesNow;
        if (ribbonKey.reliefSides) ribbonKey.wallColor = this->getColor(ColorSlot::MUTED);
    }
    return ribbonKey;
}

// The track with its optional outline (two passes for visual clarity), from the
// ribbon cache when the view and style are unchanged. Returns its quad count.
size_t MapHud::addTrackRibbon(const RotationCache& rotation, const MapClip& clip,
                              const TrackRibbonKey& ribbonKey) {
    size_t quadsBeforeTrack = m_quads.size();
    if (m_ribbonCacheValid && ribbonKey == m_ribbonKey) {
        // Same view, same style: only the rider dots changed - reuse the
        // tessellated ribbon instead of re-sampling the whole centerline
#if defined(MXBMRP3_TEST_BUILD)
        ++g_mapRibbonHits;
#endif
        m_quads.insert(m_quads.end(), m_ribbonQuads.begin(), m_ribbonQuads.end());
    } else {
        m_ribbonOutlineQuads = 0;
#if defined(MXBMRP3_TEST_BUILD)
        ++g_mapRibbonMiss;
#endif
#if defined(MXBMRP3_TEST_BUILD)
        m_reliefSidesFootCut = 0;
#endif
        if (ribbonKey.reliefSides) {
            // Relief's walls, under everything of the track, in the palette's
            // Muted colour: the player's own pick for what stands back, and
            // visible whatever the track's colours are (a darkened fill was
            // black on black with the outline off). They hang from the
            // outline's edge where there is one, else from the fill's.
            const float wallWidth = m_bShowOutline ? effectiveOutlineMultiplier() : 1.0f;
            prepareWorldRibbon(ribbonKey.lapDelta);
            renderReliefSides(rotation, ribbonKey.wallColor, wallWidth, clip.left, clip.top, clip.right, clip.bottom);
        }
#if defined(MXBMRP3_TEST_BUILD)
        m_reliefSideQuads = static_cast<int>(m_quads.size() - quadsBeforeTrack);
#endif
        if (m_bShowOutline) {
            renderTrack(rotation, ribbonKey.outlineColor, effectiveOutlineMultiplier(),
                        clip.left, clip.top, clip.right, clip.bottom, ribbonKey.lapDelta);  // White outline
        }
        // Everything under the fill: the walls and the outline.
        m_ribbonOutlineQuads = m_quads.size() - quadsBeforeTrack;
        renderTrack(rotation, ribbonKey.fillColor, 1.0f,
                    clip.left, clip.top, clip.right, clip.bottom, ribbonKey.lapDelta, /*tint=*/true);  // Black fill
        m_ribbonQuads.assign(m_quads.begin() + quadsBeforeTrack, m_quads.end());
        m_ribbonKey = ribbonKey;
        m_ribbonCacheValid = true;
    }
    size_t trackQuads = m_quads.size() - quadsBeforeTrack;
    // The outline sits under the fill: Motion fades it on its own curve.
    if (m_ribbonOutlineQuads > 0) {
        m_motionUnderQuadFirst = static_cast<int>(quadsBeforeTrack);
        m_motionUnderQuadEnd = static_cast<int>(quadsBeforeTrack + m_ribbonOutlineQuads);
    }
    return trackQuads;
}

// Log quad count once for performance analysis
void MapHud::logQuadCountOnce(size_t trackQuads) const {
    static bool quadCountLogged = false;
    if (quadCountLogged) return;
    // Count segment types
    size_t straightCount = 0, curveCount = 0;
    for (const auto& seg : m_trackSegments) {
        if (seg.type == 0) straightCount++;
        else curveCount++;
    }
    DEBUG_INFO_F("MapHud: Rendering %zu segments (%zu straights, %zu curves)",
                 m_trackSegments.size(), straightCount, curveCount);
    DEBUG_INFO_F("MapHud: Track rendered with %zu quads (optimized straights: 1 quad per segment)",
                 trackQuads);
    DEBUG_INFO_F("MapHud: Total quads=%zu (track=%zu, background+markers+riders=%zu)",
                 m_quads.size(), trackQuads, m_quads.size() - trackQuads);
    quadCountLogged = true;
}

void MapHud::rebuildRenderData() {
    m_motionUnderQuadFirst = m_motionUnderQuadEnd = -1;   // set again below if the outline draws
    m_quads.clear();
    clearStrings();
    m_riderClickRegions.clear();
#if defined(MXBMRP3_TEST_BUILD)
    m_testRiderCount = 0;
    m_testSfDrawn = false;
    m_testGhostDrawn = false;
#endif

    // Don't render until we have track data
    // TrackCenterline callback fires during track load, before first render
    if (!m_bHasTrackData) {
        return;
    }

#if defined(MXBMRP3_TEST_BUILD)
    auto profBoundsStart = ProfClock::now();
#endif

    // Calculate scaled dimensions
    auto dim = getScaledDimensions();

    // Calculate actual rotation angle for rendering and create cache for efficient rendering
    float rotationAngle = calculateRotationAngle();
    RotationCache rotation = createRotationCache(rotationAngle);

    // Calculate container size FIRST using original track bounds (before any zoom override)
    float width, height, x, y;
    float squareWidth, squareHeight;
    squareMapArea(squareWidth, squareHeight);

    // Calculate current track bounds at actual rotation angle for positioning
    float currMinX, currMaxX, currMinY, currMaxY;
    calculateTrackScreenBounds(rotation, currMinX, currMaxX, currMinY, currMaxY);

    float currWidth = currMaxX - currMinX;
    float currHeight = currMaxY - currMinY;

    // THE PANEL IS THE ENGINE'S BOX around a square map area.
    //
    // The map's SIZE is still derived -- the square comes from the track's own
    // bounds at every rotation, which no row-and-cell composition can produce --
    // but it is the plan's contentW/sectionH ask, so everything WRAPPED around it
    // is the engine's: the frame's clearance, the caption's column, its band and
    // the card's border. Composing `squareHeight + titleHeight` by hand instead
    // leaves the content running to its own edges and the caption a cell right and
    // 23px low of every other HUD's, because the legacy chain's caption inset
    // (contentPaddingX(), a max) differs from the box model's (panelInner + the
    // title box's inset, a sum).
    PanelWant want;
    want.tier = TitleTier::Large;
    want.contentW = squareWidth;
    want.sectionH = { squareHeight };
    want.captionW = planTitleWidth(dim, TR("Map"), TitleTier::Large);
    PanelPlan& plan = planPanel(dim, want);
    width = plan.width();
    height = plan.height();

    // Where the map area starts inside the panel. The plan's origin is still (0,0)
    // here -- addPlanBackground sets it below -- so contentX()/contentY() ARE the
    // offsets.
    m_fContentDX = plan.contentX();
    m_fContentDY = plan.contentY(0);

    // Centre the track in the map AREA. The offsets are NOT subtracted here: every
    // drawing site adds them to worldToScreen's output too, so they cancel, and
    // subtracting them once more slides the track down by a whole caption row.
    x = currMinX - (squareWidth - currWidth) / 2.0f;
    y = currMinY - (squareHeight - currHeight) / 2.0f;

    // THE PANEL LANDS ON THE LATTICE; the MAP inside it stays square.
    //
    // The plan's own box is composed of whole cells, but its content ask is not:
    // the square comes from track geometry, a continuous float that lands wherever
    // it lands -- so without this, the one panel whose size is derived rather than
    // composed from rows and cells is the one panel that does not line up with the
    // others: invisible with the background off, the odd one out on every edge with
    // a themed background on.
    //
    // Rounded UP so the square never has to shrink (ceilY/ceilX leave an exact
    // multiple alone), and the slack is split evenly -- the track keeps its
    // position relative to the panel's centre, so this changes the panel's edges
    // and nothing inside them.
    //
    // Whole cells on BOTH axes rather than equal pixels: the grid is 10.56 x
    // 11.88px at 1080p, so a panel cannot be both, and every other themed margin
    // quantises in cells. The map AREA is still visually square -- that is
    // squareWidth/squareHeight, untouched -- it just sits in a box that agrees
    // with the grid.
    const GridFit fit = fitPanelToGrid(width, height);
    x -= fit.padX;   // the track is positioned from x/y, so pulling the ORIGIN back by
    y -= fit.padY;   // half the slack keeps it centred while the panel's edges move
    width = fit.w;
    height = fit.h;

    // --- ZOOM MODE: Override bounds for rendering AFTER container size is calculated ---
    const SavedView savedView = saveView();
    const bool usingZoom = m_bZoomEnabled && applyZoomView(squareWidth, squareHeight);

    placeMapPanel(x, y, width, height);

    // Frame, title band and the map area's card, then the caption -- all at the
    // plan's coordinates, so the Map's title lands exactly where every other
    // panel's does.
    addPlanBackground(plan, x, y);
    addPlanTitle(plan, TR("Map"),
                 this->getColor(ColorSlot::PRIMARY));

    const MapClip clip = mapClipRect(x, y, squareWidth, squareHeight);
    const float clipLeft = clip.left, clipTop = clip.top, clipRight = clip.right, clipBottom = clip.bottom;

    // For zoom mode, temporarily adjust offset so content aligns with container
    // worldToScreen outputs coords at (0,0) for zoom, but the MAP AREA is at
    // (x + contentDX, y + contentDY) -- the panel's origin plus the plan's inset,
    // which is what the drawing sites add on top of worldToScreen's output.
    float savedOffsetX = m_fOffsetX;
    float savedOffsetY = m_fOffsetY;
    if (usingZoom) {
        m_fOffsetX += x;
        m_fOffsetY += y;
    }

    // Render track with optional outline effect (two passes for visual clarity)
    // Both use same clip bounds - outline clips first (wider), track extends to edge
    // This gives natural "outline on sides only" effect at boundaries
    // The view (map_hud_view.cpp), from here to the end of the rebuild only.
    setTiltMode(usingZoom ? m_tiltDeg : 0);
    setReliefMode(rotation);
    m_fadeEdges = usingZoom;
    m_fadeClip[0] = clipLeft; m_fadeClip[1] = clipTop; m_fadeClip[2] = clipRight; m_fadeClip[3] = clipBottom;
    unsigned long outlineColor = this->getColor(ColorSlot::PRIMARY);
    unsigned long fillColor = this->getColor(ColorSlot::BACKGROUND);

    const TrackRibbonKey ribbonKey = makeRibbonKey(rotation, clip, outlineColor, fillColor);

#if defined(MXBMRP3_TEST_BUILD)
    g_mapBoundsUs += usSince(profBoundsStart);
    auto profRibbonStart = ProfClock::now();
#endif

    const size_t trackQuads = addTrackRibbon(rotation, clip, ribbonKey);

#if defined(MXBMRP3_TEST_BUILD)
    g_mapRibbonUs += usSince(profRibbonStart);
    auto profMarkersStart = ProfClock::now();
#endif

    // Track markers (S/F, sector/split arrows, segment-timer lines) are all gated by
    // one toggle so the map can show just the track ribbon + riders when off.
    if (m_bShowTrackMarkers) {
        // Render split/holeshot direction-arrow triangles on top of track (below the
        // S/F triangle so the white arrow still draws on top if it visually overlaps).
        renderRaceMarkers(rotation, clipLeft, clipTop, clipRight, clipBottom);

        // Render start marker on top of track
        renderStartMarker(rotation, clipLeft, clipTop, clipRight, clipBottom);

        // Render the custom segment-timer lines above the track and race markers but below
        // riders, so rider icons remain the most visible elements on the map.
        renderSegmentMarkers(rotation, clipLeft, clipTop, clipRight, clipBottom);
    }

#if defined(MXBMRP3_TEST_BUILD)
    g_mapMarkersUs += usSince(profMarkersStart);
    auto profRidersStart = ProfClock::now();
#endif

    // The Trace: on the track and its markers, under the riders.
    renderTrace(rotation, clip, ribbonKey);

    // Render rider positions last, on top of the track and all markers; within
    // renderRiders the local player is drawn last of all so the player's own icon is
    // the most visible element.
    renderRiders(rotation, clipLeft, clipTop, clipRight, clipBottom);

    // ...and, in zoom mode with the track off-view, an arrow on the edge pointing
    // back at it. After the riders so it is never hidden under one.
    //
    // GATED ON trackQuads, which is both the cheap test and the CORRECT one. The
    // pointer's own work is a scan of the whole world ribbon for the nearest sample
    // -- 4-5us, about three times the entire rider phase -- so it must not run
    // before deciding whether to draw, for a marker that is not drawn 99% of the
    // time (run_perf.sh's zoom riders phase sees it).
    //
    // Zero track quads is exactly "the ribbon culled away entirely", so it is also
    // a better trigger than "the nearest sample is off-screen", which can fire on a
    // hairpin with track still plainly in view.
    if (trackQuads == 0) {
        renderOffTrackPointer(rotation, clipLeft, clipTop, clipRight, clipBottom);
    }

#if defined(MXBMRP3_TEST_BUILD)
    g_mapRidersUs += usSince(profRidersStart);
    ++g_mapProfCount;
#endif

    logQuadCountOnce(trackQuads);

    m_tiltMode = 0;   // drawing done: layout (and anything else) sees the flat map
    m_reliefScale = 0.0f;
    m_fadeEdges = false;

    // --- ZOOM MODE: Restore original values ---
    if (usingZoom) {
        restoreView(savedView);
        m_fOffsetX = savedOffsetX;
        m_fOffsetY = savedOffsetY;
    }
}

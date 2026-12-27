// ============================================================================
// hud/map_hud_ribbon_keys.h
// The Map's two ribbon cache keys (MapHud::renderTrack), split out of
// map_hud.h to keep it inside its file budget. Plain values: MapHud fills
// them (makeRibbonKey, ensureWorldRibbon) and compares them with ==.
// ============================================================================
#pragma once

namespace map_hud_ribbon {

// Cached track-ribbon quads (outline + fill passes of renderTrack).
// The ribbon re-tessellates the whole centerline with per-sample trig on
// every rebuild, but its inputs only change when the VIEW changes - with
// rotation/zoom off they are identical across the rider-position rebuilds
// that dominate (every RaceTrackPosition callback), so the previous quads
// are reused. In rotate-to-player / zoom mode the key changes every
// rebuild and this degrades to a pass-through (no benefit, no harm).
// The key must cover EVERY input that affects the emitted quads: the
// view transform (worldToScreen + applyOffset + title offset), the clip
// rect, ribbon width/LOD, and the two colors. Track data changes
// invalidate explicitly via m_ribbonCacheValid in updateTrackData().
struct TrackRibbonKey {
    float angle = 0.0f;                                  // Rotation
    float minX = 0.0f, maxX = 0.0f, minY = 0.0f, maxY = 0.0f;  // Render bounds (zoom-overridden)
    float trackScale = 0.0f, baseMapWidth = 0.0f, baseMapHeight = 0.0f;
    float scale = 0.0f;                                  // m_fScale
    // The map area's origin inside the panel (m_fContentDX/DY). An INPUT to
    // renderTrack's output, so it belongs here: it moves with the theme's frame,
    // card and title terms, none of which the other fields can stand in for.
    float contentDX = 0.0f, contentDY = 0.0f;
    float offsetX = 0.0f, offsetY = 0.0f;                // Effective HUD offset (zoom-adjusted)
    float clipLeft = 0.0f, clipTop = 0.0f, clipRight = 0.0f, clipBottom = 0.0f;
    float trackWidthScale = 0.0f;
    float outlineWidthScale = 0.0f;
    float zoomDistance = 0.0f;   // m_fRangeNow at the rebuild
    float detailScale = 0.0f;
    bool adaptiveDetail = false;
    float detailBaseline = 0.0f;
    bool zoomEnabled = false;
    bool showOutline = false;
    bool showTitle = false;
    unsigned long outlineColor = 0;
    unsigned long fillColor = 0;
    // Lap delta: the fill pass is tinted from m_deltaRate (whose stamp moves
    // whenever it is rebuilt), in these two colours.
    bool lapDelta = false;
    int deltaStamp = 0;
    unsigned long gainColor = 0;
    unsigned long lossColor = 0;
    int tilt = 0;   // m_tiltMode (degrees) at the rebuild
    // Height: the fill's colour ramp, and the relief the points are lifted by.
    bool heightColor = false;
    unsigned long highColor = 0;
    float reliefScale = 0.0f;
    float reliefRef = 0.0f;
    bool reliefSides = false;
    unsigned long wallColor = 0;   // Shaded sides' walls: the Muted colour

    bool operator==(const TrackRibbonKey& o) const {
        return angle == o.angle
            && minX == o.minX && maxX == o.maxX && minY == o.minY && maxY == o.maxY
            && trackScale == o.trackScale
            && baseMapWidth == o.baseMapWidth && baseMapHeight == o.baseMapHeight
            && scale == o.scale
            && contentDX == o.contentDX && contentDY == o.contentDY
            && offsetX == o.offsetX && offsetY == o.offsetY
            && clipLeft == o.clipLeft && clipTop == o.clipTop
            && clipRight == o.clipRight && clipBottom == o.clipBottom
            && trackWidthScale == o.trackWidthScale
            && outlineWidthScale == o.outlineWidthScale
            && zoomDistance == o.zoomDistance
            && detailScale == o.detailScale
            && adaptiveDetail == o.adaptiveDetail
            && detailBaseline == o.detailBaseline
            && zoomEnabled == o.zoomEnabled
            && showOutline == o.showOutline
            && showTitle == o.showTitle
            && outlineColor == o.outlineColor
            && fillColor == o.fillColor
            && lapDelta == o.lapDelta
            && deltaStamp == o.deltaStamp
            && gainColor == o.gainColor
            && lossColor == o.lossColor
            && tilt == o.tilt
            && heightColor == o.heightColor
            && highColor == o.highColor
            && reliefScale == o.reliefScale
            && reliefRef == o.reliefRef
            && reliefSides == o.reliefSides
            && wallColor == o.wallColor;
    }
};

// center + UNIT perpendicular, and the sample's track position (0..1 from the
// S/F line, as the game's trackPos counts; from the data start when the track
// gave no S/F line) - what the lap delta colours by. The S/F offset is set by
// updateTrackData(), which also invalidates this cache, so it needs no key field.
// h: the track's height there in metres (m_heights), for Height.
struct WorldRibbonPoint { float cx, cy, upx, upy, pos, h; };
// Key fields: detail scale/baseline are FOLDED into the resolved lodSpacing
// (they act only through it), so they don't appear separately; adaptiveDetail
// also drives curveMinSteps, so it must be keyed in its own right.
struct WorldRibbonKey {
    bool adaptiveDetail = false;
    bool zoomEnabled = false;
    bool lapDelta = false;   // subdivides straights, like zoom (only with a reference to tint by)
    bool height = false;     // subdivides straights too: Height colours or lifts per quad
    float lodSpacing = 0.0f;
    bool operator==(const WorldRibbonKey& o) const {
        return adaptiveDetail == o.adaptiveDetail && zoomEnabled == o.zoomEnabled
            && lapDelta == o.lapDelta && height == o.height && lodSpacing == o.lodSpacing;
    }
};

}  // namespace map_hud_ribbon

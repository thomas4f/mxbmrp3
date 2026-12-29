// ============================================================================
// hud/map_hud.cpp
// Map HUD implementation - displays track layout and rider positions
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

using namespace PluginConstants;
using namespace PluginConstants::Math;

using namespace map_hud_detail;

void MapHud::CachedIcons::ensureInitialized() {
    if (initialized) return;
    const AssetManager& assets = AssetManager::getInstance();
    // A bare chevron, deliberately NOT one of the rider shapes: the off-view track
    // pointer must not read as another rider sitting on the edge of the map. It
    // points UP unrotated, which is the same zero-heading convention the rider
    // markers use, so the rotation math is shared rather than offset by an icon's
    // own baked angle (location-arrow points up-RIGHT, and would be 45 degrees out).
    angleUp = assets.getIconSpriteIndex("angle-up");
    initialized = true;
}

MapHud::MapHud()
    : m_fTrackWidthScale(DEFAULT_TRACK_WIDTH_SCALE),  // Reordered to match header declaration order
      m_minX(0.0f), m_maxX(0.0f), m_minY(0.0f), m_maxY(0.0f),
      m_fTrackScale(1.0f), m_fBaseMapWidth(0.0f), m_fBaseMapHeight(0.0f), m_bHasTrackData(false),
      m_bRotateToPlayer(true), m_fLastRotationAngle(0.0f),
      m_fLastPlayerX(0.0f), m_fLastPlayerZ(0.0f),
      m_bShowOutline(true),
      m_fOutlineWidthScale(DEFAULT_OUTLINE_WIDTH_SCALE),
      m_bShowTrackMarkers(true),
      m_riderColorMode(RiderColorMode::RELATIVE_POS),
      m_labelMode(LabelMode::RACE_NUM),
      m_labelAnchor(LabelAnchor::BELOW),
      m_riderShapeIndex(1),  // Will be set properly via settings or resetToDefaults
      m_anchorPoint(AnchorPoint::TOP_RIGHT),
      m_fAnchorX(0.0f), m_fAnchorY(0.0f),
      m_bZoomEnabled(true),
      m_fZoomDistance(DEFAULT_ZOOM_DISTANCE),
      m_fMarkerScale(DEFAULT_MARKER_SCALE),
      m_fDetailScale(DEFAULT_DETAIL_SCALE),
      m_bAdaptiveDetail(true),
      m_fDetailBaseline(DEFAULT_DETAIL_BASELINE) {

    // Every trace slot draws its points from the one pool (map_hud_trace.cpp).
    // A full trace forgets its oldest riding, so each copy's limit is the
    // history it can show: alone, the fine one holds ~30 km (about 17 laps of
    // the 1.8 km track on the 5 Nov race tape), the coarse one, at half the
    // blocks, ~36 km, more than the whole-track view's quad cap draws.
    for (auto& slot : m_traceSlots) {
        slot.fine.bind(m_tracePool);
        slot.coarse.bind(m_tracePool, TRACE_COARSE_STEP, 1.5f, RideTrace::MAX_BLOCKS / 2);
        slot.best.bind(m_tracePool);   // one lap: small, so the pool takes from the others first
    }

    // One-time setup
    setDraggable(true);
    // Body card: this HUD draws a content BLOCK under its title, which is what the
    // themed card frames. Opt-in; see BaseHud::m_bContentCard.
    m_bContentCard = true;

    // Initialize map dimensions (will be adjusted when track data loads)
    m_fBaseMapHeight = MAP_HEIGHT;
    m_fBaseMapWidth = MAP_HEIGHT / UI_ASPECT_RATIO;

    // Pre-allocate memory for track segments, quads, and rider positions
    m_trackSegments.reserve(RESERVE_TRACK_SEGMENTS);
    m_riderPositions.reserve(GameLimits::MAX_CONNECTIONS);
    m_riderClickRegions.reserve(GameLimits::MAX_CONNECTIONS);
    m_quads.reserve(RESERVE_QUADS);
    m_strings.reserve(RESERVE_STRINGS);

    // Set texture base name for dynamic texture discovery
    setTextureBaseName("map_hud");

    // Set all configurable defaults (including anchor-based position)
    resetToDefaults();
}

void MapHud::update() {
    // OPTIMIZATION: Skip all processing when not visible
    if (!isVisibleAnySurface()) {
        clearDataDirty();
        clearLayoutDirty();
        return;
    }

    // Shaded sides follow Direct GL, which the player can switch (and a driver
    // can latch off) while nothing else about the map changes.
    if (m_bReliefSides && m_bRelief) {
        const bool sides = reliefSidesDraw();
        if (sides != m_reliefSidesSeen) {
            m_reliefSidesSeen = sides;
            setDataDirty();
        }
    }

    // Handle dirty flags using base class helper
    processDirtyFlags();

    // Check for click in spectator/replay mode to switch to different rider
    const PluginData& pluginData = PluginData::getInstance();
    int drawState = pluginData.getDrawState();
    bool canSwitchRider = (drawState == ViewState::SPECTATE || drawState == ViewState::REPLAY);

    if (canSwitchRider) {
        InputManager& input = InputManager::getInstance();
        if (input.getLeftButton().isClicked() && ownsClick()) {
            // Shift into build space so click-to-switch lands right when the map is
            // dragged to a different spot on the companion (no-op in-game).
            CursorPosition cursor = input.getCursorPosition();
            mapCursorToHudSpace(cursor.x, cursor.y);
            if (cursor.isValid && isPointInBounds(cursor.x, cursor.y)) {
                handleClick(cursor.x, cursor.y);
            }
        }
    }
}

bool MapHud::handleMouseInput(bool allowInput) {
    bool wasDragging = isDragging();
    bool result = BaseHud::handleMouseInput(allowInput);

    // If we just stopped dragging, update the anchor point
    if (wasDragging && !isDragging()) {
        updateAnchorFromCurrentPosition();
    }

    return result;
}

bool MapHud::handlesDataType(DataChangeType dataType) const {
    // Need to rebuild rider labels when standings/positions change
    // Also rebuild when tracked riders change (color/shape)
    return dataType == DataChangeType::Standings ||
           dataType == DataChangeType::SpectateTarget ||
           dataType == DataChangeType::TrackedRiders;
}

void MapHud::setTrackWidthScale(float scale) {
    // Clamp to valid range
    if (scale < MIN_TRACK_WIDTH_SCALE) scale = MIN_TRACK_WIDTH_SCALE;
    if (scale > MAX_TRACK_WIDTH_SCALE) scale = MAX_TRACK_WIDTH_SCALE;

    if (m_fTrackWidthScale != scale) {
        m_fTrackWidthScale = scale;
        setDataDirty();
    }
}

void MapHud::setZoomDistance(float meters) {
    // Clamp to valid range
    if (meters < MIN_ZOOM_DISTANCE) meters = MIN_ZOOM_DISTANCE;
    if (meters > MAX_ZOOM_DISTANCE) meters = MAX_ZOOM_DISTANCE;

    if (m_fZoomDistance != meters) {
        m_fZoomDistance = meters;
        setDataDirty();
    }
}

void MapHud::setMarkerScale(float scale) {
    // Clamp to valid range
    if (scale < MIN_MARKER_SCALE) scale = MIN_MARKER_SCALE;
    if (scale > MAX_MARKER_SCALE) scale = MAX_MARKER_SCALE;

    if (m_fMarkerScale != scale) {
        m_fMarkerScale = scale;
        setDataDirty();
    }
}

void MapHud::setRiderShape(int shapeIndex) {
    // Clamp to valid range (0=OFF, 1-N=shapes)
    int maxShape = static_cast<int>(AssetManager::getInstance().getIconCount());
    if (shapeIndex < 0) shapeIndex = 0;
    if (shapeIndex > maxShape) shapeIndex = maxShape;

    if (m_riderShapeIndex != shapeIndex) {
        m_riderShapeIndex = shapeIndex;
        setDataDirty();
    }
}

MapHud::AnchorPoint MapHud::calculateAnchorFromPosition() const {
    // Calculate center of HUD in screen space
    // Use (left + right) / 2 to handle cases where bounds are offset (e.g., negative left in rotation mode)
    float centerX = m_fOffsetX + (m_fBoundsLeft + m_fBoundsRight) / 2.0f;
    float centerY = m_fOffsetY + (m_fBoundsTop + m_fBoundsBottom) / 2.0f;

    // Determine which quadrant the HUD is in
    bool isRight = centerX > 0.5f;
    bool isBottom = centerY > 0.5f;

    if (!isBottom && isRight) {
        return AnchorPoint::TOP_RIGHT;
    } else if (!isBottom && !isRight) {
        return AnchorPoint::TOP_LEFT;
    } else if (isBottom && !isRight) {
        return AnchorPoint::BOTTOM_LEFT;
    } else {
        return AnchorPoint::BOTTOM_RIGHT;
    }
}

void MapHud::updateAnchorFromCurrentPosition() {
    // Update anchor point based on current position
    m_anchorPoint = calculateAnchorFromPosition();

    // Calculate and store the anchor position in screen space
    float width = m_fBoundsRight - m_fBoundsLeft;
    float height = m_fBoundsBottom - m_fBoundsTop;

    switch (m_anchorPoint) {
        case AnchorPoint::TOP_LEFT:
            m_fAnchorX = m_fOffsetX + m_fBoundsLeft;
            m_fAnchorY = m_fOffsetY + m_fBoundsTop;
            break;
        case AnchorPoint::TOP_RIGHT:
            m_fAnchorX = m_fOffsetX + m_fBoundsLeft + width;
            m_fAnchorY = m_fOffsetY + m_fBoundsTop;
            break;
        case AnchorPoint::BOTTOM_LEFT:
            m_fAnchorX = m_fOffsetX + m_fBoundsLeft;
            m_fAnchorY = m_fOffsetY + m_fBoundsTop + height;
            break;
        case AnchorPoint::BOTTOM_RIGHT:
            m_fAnchorX = m_fOffsetX + m_fBoundsLeft + width;
            m_fAnchorY = m_fOffsetY + m_fBoundsTop + height;
            break;
        default:
            DEBUG_WARN_F("Invalid anchor point: %d, defaulting to TOP_LEFT", static_cast<int>(m_anchorPoint));
            m_fAnchorX = m_fOffsetX + m_fBoundsLeft;
            m_fAnchorY = m_fOffsetY + m_fBoundsTop;
            break;
    }

    DEBUG_INFO_F("MapHud anchor updated: point=%d, position=(%.3f, %.3f)",
                 static_cast<int>(m_anchorPoint), m_fAnchorX, m_fAnchorY);
}

void MapHud::updatePositionFromAnchor() {
    // Calculate new offset to maintain anchor position with current dimensions
    float width = m_fBoundsRight - m_fBoundsLeft;
    float height = m_fBoundsBottom - m_fBoundsTop;

    float newOffsetX = m_fOffsetX;
    float newOffsetY = m_fOffsetY;

    switch (m_anchorPoint) {
        case AnchorPoint::TOP_LEFT:
            // Anchor at top-left - grows right and down
            newOffsetX = m_fAnchorX - m_fBoundsLeft;
            newOffsetY = m_fAnchorY - m_fBoundsTop;
            break;
        case AnchorPoint::TOP_RIGHT:
            // Anchor at top-right - grows left and down
            newOffsetX = m_fAnchorX - m_fBoundsLeft - width;
            newOffsetY = m_fAnchorY - m_fBoundsTop;
            break;
        case AnchorPoint::BOTTOM_LEFT:
            // Anchor at bottom-left - grows right and up
            newOffsetX = m_fAnchorX - m_fBoundsLeft;
            newOffsetY = m_fAnchorY - m_fBoundsTop - height;
            break;
        case AnchorPoint::BOTTOM_RIGHT:
            // Anchor at bottom-right - grows left and up
            newOffsetX = m_fAnchorX - m_fBoundsLeft - width;
            newOffsetY = m_fAnchorY - m_fBoundsTop - height;
            break;
        default:
            DEBUG_WARN_F("Invalid anchor point: %d, defaulting to TOP_LEFT", static_cast<int>(m_anchorPoint));
            newOffsetX = m_fAnchorX - m_fBoundsLeft;
            newOffsetY = m_fAnchorY - m_fBoundsTop;
            break;
    }

    // Update position if changed
    if (newOffsetX != m_fOffsetX || newOffsetY != m_fOffsetY) {
        setPosition(newOffsetX, newOffsetY);
        DEBUG_INFO_F("MapHud position updated from anchor: (%.3f, %.3f)", newOffsetX, newOffsetY);
    }
}

void MapHud::updateTrackData(int numSegments, const Unified::TrackSegment* segments, const float* raceData) {
    if (numSegments <= 0 || segments == nullptr) {
        DEBUG_WARN("MapHud: Invalid track data");
        return;
    }

    DEBUG_INFO_F("MapHud: Received %d track segments", numSegments);

    m_trackWay.reset();   // a new track: nobody is lost on it yet
    m_crashMarks.clear(); // nor has anyone gone down on it

    // Copy track segments
    m_trackSegments.clear();
    m_trackSegments.reserve(numSegments);
    for (int i = 0; i < numSegments; ++i) {
        m_trackSegments.push_back(segments[i]);
    }

    m_bHasTrackData = true;
    m_ribbonCacheValid = false;   // Cached ribbon quads belong to the old track
    m_worldRibbonValid = false;   // Cached world centerline belongs to the old track
    clearTraces();                // A trace belongs to the ground it was ridden on

    // Calculate track bounds and scale
    calculateTrackBounds();

    // The height profile (Height colour, Relief). A lap that ends where it
    // starts takes the data start's height from its last segment
    // (hud/track_height.h); an open track (a straight rhythm) has none to take.
    {
        float totalLength = 0.0f;
        for (const auto& s : m_trackSegments) totalLength += s.length;
        m_centerlineLength = totalLength;
        float endX = 0.0f, endY = 0.0f, endAngle = 0.0f;
        constexpr float CLOSED_WITHIN_METRES = 10.0f;
        const bool closed = centerlinePositionAt(totalLength, endX, endY, endAngle) &&
            std::hypot(endX - m_trackSegments[0].startX, endY - m_trackSegments[0].startY) < CLOSED_WITHIN_METRES;
        m_heights.build(m_trackSegments.data(), static_cast<int>(m_trackSegments.size()), closed);
    }

    // Resolve race markers (start/finish, splits, holeshot) to world coordinates.
    // Each entry is meters along the centerline; <=0 means "not present".
    for (auto& marker : m_raceMarkers) {
        marker.valid = false;
    }
    m_sfMeters = (raceData && raceData[0] > 0.0f) ? raceData[0] : -1.0f;
    if (raceData) {
        // The TrackCenterline API documents raceData as a float array but does
        // NOT specify its length. We trust the active game to deliver at least
        // RACE_MARKER_COUNT entries (verified empirically for current game
        // builds); older builds emitting a shorter array would be UB on the
        // unchecked indices below. Forwarding nullptr from the per-game export
        // is how to opt out (e.g. gpb_api.cpp does this until PiBoSo fixes
        // GP Bikes' raceData).
        for (int i = 0; i < RACE_MARKER_COUNT; ++i) {
            float meters = raceData[i];
            m_raceMarkers[i].meters = meters;
            if (meters > 0.0f && centerlinePositionAt(meters,
                                                     m_raceMarkers[i].worldX,
                                                     m_raceMarkers[i].worldY,
                                                     m_raceMarkers[i].angleDeg)) {
                m_raceMarkers[i].valid = true;
            }
        }
        // Log only the markers we actually validated, so we don't print
        // uninitialized memory if the upstream array is shorter than expected.
        DEBUG_INFO_F("MapHud: Race markers - S/F=%s split1=%s split2=%s holeshot=%s",
                     m_raceMarkers[MARKER_SF].valid       ? "set" : "n/a",
                     m_raceMarkers[MARKER_SPLIT_1].valid  ? "set" : "n/a",
                     m_raceMarkers[MARKER_SPLIT_2].valid  ? "set" : "n/a",
                     m_raceMarkers[MARKER_HOLESHOT].valid ? "set" : "n/a");
    }

    // Trigger rebuild
    setDataDirty();
}

bool MapHud::centerlinePositionAt(float meters, float& outX, float& outY, float& outAngleDeg) const {
    if (m_trackSegments.empty() || meters < 0.0f) {
        return false;
    }

    float accumulated = 0.0f;
    float currentX = m_trackSegments[0].startX;
    float currentY = m_trackSegments[0].startY;
    float currentAngle = m_trackSegments[0].angle;  // degrees, 0 = north

    for (const auto& segment : m_trackSegments) {
        float segLen = segment.length;
        if (accumulated + segLen >= meters) {
            // Target lies within this segment
            float offset = meters - accumulated;

            // Exact position/heading at the target offset (straight or arc).
            outX = currentX;
            outY = currentY;
            outAngleDeg = currentAngle;
            float radius = (segment.type == TrackSegmentType::STRAIGHT) ? 0.0f : segment.radius;
            advanceAlongArc(outX, outY, outAngleDeg, radius, offset);
            return true;
        }

        // Advance to end of this segment (exact, straight or arc)
        float radius = (segment.type == TrackSegmentType::STRAIGHT) ? 0.0f : segment.radius;
        advanceAlongArc(currentX, currentY, currentAngle, radius, segLen);
        accumulated += segLen;
    }

    // meters past end of track
    return false;
}

void MapHud::updateRiderPositions(int numVehicles, const Unified::TrackPositionData* positions) {
    if (numVehicles <= 0 || positions == nullptr) {
        m_riderPositions.clear();
        return;
    }

    // Copy rider positions (fast operation - runs at high frequency)
    // Use assign() for better performance - single allocation instead of multiple push_back calls
    m_riderPositions.assign(positions, positions + numVehicles);
    recordTrace();   // the Player's line records even while Trace is Off
    updateTrackWay();
    recordCrashMarks();   // recorded while the marks are off too, as the Trace

    // Mark data as dirty to trigger render update
    setDataDirty();
}

void MapHud::calculateTrackBounds() {
    if (m_trackSegments.empty()) {
        return;
    }

    using namespace PluginConstants::Math;

    // Initialize bounds with first segment start position
    m_minX = m_maxX = m_trackSegments[0].startX;
    m_minY = m_maxY = m_trackSegments[0].startY;

    // Calculate bounds by traversing all segments
    float currentX = m_trackSegments[0].startX;
    float currentY = m_trackSegments[0].startY;
    float currentAngle = m_trackSegments[0].angle;

    for (const auto& segment : m_trackSegments) {
        // Update bounds with current position
        m_minX = std::min(m_minX, currentX);
        m_maxX = std::max(m_maxX, currentX);
        m_minY = std::min(m_minY, currentY);
        m_maxY = std::max(m_maxY, currentY);

        // Calculate end position based on segment type
        if (segment.type == TrackSegmentType::STRAIGHT) {
            // Straight segment
            float angleRad = currentAngle * DEG_TO_RAD;
            float dx = std::sin(angleRad) * segment.length;
            float dy = std::cos(angleRad) * segment.length;
            currentX += dx;
            currentY += dy;
        } else {
            // Curved segment - simple stepping approach
            float segRadius = segment.radius;
            float arcLength = segment.length;
            float absRadius = std::abs(segRadius);

            // Safety: Skip curved segments with invalid radius to avoid division by zero
            if (absRadius < 0.01f) {
                DEBUG_WARN_F("MapHud: Curved segment with invalid radius %.3f, skipping", segRadius);
                continue;
            }

            // Sample points along the curve for accurate bounds, using the exact arc
            // geometry (same as the ribbon/markers). Fixed 2m sampling step - bounds
            // don't need to track LOD (computed once at track-load and must not
            // depend on a setting that can change later).
            constexpr float BOUNDS_SAMPLE_STEP_METERS = 2.0f;
            int numSamples = std::max(3, static_cast<int>(arcLength / BOUNDS_SAMPLE_STEP_METERS));
            float stepLength = arcLength / numSamples;

            for (int i = 1; i <= numSamples; ++i) {
                float tempX = currentX, tempY = currentY, tempAngle = currentAngle;
                advanceAlongArc(tempX, tempY, tempAngle, segRadius, stepLength * i);

                m_minX = std::min(m_minX, tempX);
                m_maxX = std::max(m_maxX, tempX);
                m_minY = std::min(m_minY, tempY);
                m_maxY = std::max(m_maxY, tempY);
            }

            // Advance current position and angle to the end of the curve (exact).
            advanceAlongArc(currentX, currentY, currentAngle, segRadius, arcLength);
        }

        // Update bounds with end position
        m_minX = std::min(m_minX, currentX);
        m_maxX = std::max(m_maxX, currentX);
        m_minY = std::min(m_minY, currentY);
        m_maxY = std::max(m_maxY, currentY);
    }

    // Add padding (5% of track size)
    float paddingX = (m_maxX - m_minX) * 0.05f;
    float paddingY = (m_maxY - m_minY) * 0.05f;
    m_minX -= paddingX;
    m_maxX += paddingX;
    m_minY -= paddingY;
    m_maxY += paddingY;

    // Calculate scale to fit track in map area and adjust map dimensions to track proportions
    float trackWidth = m_maxX - m_minX;
    float trackHeight = m_maxY - m_minY;

    // Safety: Validate track dimensions to avoid division by zero
    // Use minimum threshold of 0.1 meters (tracks should be much larger)
    if (trackWidth < 0.1f || trackHeight < 0.1f) {
        DEBUG_WARN_F("MapHud: Invalid track dimensions (%.2f x %.2f), using defaults", trackWidth, trackHeight);
        m_fBaseMapWidth = MAP_HEIGHT / UI_ASPECT_RATIO;
        m_fBaseMapHeight = MAP_HEIGHT;
        m_fTrackScale = 1.0f;
        return;
    }

    float trackAspectRatio = trackWidth / trackHeight;

    // Start with maximum height and calculate width based on track proportions
    // Account for UI_ASPECT_RATIO to maintain square pixels
    float maxMapHeight = MAP_HEIGHT;
    float maxMapWidth = MAP_HEIGHT / UI_ASPECT_RATIO;

    // Determine if track is limited by width or height
    if (trackAspectRatio > 1.0f) {
        // Track is wider than tall - may need to use full width and reduce height
        m_fBaseMapWidth = maxMapWidth;
        // Calculate height needed to maintain track proportions with square pixels
        // Account for UI_ASPECT_RATIO: screen coords are stretched, so we need to adjust
        float screenHeightForTrack = (m_fBaseMapWidth * UI_ASPECT_RATIO) / trackAspectRatio;
        m_fBaseMapHeight = std::min(screenHeightForTrack, maxMapHeight);

        // Calculate scale based on the limiting dimension
        float scaleX = m_fBaseMapWidth / trackWidth;
        float scaleY = m_fBaseMapHeight / trackHeight;
        m_fTrackScale = std::min(scaleX, scaleY);
    } else {
        // Track is taller than wide (or square) - use full height and adjust width
        m_fBaseMapHeight = maxMapHeight;
        // Calculate width needed to maintain track proportions with square pixels
        // Account for UI_ASPECT_RATIO: screen coords are stretched, so we need to adjust
        m_fBaseMapWidth = (m_fBaseMapHeight * trackAspectRatio) / UI_ASPECT_RATIO;
        m_fBaseMapWidth = std::min(m_fBaseMapWidth, maxMapWidth);

        // Calculate scale based on the limiting dimension
        float scaleX = m_fBaseMapWidth / trackWidth;
        float scaleY = m_fBaseMapHeight / trackHeight;
        m_fTrackScale = std::min(scaleX, scaleY);
    }

    DEBUG_INFO_F("MapHud: Track bounds: X[%.1f, %.1f], Y[%.1f, %.1f], aspect: %.2f, baseMapWidth: %.3f, scale: %.6f",
                 m_minX, m_maxX, m_minY, m_maxY, trackAspectRatio, m_fBaseMapWidth, m_fTrackScale);
}

void MapHud::resetToDefaults() {
    m_bVisible = true;
    m_bShowTitle = false;
    setTextureVariant(0);  // No texture by default
    m_fBackgroundOpacity = 0.0f;  // Transparent by default
    setScale(1.0f);
    m_anchorPoint = AnchorPoint::TOP_RIGHT;
    m_fAnchorX = DefaultSlots::rightEdge();   // one cell clear of the Toggles strip
    m_fAnchorY = 0.0113039f;
    m_bRotateToPlayer = true;
    m_bShowOutline = true;  // Enable outline by default
    m_fOutlineWidthScale = DEFAULT_OUTLINE_WIDTH_SCALE;
    m_bShowTrackMarkers = true;  // Show S/F, sector markers and segment lines by default
    setTraceMode(TraceMode::OFF);
    m_riderColorMode = RiderColorMode::RELATIVE_POS;  // Default to relative position coloring
    m_traceColour = TraceColour::RIDER;
    m_traceLaps = TraceLaps::ALL;
    m_reference = PbGapTracker::Ref::SESSION_PB;
    m_referenceDefault = true;
    m_tiltDeg = 30;
    m_bHeightColor = false;
    m_bShowGhost = false;
    m_bShowCrashMarks = false;
    m_fCrashMarkSize = DEFAULT_CRASH_MARK_SIZE;
    m_bRelief = false;
    m_bReliefSides = false;
    m_labelMode = LabelMode::RACE_NUM;
    m_labelAnchor = LabelAnchor::BELOW;
    m_riderShapeIndex = getShapeIndexByFilename(DEFAULT_RIDER_ICON);
    m_fTrackWidthScale = DEFAULT_TRACK_WIDTH_SCALE;
    m_bZoomEnabled = true;  // Follow
    m_fZoomDistance = DEFAULT_ZOOM_DISTANCE;
    m_bAdaptiveRange = false;
    m_fMarkerScale = DEFAULT_MARKER_SCALE;
    m_fDetailScale = DEFAULT_DETAIL_SCALE;
    m_bAdaptiveDetail = true;
    m_fDetailBaseline = DEFAULT_DETAIL_BASELINE;
    // Reset bounds to trigger "first rebuild" behavior in rebuildRenderData
    // This ensures position is recalculated from anchor values
    setBounds(0.0f, 0.0f, 0.0f, 0.0f);
    setDataDirty();
}

void MapHud::handleClick(float mouseX, float mouseY) {
    // Check if click is within any rider marker region
    for (const auto& region : m_riderClickRegions) {
        if (isPointInRect(mouseX, mouseY, region.x, region.y, region.width, region.height)) {
            DEBUG_INFO_F("MapHud: Switching to rider #%d", region.raceNum);
            PluginManager::getInstance().requestSpectateRider(region.raceNum);
            return;  // Only process one click
        }
    }
}

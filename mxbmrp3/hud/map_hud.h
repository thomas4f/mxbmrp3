// ============================================================================
// hud/map_hud.h
// Map HUD that displays track layout and rider positions
// ============================================================================
#pragma once

#include "base_hud.h"
#include "marker_label.h"
#include "track_marker_layout.h"
#include "track_way_hint.h"
#include "crash_marks.h"
#include "track_height.h"
#include "trace_colour.h"
#include "rider_flag_icons.h"
#include "../core/pb_gap_tracker.h"
#include "map_hud_ribbon_keys.h"
#include "../core/ride_trace.h"
#include "hud_defaults.h"
#include "../game/unified_types.h"
#include "../core/i18n.h"
#include <algorithm>
#include <array>
#include <vector>

struct RaceEntryData;
struct TrackedRiderConfig;
class RunningOrder;

class MapHud : public BaseHud {
public:
    // Pre-calculated rotation values to avoid redundant trig in tight loops
    struct RotationCache {
        float angle = 0.0f;      // Original angle in degrees (needed for yaw adjustment)
        float cosAngle = 1.0f;   // cos(angle) - 1.0 means no rotation (identity)
        float sinAngle = 0.0f;   // sin(angle) - 0.0 means no rotation (identity)
        bool hasRotation = false;
    };

    MapHud();

    void update() override;
    bool handlesDataType(DataChangeType dataType) const override;
    const char* getIconName() const override { return "hud-map"; }
    void resetToDefaults();

    // Override mouse input to update anchor when dragging ends
    bool handleMouseInput(bool allowInput = true) override;

    // Update track centerline data
    // raceData: float array [S/F, split1, split2, holeshot] in meters along centerline,
    // or nullptr if unavailable.
    void updateTrackData(int numSegments, const Unified::TrackSegment* segments, const float* raceData);

    // Update rider positions (called frequently - must be fast)
    void updateRiderPositions(int numVehicles, const Unified::TrackPositionData* positions);

    // The player leaving the pits (RunInit): the "this way" trail, until back on
    // the track or riding its way (track_way_hint.h). Not on the grid.
    void armTrackWay();

    // Rotation mode - rotate map so local player always points up
    void setRotateToPlayer(bool rotate) {
        if (m_bRotateToPlayer != rotate) {
            m_bRotateToPlayer = rotate;
            setDataDirty();
        }
    }
    bool getRotateToPlayer() const { return m_bRotateToPlayer; }

    // Track outline toggle - show white outline around black track
    void setShowOutline(bool show) {
        if (m_bShowOutline != show) {
            m_bShowOutline = show;
            setDataDirty();
        }
    }
    bool getShowOutline() const { return m_bShowOutline; }

    // Outline width scale — scales the visible RIM (the part of the outline pass
    // that sticks out past the fill), not the whole outline ribbon: 100% is the
    // classic look (rim = 0.4x track width), 50% a thin edge, 300% a fat border.
    // Shares one settings control with the on/off ("Off" sits below the minimum,
    // like the zoom Range control).
    void setOutlineWidthScale(float scale) {
        scale = (scale < MIN_OUTLINE_WIDTH_SCALE) ? MIN_OUTLINE_WIDTH_SCALE
              : (scale > MAX_OUTLINE_WIDTH_SCALE) ? MAX_OUTLINE_WIDTH_SCALE : scale;
        if (m_fOutlineWidthScale != scale) {
            m_fOutlineWidthScale = scale;
            setDataDirty();
        }
    }
    float getOutlineWidthScale() const { return m_fOutlineWidthScale; }

    // 100% is the classic rim; the default ships at a slimmer 50%.
    static constexpr float DEFAULT_OUTLINE_WIDTH_SCALE = 0.5f;
    static constexpr float MIN_OUTLINE_WIDTH_SCALE = 0.25f;
    static constexpr float MAX_OUTLINE_WIDTH_SCALE = 3.0f;

    // Track markers toggle - show S/F, sector/split markers and segment-timer lines.
    // Off leaves just the track ribbon and rider markers. Not part of the ribbon cache
    // (these draw after renderTrack), so it does not belong in TrackRibbonKey.
    void setShowTrackMarkers(bool show) {
        if (m_bShowTrackMarkers != show) {
            m_bShowTrackMarkers = show;
            setDataDirty();
        }
    }
    bool getShowTrackMarkers() const { return m_bShowTrackMarkers; }

    // Trace - lines of where riders have ridden this session, in world
    // coordinates (not along the track), drawn on the map under the riders.
    // Mainly for freeride. PLAYER is the rider the map follows (you, or whoever
    // you spectate), as Standings' "Player" reference; TRACKED is every tracked
    // rider on the server, each in their tracked colour. Off by default. The
    // Player's line is recorded in every mode, Off included, so it is there
    // when Trace is switched on; tracked riders only while the mode draws them.
    enum class TraceMode : uint8_t { OFF = 0, PLAYER, TRACKED, PLAYER_TRACKED, COUNT };
    void setTraceMode(TraceMode mode);
    TraceMode getTraceMode() const { return m_traceMode; }
    // Which laps the Trace draws (Thomas's card pick, 28 Dec): ALL; LATEST, the
    // lap in progress and the one before it (so the line never goes empty at
    // the line); BEST, each rider's own best valid lap this session, kept as a
    // copy of its own. Where there are no laps (freeride) or no best yet, all.
    enum class TraceLaps : uint8_t { ALL = 0, LATEST, BEST, COUNT };
    void setTraceLaps(TraceLaps laps) {
        if (m_traceLaps != laps) {
            m_traceLaps = laps;
            refreshTraceSpeedRange();
            setDataDirty();
        }
    }
    TraceLaps getTraceLaps() const { return m_traceLaps; }

    // Rider color mode - how to color other riders on the map
    enum class RiderColorMode {
        UNIFORM = 0,        // Accent color for all riders
        BRAND = 1,          // Bike brand colors
        RELATIVE_POS = 2    // Color based on position relative to player
    };

    void setRiderColorMode(RiderColorMode mode) {
        if (m_riderColorMode != mode) {
            m_riderColorMode = mode;
            setDataDirty();
        }
    }
    RiderColorMode getRiderColorMode() const { return m_riderColorMode; }

    // Trace colour: what the Trace's lines show (hud/trace_colour.h). RIDER:
    // the Player in Accent, tracked riders in their own colours. SPEED: slow
    // to fast. LAP_DELTA: gaining (green) or losing (red) on the Reference lap,
    // tracked riders on their own laps (FieldLapTraces). Every point keeps both
    // speed and delta, so switching recolours what is already ridden. It took
    // over the track's lap delta tint (Thomas, 28 Dec): one colour at a time,
    // and Height colour has the track to itself.
    enum class TraceColour : uint8_t { RIDER = 0, SPEED, LAP_DELTA, COUNT };
    void setTraceColour(TraceColour colour) {
        if (m_traceColour != colour) {
            m_traceColour = colour;
            refreshTraceSpeedRange();
            setDataDirty();
        }
    }
    TraceColour getTraceColour() const { return m_traceColour; }

    // Gap reference: the lap the Trace's lap delta compares against and the
    // Ghost rides, General's while it follows Default (hud_defaults.h), as the
    // Gap Bar's (SettingsLayoutContext::addReferenceControl).
    PbGapTracker::Ref reference() const { return HudDefaults::reference(m_referenceDefault, m_reference); }
    // Whether anything rides it now; the Map tab greys the row when not.
    bool referenceInUse() const {
        return m_bShowGhost || (m_traceMode != TraceMode::OFF && m_traceColour == TraceColour::LAP_DELTA);
    }
    void setGapReference(bool followDefault, PbGapTracker::Ref ref) {
        if (m_referenceDefault != followDefault || m_reference != ref) {
            m_referenceDefault = followDefault;
            m_reference = ref;
            setDataDirty();
        }
    }

    // Tilt: how far the zoomed map is laid on the ground, in degrees from
    // straight down. 0 is the flat map; more lays it down further, seen from
    // above and behind, farther track smaller, the rider below the centre with
    // the track ahead running into the distance, like a racing game's minimap.
    // Zoomed only: with Mode Overview the map is flat whatever this says. See
    // map_hud_view.cpp.
    static constexpr int MAX_TILT_DEG = 50;
    static constexpr int TILT_STEP_DEG = 5;
    void setTilt(int degrees) {
        // Snapped to the step, so a hand-edited INI value still steps 5, 10, ...
        degrees = std::clamp(degrees, 0, MAX_TILT_DEG);
        degrees = (degrees + TILT_STEP_DEG / 2) / TILT_STEP_DEG * TILT_STEP_DEG;
        if (m_tiltDeg != degrees) {
            m_tiltDeg = degrees;
            setDataDirty();
        }
    }
    int getTilt() const { return m_tiltDeg; }

    // Height: the track's own height along its centerline, as the game sends it
    // with the centerline (hud/track_height.h; nothing is learned from riders and
    // no track file is read). Three independent switches, all off by default:
    //  - Height colour: the fill shades toward light grey as the track
    //    climbs, lowest point to highest.
    //  - Relief: the tilted map rises and falls with the track. Only where Tilt
    //    applies (Follow, Tilt above Off); the track, its markers, the riders
    //    and the Trace follow it.
    //  - Shaded sides: Relief's track stands on walls in the Muted colour. Each wall is a
    //    quad the game's own renderer is paid for, so it draws only while
    //    Direct GL does the drawing (reliefSidesDraw()).
    // A track with under a metre of height (TrackHeightProfile) draws as before.
    void setHeightColor(bool on) {
        if (m_bHeightColor != on) {
            m_bHeightColor = on;
            setDataDirty();
        }
    }
    bool getHeightColor() const { return m_bHeightColor; }

    // Ghost: an icon where the reference lap was at this point of the display
    // rider's lap, on the track's centre line (renderGhost). Rides the Reference
    // lap (reference()).
    void setShowGhost(bool on) {
        if (m_bShowGhost != on) {
            m_bShowGhost = on;
            setDataDirty();
        }
    }
    bool getShowGhost() const { return m_bShowGhost; }
    // Crash marks: an X where the followed rider went down this session
    // (crash_marks.h, map_hud_crash.cpp). Size, of the rider marker's, is INI-only
    // (crashMarkSize); the setter clamps a hand-edited value.
    void setShowCrashMarks(bool on) {
        if (m_bShowCrashMarks != on) {
            m_bShowCrashMarks = on;
            setDataDirty();
        }
    }
    bool getShowCrashMarks() const { return m_bShowCrashMarks; }
    static constexpr float MIN_CRASH_MARK_SIZE = 0.25f;
    static constexpr float MAX_CRASH_MARK_SIZE = 2.0f;
    static constexpr float DEFAULT_CRASH_MARK_SIZE = 0.75f;
    void setCrashMarkSize(float size) {
        m_fCrashMarkSize = std::clamp(size, MIN_CRASH_MARK_SIZE, MAX_CRASH_MARK_SIZE);
        setDataDirty();
    }
    float getCrashMarkSize() const { return m_fCrashMarkSize; }
    void setRelief(bool on) {
        if (m_bRelief != on) {
            m_bRelief = on;
            setDataDirty();
        }
    }
    bool getRelief() const { return m_bRelief; }
    void setReliefSides(bool on) {
        if (m_bReliefSides != on) {
            m_bReliefSides = on;
            setDataDirty();
        }
    }
    bool getReliefSides() const { return m_bReliefSides; }
    // Height drawn this many times its real size against the ground, so a hill
    // of a few metres shows on a map a hundred metres across.
    static constexpr float RELIEF_EXAGGERATION = 2.0f;
    // Track line width scale (percentage multiplier, 0.5-3.0)
    void setTrackWidthScale(float scale);
    float getTrackWidthScale() const { return m_fTrackWidthScale; }

    // Rider label display mode
    // Shared with MapHud/RadarHud/GapBarHud — see hud/marker_label.h
    using LabelMode = MarkerLabel::Mode;

    void setLabelMode(LabelMode mode) {
        if (m_labelMode != mode) {
            m_labelMode = mode;
            setDataDirty();
        }
    }
    LabelMode getLabelMode() const { return m_labelMode; }

    // Where the rider label sits relative to the icon (INI-only, no UI).
    // An alias of the shared enum, exactly as LabelMode is: the placement it names
    // is carried out by MarkerLabel::place() for all three marker HUDs, and existing
    // call sites (MapHud::LabelAnchor::LEFT) and the serde keep working unchanged.
    using LabelAnchor = MarkerLabel::Anchor;

    void setLabelAnchor(LabelAnchor anchor) {
        if (m_labelAnchor != anchor) {
            m_labelAnchor = anchor;
            setDataDirty();
        }
    }
    LabelAnchor getLabelAnchor() const { return m_labelAnchor; }

    // Rider shape index (0=OFF, 1-N=icons from AssetManager)
    void setRiderShape(int shapeIndex);
    int getRiderShape() const { return m_riderShapeIndex; }

    // Anchor point for positioning (determines how map grows when dimensions change)
    enum class AnchorPoint {
        TOP_LEFT = 0,
        TOP_RIGHT = 1,
        BOTTOM_LEFT = 2,
        BOTTOM_RIGHT = 3
    };

    void setAnchorPoint(AnchorPoint anchor) { m_anchorPoint = anchor; }
    AnchorPoint getAnchorPoint() const { return m_anchorPoint; }

    // Update position based on anchor point (call after dimension changes)
    void updatePositionFromAnchor();

    // Public constants for settings UI
    static constexpr float DEFAULT_TRACK_WIDTH_SCALE = 1.5f;  // Default 150%
    static constexpr float MIN_TRACK_WIDTH_SCALE = 0.5f;      // Min 50%
    static constexpr float MAX_TRACK_WIDTH_SCALE = 3.0f;      // Max 300%

    // Zoom mode constants (Range setting)
    static constexpr float DEFAULT_ZOOM_DISTANCE = 100.0f;   // Default when zoom first enabled
    static constexpr float MIN_ZOOM_DISTANCE = 50.0f;        // Min 50 meters
    static constexpr float MAX_ZOOM_DISTANCE = 500.0f;       // Max 500 meters

    // Marker scale constants (independent icon/label scaling)
    static constexpr float DEFAULT_MARKER_SCALE = 1.0f;      // Default 100%
    static constexpr float MIN_MARKER_SCALE = 0.5f;          // Min 50%
    static constexpr float MAX_MARKER_SCALE = 3.0f;          // Max 300%

    // Track detail — controls ribbon subdivision density (quad count).
    //
    // Two independent knobs:
    //  * Detail scale 20-200% — quad DENSITY scales linearly with the
    //    percentage (200% emits ~10x the ribbon quads of 20%). This is the
    //    user's CPU/GPU budget dial: the game re-renders every emitted quad on
    //    every frame, so at very high frame rates (300-400 fps) quad count is
    //    the fps-proportional cost, and a percentage gives real granularity
    //    (and matches the other % knobs).
    //  * Adaptive (default ON) — density is normalized in SCREEN space (a
    //    target on-screen step between quads), so a long/windy track gets the
    //    same visual density — and roughly the same quad count — as a short
    //    one at the same scale. OFF = fixed meters-per-quad, predictable in
    //    world units regardless of how big the track draws.
    //
    // The mapping from scale to density is anchored by DETAIL_BASELINE (an
    // INI-only multiplier, default 1.0): 100% at baseline 1.0 is the density a
    // legacy `detail=AUTO` INI migrates to; fixed-mode 200% is 1.0m (legacy HIGH).
    static constexpr float MIN_DETAIL_SCALE = 0.2f;
    static constexpr float MAX_DETAIL_SCALE = 2.0f;
    // Default is deliberately LEANER than the 100% a legacy AUTO maps to: 50%
    // halves the default quad budget with little visible difference at the
    // default map size. Legacy `detail=AUTO` INIs migrate to 100%, not this
    // default, so upgraders keep their exact look.
    static constexpr float DEFAULT_DETAIL_SCALE = 0.5f;
    static constexpr float MIN_DETAIL_BASELINE = 0.25f;
    static constexpr float MAX_DETAIL_BASELINE = 4.0f;
    static constexpr float DEFAULT_DETAIL_BASELINE = 1.0f;

    void setDetailScale(float scale) {
        scale = (scale < MIN_DETAIL_SCALE) ? MIN_DETAIL_SCALE
              : (scale > MAX_DETAIL_SCALE) ? MAX_DETAIL_SCALE : scale;
        if (m_fDetailScale != scale) {
            m_fDetailScale = scale;
            setDataDirty();
        }
    }
    float getDetailScale() const { return m_fDetailScale; }

    void setAdaptiveDetail(bool adaptive) {
        if (m_bAdaptiveDetail != adaptive) {
            m_bAdaptiveDetail = adaptive;
            setDataDirty();
        }
    }
    bool getAdaptiveDetail() const { return m_bAdaptiveDetail; }

    void setDetailBaseline(float baseline) {
        baseline = (baseline < MIN_DETAIL_BASELINE) ? MIN_DETAIL_BASELINE
                 : (baseline > MAX_DETAIL_BASELINE) ? MAX_DETAIL_BASELINE : baseline;
        if (m_fDetailBaseline != baseline) {
            m_fDetailBaseline = baseline;
            setDataDirty();
        }
    }
    float getDetailBaseline() const { return m_fDetailBaseline; }

    // Zoom mode - follow player showing limited track distance
    void setZoomEnabled(bool enabled) {
        if (m_bZoomEnabled != enabled) {
            m_bZoomEnabled = enabled;
            setDataDirty();
        }
    }
    bool getZoomEnabled() const { return m_bZoomEnabled; }

    void setZoomDistance(float meters);
    float getZoomDistance() const { return m_fZoomDistance; }

    // Adaptive range: Follow shows more ground the faster the rider goes - Range
    // up to ADAPTIVE_RANGE_SLOW, rising to ADAPTIVE_RANGE_MAX x Range (never
    // past MAX_ZOOM_DISTANCE) by
    // ADAPTIVE_RANGE_FAST, eased over ADAPTIVE_RANGE_EASE_US so it breathes
    // rather than twitches. See updateRangeNow().
    static constexpr float ADAPTIVE_RANGE_MAX = 2.0f;
    static constexpr float ADAPTIVE_RANGE_SLOW = 30.0f / 3.6f;    // m/s
    static constexpr float ADAPTIVE_RANGE_FAST = 120.0f / 3.6f;   // m/s
    static constexpr long long ADAPTIVE_RANGE_EASE_US = 600000;
    void setAdaptiveRange(bool on) {
        if (m_bAdaptiveRange != on) {
            m_bAdaptiveRange = on;
            setDataDirty();
        }
    }
    bool getAdaptiveRange() const { return m_bAdaptiveRange; }

    // Marker scale - independently scale rider icons and labels
    void setMarkerScale(float scale);
    float getMarkerScale() const { return m_fMarkerScale; }

    // Allow SettingsHud and SettingsManager to access private members
    friend class SettingsHud;
    friend class SettingsManager;
    // Test-only: how the trace quads lean (test_hooks_lap_delta.cpp).
    friend int MXBMRP3_Test_MapTraceTonesImpl(int*, int*, int*);
    friend int MXBMRP3_Test_MapTraceLapsImpl(int, int*, int*);
    friend void MXBMRP3_Test_MapTraceSettingsImpl(int*, int*, int*);
    // Test-only: reads the ribbon cache and the clip rect (test_hooks_map_view.cpp).
    friend int MXBMRP3_Test_MapViewQuadsImpl(float*, int*, int*, float*);
    // Test-only: the rotation the map turns by (test_hooks_map_view.cpp).
    friend float MXBMRP3_Test_MapRotationAngleImpl();
    friend int MXBMRP3_Test_MapTraceStatsImpl(long long*, long long*, long long*, long long*, double*);
    friend int MXBMRP3_Test_MapTracedRidersImpl();
    // Test-only: the relief the last rebuild drew with (test_hooks_map_view.cpp).
    friend int MXBMRP3_Test_MapHeightStatsImpl(float*, float*, float*, int*, int*);
    friend float MXBMRP3_Test_MapLiftYImpl(int, float);
    friend int MXBMRP3_Test_MapReliefRiderImpl(int, float*, float*);
    friend int MXBMRP3_Test_MapGhostImpl(float*, float*, float*, float*, unsigned long*);
    friend int MXBMRP3_Test_MapGhostPoseImpl(float*, float*, float*);
    friend int MXBMRP3_Test_MapTrackWayImpl(int*, unsigned long*, int*, float*, float*);
    friend int MXBMRP3_Test_MapCrashMarksImpl(float*, int, unsigned long*, float*, int*, float*);
    friend int MXBMRP3_Test_MapReliefSfImpl(float*, float*);
    friend int MXBMRP3_Test_MapFillYImpl(unsigned long*, float*);
    friend int MXBMRP3_Test_MapWallsOutsideImpl(int*);
    friend int MXBMRP3_Test_MapTraceOffRibbonImpl(int*, int*, int*);
    friend int MXBMRP3_Test_MapTraceHeightsImpl(int, float*, float*, float*);

protected:
    void rebuildRenderData() override;
    // Note: rebuildLayout() uses base class default (full rebuild)
    // This is appropriate for HUDs with many dynamically-generated quads

private:
    // Click region for rider selection (spectator switching)
    struct RiderClickRegion {
        float x, y, width, height;
        int raceNum;
    };

    // Track segment storage
    // The centreline arrives once per session via updateTrackData.
    // raw-cache: input to the ribbon caches; PluginData never stores track geometry.
    std::vector<Unified::TrackSegment> m_trackSegments;
    float m_centerlineLength = 0.0f;   // their total length, metres

    // Race marker layout (fixed size for the supported games)
    static constexpr int RACE_MARKER_COUNT = 4;
    enum RaceMarkerSlot { MARKER_SF = 0, MARKER_SPLIT_1 = 1, MARKER_SPLIT_2 = 2, MARKER_HOLESHOT = 3 };

    // Resolved world position for a single race marker, computed once on track update
    struct RaceMarker {
        bool valid = false;     // false if input was missing or out of range
        float meters = 0.0f;    // along the centerline from the data start (its height: m_heights)
        float worldX = 0.0f;
        float worldY = 0.0f;
        float angleDeg = 0.0f;  // tangent angle at this point (heading along track)
    };
    std::array<RaceMarker, RACE_MARKER_COUNT> m_raceMarkers{};

    // Start/finish position in centerline meters (raceData[0]); -1 if not provided.
    // Used to map a segment boundary's S/F-relative trackPos back to centerline
    // meters for rendering (the player's trackPos is 0 at S/F, not at meters 0).
    float m_sfMeters = -1.0f;

    // Rider position storage (updated frequently)
    // Pushed whole by HudManager::updateRiderPositions; assign() replaces it each batch.
    // raw-cache: the map plots riders in world space, and handleRaceTrackPosition drops
    // posX/posY/posZ/yaw before PluginData sees them — there is no other source.
    std::vector<Unified::TrackPositionData> m_riderPositions;
    TrackWayHint m_trackWay;        // the "this way" trail, on or off (map_hud_way.cpp)
    int m_trackWayRaceNum = -1;     // the display rider it was decided for
    CrashMarks m_crashMarks;        // where the display rider went down this session

    // Click regions for rider selection (populated during renderRiders)
    std::vector<RiderClickRegion> m_riderClickRegions;

    // Map rendering configuration
    static constexpr float MAP_HEIGHT = 0.33f;  // Map height as fraction of screen (0.33 = 33%)
    static constexpr float MAP_PADDING = 0.01f;  // Padding from screen edge

    // Configurable track line width scale (percentage multiplier)
    float m_fTrackWidthScale;

    // Memory reservation sizes (optimize initial allocation)
    static constexpr size_t RESERVE_TRACK_SEGMENTS = 200;  // Typical track has 100-200 segments
    static constexpr size_t RESERVE_QUADS = 1000;          // 1 background + ~400-1000 track pixels (2x density)
    static constexpr size_t RESERVE_STRINGS = 60;          // Title + optional message + rider labels

    // Map bounds (calculated from track data)
    float m_minX, m_maxX, m_minY, m_maxY;
    float m_fTrackScale;     // Scale factor to fit track in map area
    float m_fBaseMapWidth;   // Base (unscaled) map width
    float m_fBaseMapHeight;  // Base (unscaled) map height
    bool m_bHasTrackData;

    // WHERE THE MAP AREA SITS INSIDE THE PANEL, from the engine's plan: the frame's
    // clearance, the caption row and the card's border, on both axes. Set once in
    // rebuildRenderData() and read by every site that converts a world point to a
    // screen point (map_hud_track.cpp, map_hud_riders.cpp).
    //
    // One owner, both axes: a per-site spelling of "how far down does the title push
    // us" covers the Y axis only, and content that runs to the panel's own edges has
    // a themed frame drawn over the track.
    float m_fContentDX = 0.0f;
    float m_fContentDY = 0.0f;

    // Rotation mode
    bool m_bRotateToPlayer;  // Rotate map so local player always points up
    float m_fLastRotationAngle;  // Last rotation angle before crash (keeps map orientation stable)
    float m_fLastPlayerX;  // Last player X position before crash (keeps screen position stable)
    float m_fLastPlayerZ;  // Last player Z position before crash (keeps screen position stable)

    // Track outline
    bool m_bShowOutline;  // Show white outline around black track for visual clarity
    float m_fOutlineWidthScale;  // Rim thickness scale (see setOutlineWidthScale)
    bool m_bShowTrackMarkers;  // Show S/F, sector markers and segment-timer lines

    // Rider colorization
    RiderColorMode m_riderColorMode;  // How to color other riders on the map

    TraceColour m_traceColour = TraceColour::RIDER;
    TraceLaps m_traceLaps = TraceLaps::ALL;
    PbGapTracker::Ref m_reference = PbGapTracker::Ref::SESSION_PB;   // when not following Default
    bool m_referenceDefault = true;                                   // follow General's (reference())

    // The tilted view (map_hud_view.cpp). m_tiltDeg is the setting; m_tiltMode
    // is what worldToScreen applies while rebuildRenderData draws - the tilt in
    // degrees while a tilted map is zoomed, else 0. It is 0 during layout, so
    // the panel's size and the zoom fit never see the tilt. m_tilt holds the
    // projection for m_tiltMode, recomputed only when the angle changes.
    int m_tiltDeg = 30;
    int m_tiltMode = 0;
    struct TiltView {
        int deg = -1;                 // the angle these were computed for
        float sin = 0.0f, cos = 1.0f;
        float drop = 0.0f;            // the rider sits this many half-heights below centre
        float gMax = 0.0f;            // nearest ground offset before the horizon flip
        float ahead = 0.0f, behind = 0.0f, across = 0.0f;   // the ground shown, zoom half-spans
    };
    TiltView m_tilt;
    void setTiltMode(int degrees);   // m_tiltMode, and m_tilt when the angle changed
    // `lift`: how far the point stands above the map's ground, in map
    // half-heights (Relief; 0 is the ground).
    void tiltPoint(float& screenX, float& screenY, float lift = 0.0f) const;
    // A directional icon's heading (cos/sin as addRotatedSpriteQuad takes them)
    // turned to follow the tilt at flat screen point (flatX, flatY).
    void tiltHeading(float flatX, float flatY, float& cosYaw, float& sinYaw, float lift = 0.0f) const;
    // The world rect the map can show, grown by margin: the zoom bounds, or
    // tilted, the farther and wider ground the far half of the map shows.
    // Every world-space cull (track, markers) uses it, so they agree.
    void viewCullRect(const RotationCache& rotation, float margin,
                      float& minX, float& minY, float& maxX, float& maxY) const;

    // Height (see setHeightColor). m_heights is built once per track. The relief
    // values are per rebuild, like m_tiltMode: m_reliefScale is the lift in map
    // half-heights per metre above m_reliefRef (the track's height under the
    // rider the map follows, who therefore stays put), 0 when no relief draws.
    bool m_bHeightColor = false;
    bool m_bShowGhost = false;
    bool m_bShowCrashMarks = false;
    float m_fCrashMarkSize = DEFAULT_CRASH_MARK_SIZE;
    int m_crashMarkSprite = 0;               // the X icon's sprite, looked up once per icon theme:
    unsigned int m_crashMarkSpriteGen = ~0u; // the theme generation it was looked up for
    bool m_bRelief = false;
    bool m_bReliefSides = false;
    TrackHeightProfile m_heights;
    float m_reliefScale = 0.0f;
    float m_reliefRef = 0.0f;
    bool m_reliefSidesNow = false;
    bool m_reliefSidesSeen = false;   // reliefSidesDraw() as update() last saw it
#if defined(MXBMRP3_TEST_BUILD)
    int m_reliefSideQuads = 0;      // wall quads the last ribbon build emitted
    int m_reliefSidesFootCut = 0;   // walls it dropped for their foot alone (top on the map)
    // Where the last rebuild drew its riders and the S/F marker's centre, and
    // the track height it stood each on (fixed arrays: no allocation per frame).
    struct TestRider { int raceNum; float x, y, height; };
    TestRider m_testRiders[8] = {};
    int m_testRiderCount = 0;
    // Where the last rebuild drew the ghost, and in what colour.
    bool m_testGhostDrawn = false;
    float m_testGhostX = 0.0f, m_testGhostY = 0.0f;
    unsigned long m_testGhostColor = 0;
    float m_testGhostHeight = 0.0f, m_testGhostCos = 1.0f, m_testGhostSin = 0.0f;
    float m_testSfY = 0.0f, m_testSfHeight = 0.0f;
    int m_testTrackWayChevrons = 0;          // the trail's chevrons in the last rebuild,
    unsigned long m_testTrackWayColor = 0;   // their colour,
    size_t m_testTrackWayEnd = 0;            // the quad count once they were drawn,
    float m_testTrackWayAheadM[3] = {};      // nearest/farthest chevron past the anchor + run length, metres
    bool m_testSfDrawn = false;
    int m_testCrashMarks = 0;                // the X marks the last rebuild drew,
    float m_testCrashMarkXY[8] = {};         // the first four's screen centres,
    unsigned long m_testCrashMarkColor = 0;  // their colour,
    float m_testCrashMarkSize = 0.0f;        // their size over the rider marker's,
    size_t m_testCrashMarkEnd = 0;           // the quad count once they were drawn
#endif
    // Height colour has something to show on this track.
    bool heightColorDraws() const { return m_bHeightColor && m_heights.hasRelief(); }
    // Shaded sides draw: switched on, and Direct GL is the one drawing.
    bool reliefSidesDraw() const;
    // The relief for this rebuild (after setTiltMode): scale, reference, sides.
    void setReliefMode(const RotationCache& rotation);
    // The track's height at a track position (0..1 from the S/F line).
    float heightAtTrackPos(float trackPos) const;
    // The lift, in map half-heights, of a point `height` metres up.
    float reliefLift(float height) const { return (height - m_reliefRef) * m_reliefScale; }
    // Relief's walls under the ribbon's two edges (map_hud_track.cpp).
    void renderReliefSides(const RotationCache& rotation, unsigned long color, float widthMultiplier,
                           float clipLeft, float clipTop, float clipRight, float clipBottom);

    // Zoomed, the track runs off the map: the ribbon is cut exactly at the clip
    // rect and track, markers and riders fade out over the last stretch inside
    // it instead of popping. m_fadeEdges is set while a zoomed map draws, with
    // the clip rect it fades toward; edgeFade is 1 everywhere otherwise.
    bool m_fadeEdges = false;
    float m_fadeClip[4] = {};   // left, top, right, bottom
    float edgeFade(float x, float y) const;

    // Rider label display mode
    LabelMode m_labelMode;

    // Where the rider label sits relative to the icon
    LabelAnchor m_labelAnchor;

    // Rider shape index (0=OFF, 1-N=icons from AssetManager)
    int m_riderShapeIndex;

    // Anchor point for positioning
    AnchorPoint m_anchorPoint;
    float m_fAnchorX;  // Desired anchor position in screen space
    float m_fAnchorY;

    // Zoom mode configuration
    bool m_bZoomEnabled;         // Follow player with limited view distance
    float m_fZoomDistance;       // Total view distance in meters (Range setting)
    // The view distance this rebuild draws: m_fZoomDistance, or with Adaptive
    // range on, eased toward the speed's share of it (updateRangeNow). The LOD
    // spacing keeps the setting, so a changing range never rebuilds the world
    // ribbon (WorldRibbonKey); only the screen ribbon follows it.
    bool m_bAdaptiveRange = false;
    float m_fRangeNow = 0.0f;
    long long m_rangeStampUs = -1;
    void updateRangeNow();

    // Marker scale (independent of HUD scale)
    float m_fMarkerScale;        // Scale factor for rider icons and labels

    // Track detail (LOD) — see the public setters for semantics
    float m_fDetailScale;
    bool m_bAdaptiveDetail;
    float m_fDetailBaseline;   // INI-only multiplier the 20-200% scale anchors to

    // RULE: a new input to renderTrack()'s output goes
    // into TrackRibbonKey (screen quads) or WorldRibbonKey (world points) - the
    // wrong one, or neither, serves stale geometry. Pinned by map_render_test.cpp.
    // The two keys and their rules: map_hud_ribbon_keys.h.
    using TrackRibbonKey = map_hud_ribbon::TrackRibbonKey;
    TrackRibbonKey m_ribbonKey;
    std::vector<SPluginQuad_t> m_ribbonQuads;
    size_t m_ribbonOutlineQuads = 0;   // how many of m_ribbonQuads are the outline pass (first)
    bool m_ribbonCacheValid = false;

    // The Trace (map_hud_trace.cpp). Recorded in updateRiderPositions (one cheap
    // distance test per traced rider per frame), drawn after the track markers.
    // Every traced rider has a slot holding a fine trace and a coarse one for a
    // zoomed-out view (a piece longer than TRACE_COARSE_STEP metres), all taking
    // points from one pool. The drawn quads are cached on the ribbon's view key
    // plus the pool's version, so a still view (no rotate, no follow) copies them;
    // a moving view rebuilds them, bounded by the quad cap (newest first, see
    // buildTraceQuads) rather than by the session length.
    TraceMode m_traceMode = TraceMode::OFF;
    int m_traceSessionGen = -1;   // SessionData::sessionGeneration the traces belong to
    static constexpr float TRACE_COARSE_STEP = 4.0f;
    static constexpr int MAX_TRACE_SLOTS = 50;   // one per race entry (static_assert in map_hud_trace.cpp)
    struct TraceSlot {
        int raceNum = -1;              // -1 = free
        unsigned long color = 0;       // a tracked rider's colour; 0 = the trace colour
        bool seen = false;             // still wanted at the last refresh
        bool player = false;           // the Player at the last refresh (always recorded)
        bool tracked = false;          // a tracked rider the mode draws (color is theirs)
        char name[100] = {};           // whose line: a race number can pass to a new rider
        RideTrace fine, coarse;
        TrackHeightFollower height;    // the points' height, without off-track leaps
        TraceColours::ColourFollower colour;   // the points' speed and lap delta
        // Laps (TraceLaps): where the newest laps began (RideTrace::dropped()
        // numbering), newest first, and the rider's best lap copied out.
        struct LapStart { long long fine = 0, coarse = 0, atMs = -1; };
        std::array<LapStart, 4> laps{};
        int lapsSeen = 0;
        float lastTrackPos = -1.0f;
        RideTrace best;
        int bestMs = 0;                // the own best `best` holds (0 = none)
        void clearLines() {
            fine.clear();
            coarse.clear();
            best.clear();
            height.reset();
            colour.reset();
            laps = {};
            lapsSeen = 0;
            lastTrackPos = -1.0f;
            bestMs = 0;
        }
    };
    TracePool m_tracePool;
    std::array<TraceSlot, MAX_TRACE_SLOTS> m_traceSlots;
    std::array<int8_t, MAX_TRACE_SLOTS> m_traceActive{};   // indices of used slots
    int m_traceActiveCount = 0;
    int m_traceDisplayRaceNum = -1;      // the Player at the last refresh
    long long m_traceRefreshUs = -1;     // when the slots were last matched to riders
    std::vector<SPluginQuad_t> m_traceQuads;
    TrackRibbonKey m_traceKey;
    unsigned m_traceVersion = 0;
    unsigned long m_traceFingerprint = 0;   // who is traced, in what colour
    bool m_traceCacheValid = false;
    bool m_traceDrawnCoarse = false;     // which traces the cached quads came from
    int m_traceSpeedLo = 0, m_traceSpeedHi = 0;   // Speed's scale (speedRange), set at each refresh
    struct MapClip { float left, top, right, bottom; };
    void clearTraces();
    void refreshTraceSlots(int displayRaceNum);
    unsigned long traceFingerprint() const;
    void checkTraceSession();
    void recordTrace();
    void refreshTraceSpeedRange();
    void followTraceLaps(TraceSlot& slot, int raceNum, float trackPos, long long nowMs);
    // What a slot draws under Map > Laps: the trace, and its first point drawn.
    const RideTrace& traceDrawn(const TraceSlot& slot, bool coarse, int& first) const;
    TraceColours::Palette tracePalette() const;
    unsigned long tracePieceColour(const TracePool::Colour& c, unsigned long riderColor,
                                   const TraceColours::Palette& palette) const;
    void renderTrace(const RotationCache& rotation, const MapClip& clip, const TrackRibbonKey& key);
    float traceDetail() const;   // Map > Detail relative to its default, for the trace
    bool traceShows(const TraceSlot& slot) const;   // drawn in this mode (all slots record)
    void buildTraceQuads(const RotationCache& rotation, const MapClip& clip, const RideTrace& trace, int first,
                         float minPieceMetres, unsigned long color, size_t maxQuads);
    bool traceSegment(float ax, float ay, float bx, float by, float halfW, unsigned long color,
                      const MapClip& clip);

    // World-space ribbon centerline cache: one sample point per ribbon vertex along
    // the WHOLE track (center position + unit perpendicular), in world meters. This
    // is the output of the expensive part of renderTrack() — the per-sample arc
    // walk (advanceAlongArc) and perpendicular trig — and it is INDEPENDENT of the
    // view transform (rotation angle, zoom pan, HUD offset, track colors), which are
    // applied per-frame in worldToScreen()/applyOffset(). It is also independent of
    // the track WIDTH scale (half-width is applied per-frame to the unit perp) and
    // of the render bounds (zoom pans m_minX..m_maxX every frame, but the world
    // geometry is unchanged). So it survives the per-frame rebuilds that
    // rotate-to-player and zoom trigger — exactly the case the screen-quad cache
    // (TrackRibbonKey) can't help, because there the view transform changes every
    // frame. renderTrack() transforms these cached points to screen instead of
    // re-tessellating. The cache rebuilds only when the GENERATING inputs change:
    // the LOD subdivision (the detail settings + resolved lodSpacing) and whether straights are
    // subdivided (m_bZoomEnabled). Track data changes invalidate it explicitly via
    // m_worldRibbonValid in updateTrackData(). NOTE (maintenance invariant): if you
    // make the emitted world points depend on a NEW input, add it to WorldRibbonKey
    // — miss it and the ribbon serves stale geometry in rotate/zoom.
    using WorldRibbonPoint = map_hud_ribbon::WorldRibbonPoint;
    using WorldRibbonKey = map_hud_ribbon::WorldRibbonKey;
    std::vector<WorldRibbonPoint> m_worldRibbon;
    WorldRibbonKey m_worldRibbonKey;
    bool m_worldRibbonValid = false;
    // (Re)build m_worldRibbon for the current track/LOD if its key changed. Called
    // from renderTrack (twice per rebuild, for the outline+fill passes — the second
    // call is a cheap key-check hit).
    void ensureWorldRibbon(float lodSpacing, int curveMinSteps, bool height);
    void prepareWorldRibbon();

    // Calculate track bounds from segments
    void calculateTrackBounds();

    // Calculate zoom bounds centered on player position
    // Returns true if player found, false otherwise (falls back to full track)
    bool calculateZoomBounds(float& zoomMinX, float& zoomMaxX, float& zoomMinY, float& zoomMaxY);

    // Calculate which corner to anchor to based on current position
    AnchorPoint calculateAnchorFromPosition() const;

    // Update anchor position from current HUD position
    void updateAnchorFromCurrentPosition();

    // rebuildRenderData's steps, in the order it takes them; map_hud_rebuild.cpp.
    // The world-view values a zoomed rebuild overrides, restored when it is done.
    struct SavedView {
        float minX, maxX, minY, maxY, baseMapWidth, baseMapHeight, trackScale;
    };
    void squareMapArea(float& squareWidth, float& squareHeight) const;
    SavedView saveView() const;
    void restoreView(const SavedView& v);
    bool applyZoomView(float squareWidth, float squareHeight);
    void placeMapPanel(float x, float y, float width, float height);
    float effectiveOutlineMultiplier() const;
    MapClip mapClipRect(float x, float y, float squareWidth, float squareHeight) const;
    TrackRibbonKey makeRibbonKey(const RotationCache& rotation, const MapClip& clip,
                                 unsigned long outlineColor, unsigned long fillColor);
    size_t addTrackRibbon(const RotationCache& rotation, const MapClip& clip,
                          const TrackRibbonKey& ribbonKey);
    void logQuadCountOnce(size_t trackQuads) const;

    // Helper: Calculate track screen bounds at given rotation
    void calculateTrackScreenBounds(const RotationCache& rotation, float& minX, float& maxX, float& minY, float& maxY) const;

    // Calculate rotation angle for map rotation mode (caches player position when active)
    // Returns both the angle and a pre-calculated RotationCache for efficient rendering
    float calculateRotationAngle();
    RotationCache createRotationCache(float rotationAngle) const;

    // Convert world coordinates to map screen coordinates
    // Uses pre-calculated rotation cache to avoid redundant trig in loops
    void worldToScreen(float worldX, float worldY, float& screenX, float& screenY, const RotationCache& rotation) const;
    // The same for a point on the track `height` metres up: lifted by Relief
    // while it draws, else the same point as worldToScreen.
    void worldToScreenAt(float worldX, float worldY, float height, float& screenX, float& screenY,
                         const RotationCache& rotation) const;
    // worldToScreen before the tilt (the same point when m_tiltMode is 0).
    void worldToScreenFlat(float worldX, float worldY, float& screenX, float& screenY, const RotationCache& rotation) const;

    // Render the track as quads (takes pre-calculated rotation cache, color, and width multiplier)
    // tint: shade each quad by height (the fill pass only).
    void renderTrack(const RotationCache& rotation, unsigned long trackColor, float widthMultiplier,
                     float clipLeft, float clipTop, float clipRight, float clipBottom,
                     bool tint = false);

    // Start/finish: a chequered strip behind the line and the direction arrow ahead
    // of it (shapes and their frame: hud/track_marker_layout.h).
    void renderStartMarker(const RotationCache& rotation,
                          float clipLeft, float clipTop, float clipRight, float clipBottom);

    // Split + holeshot direction arrows, then their block-letter labels (S1, S2, HS)
    // behind them, each left out where it would crowd another marker.
    void renderRaceMarkers(const RotationCache& rotation,
                           float clipLeft, float clipTop, float clipRight, float clipBottom);

    // Render the custom segment-timer start/end lines (resolved live from trackPos).
    // Drawn last so these dynamic markers sit on top of the fixed markers and riders.
    void renderSegmentMarkers(const RotationCache& rotation,
                              float clipLeft, float clipTop, float clipRight, float clipBottom);

    // Draw a single direction-arrow triangle marker at a resolved world position.
    // Shared by renderRaceMarkers and renderSegmentMarkers.
    void drawDirectionMarker(const RaceMarker& marker, unsigned long color,
                             const RotationCache& rotation,
                             float clipLeft, float clipTop, float clipRight, float clipBottom);

    // A marker's frame for the boxes of track_marker_layout.h: its point, unit
    // vectors ahead and to the rider's right, and the track fill width (metres).
    // h: the track's height at the marker in metres (Relief lifts the marker with it).
    struct MarkerFrame { float x, y, fx, fy, rx, ry, width, h; };
    MarkerFrame markerFrame(const RaceMarker& marker) const;
    // The track fill width in metres, as renderTrack draws it.
    float markerTrackWidth() const;
    // A frame point (along/across in track widths) in HUD screen space, offset included.
    void markerToScreen(const MarkerFrame& f, float along, float across,
                        const RotationCache& rotation, float& sx, float& sy) const;
    // A box as a quad in the corner order a sprite reads (TL, BL, BR, TR, TL = ahead
    // on the rider's left), or the arrow as a triangle (point, base right, base
    // left twice). False when a corner leaves the clip: the caller drops the piece.
    bool markerBoxQuad(const MarkerFrame& f, const TrackMarkerLayout::Box& box, const RotationCache& rotation,
                       float clipLeft, float clipTop, float clipRight, float clipBottom, SPluginQuad_t& quad) const;
    bool markerArrowQuad(const MarkerFrame& f, const RotationCache& rotation,
                         float clipLeft, float clipTop, float clipRight, float clipBottom, SPluginQuad_t& quad) const;

    // Walk segments to compute world XY + tangent angle at the given distance along
    // the centerline. Returns false if distance is out of range or track empty.
    bool centerlinePositionAt(float meters, float& outX, float& outY, float& outAngleDeg) const;
    // A track position (counted from S/F) as centerline metres from the data start,
    // and the centerline's length. False with no track.
    bool trackPosMeters(float trackPos, float& outMeters, float& outLength) const;

    // renderRiders' per-pass values, and its per-rider steps; map_hud_riders.cpp.
    struct RiderPass {
        const RotationCache* rotation = nullptr;
        const ScaledDimensions* dim = nullptr;
        const RunningOrder* running = nullptr;
        float clipLeft = 0.0f, clipTop = 0.0f, clipRight = 0.0f, clipBottom = 0.0f;
        float scaledConeSize = 0.0f;
        int displayRaceNum = -1;
        int leaderRaceNum = -1;
    };
    void renderRider(const Unified::TrackPositionData& pos, bool isLocalPlayer, const RiderPass& pass);
    void renderGhost(const Unified::TrackPositionData& playerPos, const RiderPass& pass);
    void updateTrackWay();
    void renderTrackWay(const Unified::TrackPositionData& rider, const RiderPass& pass);
    void recordCrashMarks();
    void renderCrashMarks(const RiderPass& pass);
    unsigned long riderMarkerColor(const Unified::TrackPositionData& pos, const RaceEntryData& entry,
                                   const TrackedRiderConfig* trackedConfig, bool isLocalPlayer,
                                   const RiderPass& pass) const;
    void applyRiderFlagIcon(const Unified::TrackPositionData& pos, int leaderRaceNum,
                            int& spriteIndex, int& shapeIndex, unsigned long& riderColor);
    void addRiderClickRegion(float screenX, float screenY, float spriteHalfSize, int raceNum);
    void addRiderLabel(int raceNum, float screenX, float screenY, float spriteHalfSize,
                       float playerBoost, float edgeAlpha, const RiderPass& pass);

    // Render rider positions as strings (takes pre-calculated rotation cache and clip bounds)
    void renderRiders(const RotationCache& rotation,
                     float clipLeft, float clipTop, float clipRight, float clipBottom);

    // PIN A MARKER THAT FELL OUTSIDE THE MAP TO THE NEAREST EDGE, per axis, and
    // report whether it moved. `halfSize` is the marker's UNROTATED half-size and
    // cos/sinYaw its rotation, because the inset owed is the rotated square's
    // half-extent -- h * (|cos| + |sin|), up to 1.41h on the diagonal.
    //
    // Per-axis is what makes a pinned marker informative rather than decorative:
    // off the left of the map, x pins to the left edge while y still tracks the
    // subject up and down it, so the icon sits beside where the thing actually is.
    //
    // x/y are in POST-applyOffset (clip) space, which is the space the clip bounds
    // are in; callers holding pre-offset draw coordinates convert with the offset
    // delta they already measured for the clip test.
    //
    // One owner because there are two callers with the same geometry to get right --
    // the off-map player in renderRiders and the off-view track pointer below.
    bool clampMarkerToClip(float& x, float& y, float halfSize,
                           float cosYaw, float sinYaw,
                           float clipLeft, float clipTop,
                           float clipRight, float clipBottom) const;

    // "THE TRACK IS THAT WAY": an arrow pinned to the map's edge, pointing at the
    // nearest point of the centerline, drawn only when that point is off-view.
    //
    // ZOOM MODE ONLY, and that is the whole reason it exists. Zoom centres the view
    // on the player (calculateZoomBounds), so the player's own icon can never leave
    // the panel -- what leaves is the TRACK. Ride far enough off and the map is an
    // empty box with your arrow in the middle of it, which is precisely when you
    // most want it. The full-track view has the opposite problem and its own answer
    // (the player clamp in renderRiders); neither covers the other's case.
    void renderOffTrackPointer(const RotationCache& rotation,
                               float clipLeft, float clipTop,
                               float clipRight, float clipBottom);

    // The off-track pointer's LAST chosen ribbon sample, and whether it is usable.
    // Hysteresis state: the coarse probe below can flip between two lobes of similar
    // distance from one frame to the next, and an arrow that snaps between two
    // directions reads as broken even when both answers are defensible. Reset
    // whenever the ribbon is rebuilt, because an index means nothing across a
    // re-tessellation. mt-plain: game thread only (rebuildRenderData).
    size_t m_pointerLastSample = 0;
    bool m_pointerLastValid = false;

    // Handle click on rider marker to switch spectator target
    void handleClick(float mouseX, float mouseY);

    // Cached icon sprite indices (avoid string-based map lookups per rider per frame)
    struct CachedIcons {
        int angleUp = 0;          // the off-view track pointer (renderOffTrackPointer)
        bool initialized = false;

        void ensureInitialized();
    };
    CachedIcons m_iconCache;
    RiderFlagIcons m_flagIcons;  // wrong way, hazard, blue, finished
};

#if defined(MXBMRP3_TEST_BUILD)
// Perf profiling (test builds only): read + reset the accumulated per-phase
// MapHud::rebuildRenderData() time (microseconds), rebuild count, and ribbon-cache
// hit/miss counts since the last read. Lets the headless map perf driver attribute
// the map's per-frame cost to layout/bounds vs ribbon vs markers vs riders, and
// see when the ribbon cache is defeated (miss-rate spike).
void mapHudReadProfile(double& boundsUs, double& ribbonUs, double& markersUs,
                       double& ridersUs, long long& count,
                       long long& ribbonHits, long long& ribbonMiss);
#endif
